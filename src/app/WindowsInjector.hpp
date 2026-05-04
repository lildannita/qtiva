#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QThread>
#include <windows.h>

#include <memory>

namespace qtiva::app {
/// InjectionWorker - runs CreateProcessW + inject + ResumeThread off-thread
class InjectionWorker : public QObject
{
    Q_OBJECT
public:
    InjectionWorker(QString executable, QStringList args, QStringList envFlat,
                    QString workingDir, QString dllPath,
                    quintptr stdoutWriteEnd, quintptr stderrWriteEnd) noexcept
        : executable_(std::move(executable)),
        args_(std::move(args)),
        envFlat_(std::move(envFlat)),
        workingDir_(std::move(workingDir)),
        dllPath_(std::move(dllPath)),
        stdoutWriteEnd_(stdoutWriteEnd),
        stderrWriteEnd_(stderrWriteEnd)
    {
    }

public slots:
    void run() noexcept;

signals:
    void succeeded(quintptr hProcess, quintptr hMainThread, qint64 pid);
    void failed(const QString &error);

private:
    QString executable_;
    QStringList args_;
    QStringList envFlat_;
    QString workingDir_;
    QString dllPath_;
    quintptr stdoutWriteEnd_;
    quintptr stderrWriteEnd_;
};

/// PipeReader - blocking ReadFile loop on a single pipe read-end
class PipeReader : public QThread
{
public:
    using NotifyFn = std::function<void(const QByteArray &)>;

    PipeReader(HANDLE pipeReadEnd, NotifyFn notify, QObject *parent = nullptr)
        : QThread(parent), pipe_(pipeReadEnd), notify_(std::move(notify))
    {
    }

protected:
    void run();

private:
    HANDLE pipe_;
    NotifyFn notify_;
};

/// Windows-only process launcher with synchronous DLL injection.
///
/// The public API mirrors the subset of QProcess that AppInstance relies
/// on, so the call site looks the same as on Linux/macOS. Internally the
/// target is created suspended via CreateProcessW, the agent DLL is
/// injected with VirtualAllocEx + WriteProcessMemory + CreateRemoteThread
/// (LoadLibraryW), and the main thread is then resumed. stdout/stderr
/// are captured through anonymous pipes so log lines from the AUT reach
/// the daemon the same way QProcess delivers them.
class WindowsInjector : public QObject
{
    Q_OBJECT
public:
    explicit WindowsInjector(QObject *parent = nullptr) noexcept;
    ~WindowsInjector() noexcept override;

    /// Launch `executable` with `args`, then inject `agentDllPath`.
    /// `workingDir` may be empty (= inherit parent's CWD).
    void launch(const QString &executable, const QStringList &args,
                const QProcessEnvironment &env, const QString &workingDir,
                const QString &agentDllPath) noexcept;

    /// Forcibly terminate the running process.
    void stop() noexcept;

    bool isRunning() const noexcept;
    int exitCode() const noexcept;
    qint64 processId() const noexcept;

    QByteArray readAllStandardOutput() noexcept;
    QByteArray readAllStandardError() noexcept;

    /// Last error description; populated before errorOccurred() is emitted.
    QString errorString() const noexcept;

signals:
    /// Process resumed running and the agent DLL is loaded.
    void started();
    /// Process exited. `exitStatus` is NormalExit if the OS reports a
    /// non-zero exit via normal termination, CrashExit if stop() was used
    /// or the process was killed externally.
    void finished(int exitCode, QProcess::ExitStatus exitStatus);
    /// Launch or injection failed; consult errorString() for details.
    void errorOccurred();
    /// New stdout data arrived; drain via readAllStandardOutput().
    void readyReadStandardOutput();
    /// New stderr data arrived; drain via readAllStandardError().
    void readyReadStandardError();

private:
    struct Private;
    std::unique_ptr<Private> d_;
};

} // namespace qtiva::app
