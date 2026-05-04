#include "WindowsInjector.hpp"

#include <QLoggingCategory>
#include <QMutex>
#include <QMutexLocker>
#include <QWinEventNotifier>

#include <memory>
#include <functional>
#include <utility>
#include <vector>

Q_LOGGING_CATEGORY(lcWindowsInjector, "qtiva.injection.windows")

namespace qtiva::app {

namespace {

// ==========================================================================
// RAII wrappers for Windows handles
// ==========================================================================

/// Owns hProcess and hMainThread from CreateProcessW. Both are closed in
/// the destructor; assignment is disabled to keep ownership single.
struct ProcessHandles {
    HANDLE hProcess = nullptr;
    HANDLE hThread = nullptr;

    ProcessHandles() = default;
    ~ProcessHandles()
    {
        if (hThread) {
            CloseHandle(hThread);
        }
        if (hProcess) {
            CloseHandle(hProcess);
        }
    }
    ProcessHandles(const ProcessHandles &) = delete;
    ProcessHandles &operator=(const ProcessHandles &) = delete;
    ProcessHandles(ProcessHandles &&other) noexcept
        : hProcess(std::exchange(other.hProcess, nullptr)),
          hThread(std::exchange(other.hThread, nullptr))
    {
    }
    ProcessHandles &operator=(ProcessHandles &&other) noexcept
    {
        if (this != &other) {
            this->~ProcessHandles();
            hProcess = std::exchange(other.hProcess, nullptr);
            hThread = std::exchange(other.hThread, nullptr);
        }
        return *this;
    }
};

/// Owns memory allocated in another process's address space via
/// VirtualAllocEx. Releases via VirtualFreeEx in the destructor.
struct RemoteMemory {
    HANDLE hProcess = nullptr;
    LPVOID address = nullptr;

    RemoteMemory() = default;
    ~RemoteMemory()
    {
        if (address && hProcess) {
            VirtualFreeEx(hProcess, address, 0, MEM_RELEASE);
        }
    }
    RemoteMemory(const RemoteMemory &) = delete;
    RemoteMemory &operator=(const RemoteMemory &) = delete;
};

/// Owns a single anonymous pipe (read end + write end). The handles
/// `readEnd` and `writeEnd` are intentionally raw because each is later
/// either kept (parent side) or closed early (after CreateProcessW the
/// parent's copy of the write end must be closed so the read end gets
/// EOF when the child closes its inherited write end).
struct PipePair {
    HANDLE readEnd = nullptr;
    HANDLE writeEnd = nullptr;

    PipePair() = default;
    ~PipePair()
    {
        closeRead();
        closeWrite();
    }
    PipePair(const PipePair &) = delete;
    PipePair &operator=(const PipePair &) = delete;

    void closeRead()
    {
        if (readEnd) {
            CloseHandle(readEnd);
            readEnd = nullptr;
        }
    }
    void closeWrite()
    {
        if (writeEnd) {
            CloseHandle(writeEnd);
            writeEnd = nullptr;
        }
    }
};

// ==========================================================================
// Command line + env block construction
// ==========================================================================

/// Quote a single argument per the MSVC parsing rules:
/// "Parsing C Command-Line Arguments" - this is what CommandLineToArgvW
/// uses, so a child built with the standard CRT will recover argv exactly.
QString quoteCmdArg(const QString &arg)
{
    if (arg.isEmpty()) {
        return QStringLiteral("\"\"");
    }
    const bool needsQuoting =
        arg.contains(QLatin1Char(' ')) || arg.contains(QLatin1Char('\t'))
        || arg.contains(QLatin1Char('"')) || arg.contains(QLatin1Char('\n'));
    if (!needsQuoting) {
        return arg;
    }

    QString result;
    result.reserve(arg.size() + 2);
    result.append(QLatin1Char('"'));

    int backslashes = 0;
    for (const auto &c : arg) {
        if (c == QLatin1Char('\\')) {
            ++backslashes;
        } else if (c == QLatin1Char('"')) {
            // Backslashes preceding a quote must be doubled, plus one to
            // escape the quote itself
            result.append(QString(2 * backslashes + 1, QLatin1Char('\\')));
            result.append(c);
            backslashes = 0;
        } else {
            if (backslashes) {
                result.append(QString(backslashes, QLatin1Char('\\')));
                backslashes = 0;
            }
            result.append(c);
        }
    }
    // Backslashes immediately before the closing quote get doubled
    result.append(QString(2 * backslashes, QLatin1Char('\\')));
    result.append(QLatin1Char('"'));
    return result;
}

/// Build the mutable command-line buffer required by CreateProcessW.
/// MSDN explicitly states the buffer may be modified, so we must not
/// pass a pointer into Qt-owned memory.
std::vector<wchar_t> buildCommandLine(const QString &executable, const QStringList &args)
{
    QString cmd = quoteCmdArg(executable);
    for (const auto &a : args) {
        cmd.append(QLatin1Char(' '));
        cmd.append(quoteCmdArg(a));
    }
    const auto wstr = cmd.toStdWString();
    std::vector<wchar_t> buf(wstr.begin(), wstr.end());
    buf.push_back(L'\0');
    return buf;
}

/// Build the env block required by CreateProcessW (CREATE_UNICODE_ENVIRONMENT):
/// a sequence of `KEY=VALUE\0` pairs terminated by an extra `\0`.
std::vector<wchar_t> buildEnvBlock(const QProcessEnvironment &env)
{
    std::vector<wchar_t> block;
    const auto keys = env.keys();
    for (const auto &key : keys) {
        const auto entry = QStringLiteral("%1=%2").arg(key, env.value(key));
        const auto wstr = entry.toStdWString();
        block.insert(block.end(), wstr.begin(), wstr.end());
        block.push_back(L'\0');
    }
    // Empty env still needs the double-null terminator so the OS treats
    // it as an empty (but explicit) environment rather than inheriting
    block.push_back(L'\0');
    return block;
}

// ==========================================================================
// Injection primitive
// ==========================================================================

/// Inject `dllPath` into the process owned by `hProcess`.
/// On success returns true; on failure populates `error` and returns false.
bool injectDll(HANDLE hProcess, const QString &dllPath, QString &error)
{
    const auto wDll = dllPath.toStdWString();
    const auto pathBytes = (wDll.size() + 1) * sizeof(wchar_t);

    // Allocate room for the DLL path string in the target's address space
    RemoteMemory mem;
    mem.hProcess = hProcess;
    mem.address = VirtualAllocEx(hProcess, nullptr, pathBytes,
                                 MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!mem.address) {
        error = QStringLiteral("VirtualAllocEx failed (error %1)")
                    .arg(GetLastError());
        return false;
    }

    if (!WriteProcessMemory(hProcess, mem.address, wDll.c_str(), pathBytes,
                            nullptr)) {
        error = QStringLiteral("WriteProcessMemory failed (error %1)")
                    .arg(GetLastError());
        return false;
    }

    // kernel32.dll is mapped at the same base in every process within a
    // single boot session, so a LoadLibraryW pointer obtained here is
    // valid in the target
    const auto hKernel = GetModuleHandleW(L"kernel32.dll");
    if (!hKernel) {
        error = QStringLiteral("GetModuleHandleW(kernel32) failed (error %1)")
                    .arg(GetLastError());
        return false;
    }
    const auto fnLoadLib = GetProcAddress(hKernel, "LoadLibraryW");
    if (!fnLoadLib) {
        error = QStringLiteral("GetProcAddress(LoadLibraryW) failed (error %1)")
                    .arg(GetLastError());
        return false;
    }

    // FARPROC -> LPTHREAD_START_ROUTINE: technically a type mismatch but
    // safe in practice (both are __stdcall, one pointer-sized arg, one
    // pointer-sized return)
#if defined(__GNUC__) || defined(__clang__)
#    pragma GCC diagnostic push
#    pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
    const auto pStart = reinterpret_cast<LPTHREAD_START_ROUTINE>(fnLoadLib);
#if defined(__GNUC__) || defined(__clang__)
#    pragma GCC diagnostic pop
#endif

    const auto hRemote =
        CreateRemoteThread(hProcess, nullptr, 0, pStart, mem.address, 0, nullptr);
    if (!hRemote) {
        error = QStringLiteral("CreateRemoteThread failed (error %1)")
                    .arg(GetLastError());
        return false;
    }

    // Block until LoadLibraryW returns inside the target
    WaitForSingleObject(hRemote, INFINITE);

    DWORD remoteExit = 0;
    GetExitCodeThread(hRemote, &remoteExit);
    CloseHandle(hRemote);

    if (remoteExit == 0) {
        error = QStringLiteral(
            "LoadLibraryW returned NULL in target (DLL failed to load)");
        return false;
    }
    if (remoteExit >= 0xC0000000u) {
        if (remoteExit == 0xC0000135u) {
            error = QStringLiteral(
                "LoadLibraryW failed with STATUS_DLL_NOT_FOUND - the agent "
                "DLL or one of its dependencies (e.g. Qt6Core.dll) was not "
                "found.  Make sure the Qt bin directory is on PATH.");
        } else {
            error = QStringLiteral(
                "LoadLibraryW failed with NTSTATUS 0x%1")
                    .arg(remoteExit, 0, 16);
        }
        return false;
    }
    return true;
}
} // namespace

void InjectionWorker::run() noexcept
{
    // Re-hydrate the QProcessEnvironment from the flat KEY=VALUE list
    // so we can pass it through Qt's signal/slot machinery without
    // registering a metatype for QProcessEnvironment
    QProcessEnvironment env;
    for (const auto &kv : std::as_const(envFlat_)) {
        const auto eq = kv.indexOf(QLatin1Char('='));
        if (eq > 0) {
            env.insert(kv.left(eq), kv.mid(eq + 1));
        }
    }

    auto cmdLine = buildCommandLine(executable_, args_);
    auto envBlock = buildEnvBlock(env);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = reinterpret_cast<HANDLE>(stdoutWriteEnd_);
    si.hStdError = reinterpret_cast<HANDLE>(stderrWriteEnd_);

    PROCESS_INFORMATION pi{};

    const wchar_t *cwd = nullptr;
    std::wstring cwdStorage;
    if (!workingDir_.isEmpty()) {
        cwdStorage = workingDir_.toStdWString();
        cwd = cwdStorage.c_str();
    }

    // CREATE_NO_WINDOW suppresses any console that would otherwise
    // pop up for a GUI AUT; CREATE_UNICODE_ENVIRONMENT pairs with
    // our wide-char envBlock; CREATE_SUSPENDED is the injection
    // window before user code runs
    const DWORD flags = CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT;

    if (!CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr,
                        TRUE /* bInheritHandles */, flags,
                        envBlock.data(), cwd, &si, &pi)) {
        emit failed(QStringLiteral(
                        "CreateProcessW failed (error %1)")
                        .arg(GetLastError()));
        return;
    }

    ProcessHandles owned;
    owned.hProcess = pi.hProcess;
    owned.hThread = pi.hThread;

    // The parent's copies of the inherited write ends must be closed
    // here, so that the read ends signal EOF when the child closes
    // its own inherited copies on exit
    if (stdoutWriteEnd_) {
        CloseHandle(reinterpret_cast<HANDLE>(stdoutWriteEnd_));
        stdoutWriteEnd_ = 0;
    }
    if (stderrWriteEnd_) {
        CloseHandle(reinterpret_cast<HANDLE>(stderrWriteEnd_));
        stderrWriteEnd_ = 0;
    }

    QString injectError;
    if (!injectDll(owned.hProcess, dllPath_, injectError)) {
        TerminateProcess(owned.hProcess, 1);
        emit failed(injectError);
        return;
    }

    if (ResumeThread(owned.hThread) == static_cast<DWORD>(-1)) {
        const auto err = GetLastError();
        TerminateProcess(owned.hProcess, 1);
        emit failed(QStringLiteral("ResumeThread failed (error %1)")
                        .arg(err));
        return;
    }

    // Hand ownership of the handles to the receiver; we won't touch
    // them again in this worker
    const auto hProc = std::exchange(owned.hProcess, nullptr);
    const auto hThr = std::exchange(owned.hThread, nullptr);
    emit succeeded(reinterpret_cast<quintptr>(hProc),
                   reinterpret_cast<quintptr>(hThr),
                   static_cast<qint64>(pi.dwProcessId));
}


void PipeReader::run() {
    char buf[4096];
    while (true) {
        DWORD bytesRead = 0;
        const auto ok =
            ReadFile(pipe_, buf, sizeof(buf), &bytesRead, nullptr);
        if (!ok) {
            const auto err = GetLastError();
            if (err != ERROR_BROKEN_PIPE && err != ERROR_HANDLE_EOF) {
                qCDebug(lcWindowsInjector)
                << "ReadFile failed:" << err;
            }
            return;
        }
        if (bytesRead == 0) {
            // EOF without an explicit error code (rare but valid).
            return;
        }
        notify_(QByteArray(buf, static_cast<int>(bytesRead)));
    }
}


// ==========================================================================
// WindowsInjector::Private
// ==========================================================================

struct WindowsInjector::Private {
    // Lifecycle / status, accessed from main thread only
    bool launching = false;
    bool running = false;
    int exitCode = -1;
    qint64 pid = 0;
    QString errorString;

    // Owned handles - non-null only while the process is alive
    HANDLE hProcess = nullptr;
    HANDLE hMainThread = nullptr;

    // stdout/stderr read ends; write ends were transferred to the worker
    PipePair stdoutPipe;
    PipePair stderrPipe;

    // Output buffers, drained by readAllStandardOutput/Error
    QMutex outputMutex;
    QByteArray stdoutBuf;
    QByteArray stderrBuf;

    // Workers / notifiers
    QThread *workerThread = nullptr;
    InjectionWorker *worker = nullptr;
    PipeReader *stdoutReader = nullptr;
    PipeReader *stderrReader = nullptr;
    QWinEventNotifier *exitNotifier = nullptr;
};

WindowsInjector::WindowsInjector(QObject *parent) noexcept
    : QObject(parent), d_(std::make_unique<Private>())
{
}

WindowsInjector::~WindowsInjector() noexcept
{
    // Stop the launch worker first - if it's still mid-injection, we
    // cannot safely tear anything else down until it has either finished
    // or been signalled to stop. Once the thread has joined, the worker
    // QObject is guaranteed to be in a quiescent state and we can delete
    // it directly (QObject::deleteLater would not run after wait() since
    // the thread's event loop is already gone).
    if (d_->workerThread) {
        d_->workerThread->quit();
        d_->workerThread->wait();
        delete d_->worker;
        d_->worker = nullptr;
        delete d_->workerThread;
        d_->workerThread = nullptr;
    }

    // Disable the exit notifier before we mess with the process handle,
    // so its activated() slot cannot fire during teardown
    if (d_->exitNotifier) {
        d_->exitNotifier->setEnabled(false);
        delete d_->exitNotifier;
        d_->exitNotifier = nullptr;
    }

    // Force-stop the AUT if it's still alive, then close the read ends
    // of the pipes - that triggers ReadFile to return ERROR_BROKEN_PIPE
    // and lets the reader threads exit cleanly
    if (d_->hProcess) {
        TerminateProcess(d_->hProcess, 1);
    }
    d_->stdoutPipe.closeRead();
    d_->stderrPipe.closeRead();

    if (d_->stdoutReader) {
        d_->stdoutReader->wait();
        delete d_->stdoutReader;
        d_->stdoutReader = nullptr;
    }
    if (d_->stderrReader) {
        d_->stderrReader->wait();
        delete d_->stderrReader;
        d_->stderrReader = nullptr;
    }

    if (d_->hProcess) {
        CloseHandle(d_->hProcess);
        d_->hProcess = nullptr;
    }
    if (d_->hMainThread) {
        CloseHandle(d_->hMainThread);
        d_->hMainThread = nullptr;
    }
}

// ==========================================================================
// Public API
// ==========================================================================

void WindowsInjector::launch(const QString &executable, const QStringList &args,
                             const QProcessEnvironment &env,
                             const QString &workingDir,
                             const QString &agentDllPath) noexcept
{
    if (d_->launching || d_->running) {
        d_->errorString = QStringLiteral("Already launching or running");
        emit errorOccurred();
        return;
    }
    d_->launching = true;
    d_->errorString.clear();

    // Inheritable pipes - sa.bInheritHandle = TRUE so the write ends pass
    // into the child via STARTF_USESTDHANDLES. We then strip inheritance
    // off the read ends so the child's own grandchildren don't keep them
    // open and stall the EOF detection.
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    if (!CreatePipe(&d_->stdoutPipe.readEnd, &d_->stdoutPipe.writeEnd, &sa, 0)
        || !CreatePipe(&d_->stderrPipe.readEnd, &d_->stderrPipe.writeEnd, &sa,
                       0)) {
        d_->errorString = QStringLiteral("CreatePipe failed (error %1)")
                              .arg(GetLastError());
        d_->launching = false;
        emit errorOccurred();
        return;
    }
    SetHandleInformation(d_->stdoutPipe.readEnd, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(d_->stderrPipe.readEnd, HANDLE_FLAG_INHERIT, 0);

    // Start reader threads now: they block in ReadFile until the child
    // produces output (or until we close the read end on teardown)
    auto pushStdout = [this](const QByteArray &chunk) {
        {
            QMutexLocker lock(&d_->outputMutex);
            d_->stdoutBuf.append(chunk);
        }
        QMetaObject::invokeMethod(this, "readyReadStandardOutput",
                                  Qt::QueuedConnection);
    };
    auto pushStderr = [this](const QByteArray &chunk) {
        {
            QMutexLocker lock(&d_->outputMutex);
            d_->stderrBuf.append(chunk);
        }
        QMetaObject::invokeMethod(this, "readyReadStandardError",
                                  Qt::QueuedConnection);
    };
    d_->stdoutReader = new PipeReader(d_->stdoutPipe.readEnd, pushStdout);
    d_->stderrReader = new PipeReader(d_->stderrPipe.readEnd, pushStderr);
    d_->stdoutReader->start();
    d_->stderrReader->start();

    // Flatten the environment into KEY=VALUE strings; the worker rebuilds
    // the QProcessEnvironment on its own thread
    QStringList envFlat;
    const auto keys = env.keys();
    envFlat.reserve(keys.size());
    for (const auto &k : keys) {
        envFlat.append(QStringLiteral("%1=%2").arg(k, env.value(k)));
    }

    d_->workerThread = new QThread(this);
    d_->worker = new InjectionWorker(
        executable, args, envFlat, workingDir, agentDllPath,
        reinterpret_cast<quintptr>(d_->stdoutPipe.writeEnd),
        reinterpret_cast<quintptr>(d_->stderrPipe.writeEnd));
    d_->worker->moveToThread(d_->workerThread);

    // Once the worker has handed the write ends to the child, our copies
    // are closed inside the worker; we forget about them here so the
    // PipePair destructor doesn't double-close
    d_->stdoutPipe.writeEnd = nullptr;
    d_->stderrPipe.writeEnd = nullptr;

    connect(d_->workerThread, &QThread::started, d_->worker,
            &InjectionWorker::run);
    connect(d_->worker, &InjectionWorker::succeeded, this,
            [this](quintptr hProc, quintptr hThr, qint64 pid) {
                d_->hProcess = reinterpret_cast<HANDLE>(hProc);
                d_->hMainThread = reinterpret_cast<HANDLE>(hThr);
                d_->pid = pid;
                d_->launching = false;
                d_->running = true;

                // Watch for the process exit on the main thread
                d_->exitNotifier = new QWinEventNotifier(d_->hProcess, this);
                connect(d_->exitNotifier, &QWinEventNotifier::activated, this,
                        [this](HANDLE) {
                            if (!d_->hProcess) {
                                return;
                            }
                            // Reader threads will drain on EOF; wait for
                            // them so any final stdout/stderr lands before
                            // we emit finished()
                            d_->stdoutPipe.closeRead();
                            d_->stderrPipe.closeRead();
                            if (d_->stdoutReader) {
                                d_->stdoutReader->wait();
                            }
                            if (d_->stderrReader) {
                                d_->stderrReader->wait();
                            }

                            DWORD code = 0;
                            GetExitCodeProcess(d_->hProcess, &code);
                            d_->exitCode = static_cast<int>(code);
                            d_->running = false;

                            d_->exitNotifier->setEnabled(false);
                            d_->exitNotifier->deleteLater();
                            d_->exitNotifier = nullptr;

                            // CrashExit if we killed it via stop() or the
                            // process died abnormally; the exit code we
                            // pass is whatever the OS recorded
                            const auto status =
                                (code != 0)
                                    ? QProcess::CrashExit
                                    : QProcess::NormalExit;
                            emit finished(d_->exitCode, status);
                        });

                emit started();
            });
    connect(d_->worker, &InjectionWorker::failed, this,
            [this](const QString &err) {
                d_->errorString = err;
                d_->launching = false;
                qCWarning(lcWindowsInjector)
                    << "Injection failed:" << err;
                emit errorOccurred();
            });

    qCInfo(lcWindowsInjector) << "Launching" << executable << "with args" << args;
    d_->workerThread->start();
}

void WindowsInjector::stop() noexcept
{
    if (!d_->hProcess) {
        return;
    }
    // TerminateProcess is the only reliable way to stop a Windows process
    // we don't own a graceful-shutdown channel into; the QWinEventNotifier
    // will catch the exit and emit finished()
    TerminateProcess(d_->hProcess, 1);
}

bool WindowsInjector::isRunning() const noexcept
{
    return d_->running;
}

int WindowsInjector::exitCode() const noexcept
{
    return d_->exitCode;
}

qint64 WindowsInjector::processId() const noexcept
{
    return d_->pid;
}

QByteArray WindowsInjector::readAllStandardOutput() noexcept
{
    QMutexLocker lock(&d_->outputMutex);
    QByteArray out;
    out.swap(d_->stdoutBuf);
    return out;
}

QByteArray WindowsInjector::readAllStandardError() noexcept
{
    QMutexLocker lock(&d_->outputMutex);
    QByteArray out;
    out.swap(d_->stderrBuf);
    return out;
}

QString WindowsInjector::errorString() const noexcept
{
    return d_->errorString;
}
} // namespace qtiva::app
