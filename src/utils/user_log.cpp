#include "user_log.hpp"

#include <QChar>
#include <QCoreApplication>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>
#include <QStringList>
#include <QStringLiteral>
#include <QTextStream>
#include <QIODevice>

#include <cstdio>

namespace {
constexpr QChar kHr = u'═';
constexpr QChar kBranch = u'├';
constexpr QChar kCorner = u'└';
constexpr QChar kVert = u'│';
constexpr QChar kHoriz = u'─';
constexpr QChar kCheck = u'✓';
constexpr QChar kCross = u'✗';
constexpr QChar kMidDot = u'·';

constexpr int kBoxWidthFloor = 70;
constexpr int kBoxWidthPad = 4;

constexpr int kSummaryMinDots = 6;
constexpr int kPathToStepsGap = 8;

QTextStream &out() noexcept
{
    static QTextStream s(stderr, QIODevice::WriteOnly);
    static bool configured = false;
    if (!configured) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        s.setCodec("UTF-8");
#else
        s.setEncoding(QStringConverter::Utf8);
#endif
        configured = true;
    }
    return s;
}

// ---------------------------------------------------------------------------
// Formatting primitives
// ---------------------------------------------------------------------------

QString repeated(QChar ch, int n) noexcept
{
    return n > 0 ? QString(n, ch) : QString();
}

QString fmtSecs(qint64 ms) noexcept
{
    const double secs = static_cast<double>(ms) / 1000.0;
    // Formats milliseconds as `XX.YYY s`
    return QCoreApplication::translate("UserLog", "%1 s").arg(secs, 0, 'f', 3);
}

QString fmtSecsHuman(qint64 ms) noexcept
{
    QString base = fmtSecs(ms);
    if (ms < 60'000) {
        return base;
    }
    const qint64 totalSecs = ms / 1000;
    const qint64 mins = totalSecs / 60;
    const qint64 remSecs = totalSecs % 60;
    return QCoreApplication::translate("UserLog", "%1  (%2 min %3 s)")
        .arg(base)
        .arg(mins)
        .arg(remSecs);
}

QString fmtLabelDotsValue(const QString &label, int dotFillTarget, const QString &value) noexcept
{
    const int dotCount = qMax(kSummaryMinDots, dotFillTarget - label.length() - 1);
    return QStringLiteral("%1 %2 %3").arg(label, repeated(QLatin1Char('.'), dotCount), value);
}

QString continuationPrefix(bool parentIsLast) noexcept
{
    // 3 outer indent + 1 connector + 6 inner indent = 10 cols total,
    // matching the indentation of the parent line's content area
    return parentIsLast ? QStringLiteral("          ")
                        : QStringLiteral("   ") + kVert + QStringLiteral("      ");
}

QString padRight(const QString &s, int width) noexcept
{
    if (s.length() >= width) {
        return s;
    }
    return s + repeated(QLatin1Char(' '), width - s.length());
}

QString padLeft(const QString &s, int width) noexcept
{
    if (s.length() >= width) {
        return s;
    }
    return repeated(QLatin1Char(' '), width - s.length()) + s;
}

// ---------------------------------------------------------------------------
// Session report rendering
// ---------------------------------------------------------------------------

struct ReportLayout {
    QStringList title;
    QStringList body;
};

ReportLayout buildReportLayout(quint64 totalScripts, quint64 passedScripts, quint64 failedScripts,
                               qint64 totalElapsedMs,
                               const std::vector<qtiva::utils::log::ScriptLine> &scripts) noexcept
{
    ReportLayout layout;

    // Title bar of the playback session report box
    layout.title.append(
        QStringLiteral("  ")
        + QCoreApplication::translate("UserLog", "qtiva · playback session report"));

    // --- Session summary ---
    layout.body.append(QString());
    // Section header above the per-counter rows in the session report.
    layout.body.append(QStringLiteral("  ")
                       + QCoreApplication::translate("UserLog", "Session summary"));

    const QStringList summaryLabels = {
        QCoreApplication::translate("UserLog", "scripts"),
        QCoreApplication::translate("UserLog", "passed"),
        QCoreApplication::translate("UserLog", "failed"),
        QCoreApplication::translate("UserLog", "total elapsed"),
    };

    int maxSummaryLabel = 0;
    for (const auto &l : summaryLabels) {
        maxSummaryLabel = qMax(maxSummaryLabel, l.length());
    }
    // Stable dot-fill column: longest label + 1 (space) + min dots
    const int summaryDotFill = maxSummaryLabel + 1 + kSummaryMinDots;

    const QString summaryValues[]
        = { QString::number(totalScripts), QString::number(passedScripts),
            QString::number(failedScripts), fmtSecsHuman(totalElapsedMs) };

    for (int i = 0; i < summaryLabels.size(); ++i) {
        const bool last = (i == summaryLabels.size() - 1);
        const auto bullet = last ? kCorner : kBranch;
        const QString row
            = QStringLiteral("   ") + bullet + kHoriz + QLatin1Char(' ')
              + fmtLabelDotsValue(summaryLabels.at(i), summaryDotFill, summaryValues[i]);
        layout.body.append(row);
    }

    // --- Scripts ---
    layout.body.append(QString());
    // Section header above the per-script result rows in the session report
    layout.body.append(QCoreApplication::translate("UserLog", "  Scripts"));

    // Index column - right-aligned within a bracket: "[1]", "[12]", ...
    const int idxWidth = QString::number(static_cast<qulonglong>(totalScripts)).length();
    // Path column padded so that the step counts start at the same column
    // regardless of script name length
    int maxPathLen = 0;
    int maxStepCountLen = 0;
    for (const auto &s : scripts) {
        maxPathLen = qMax(maxPathLen, s.path.length());
        maxStepCountLen = qMax(maxStepCountLen, QString::number(s.totalSteps).length());
    }

    for (size_t i = 0; i < scripts.size(); ++i) {
        const auto &s = scripts.at(i);
        const bool last = (i + 1 == scripts.size());
        const auto bullet = last ? kCorner : kBranch;
        const auto status = s.ok ? kCheck : kCross;
        const auto idxStr = QStringLiteral("[%1]").arg(padLeft(QString::number(s.index), idxWidth));
        const auto pathPadded = padRight(s.path, maxPathLen + kPathToStepsGap);
        const auto stepCountPadded = padLeft(QString::number(s.totalSteps), maxStepCountLen);
        const auto tail = QCoreApplication::translate("UserLog", "%1 steps · %2")
                              .arg(stepCountPadded, fmtSecs(s.elapsedMs));
        const QString row = QStringLiteral("   ") + bullet + kHoriz + QLatin1Char(' ') + status
                            + QStringLiteral("  ") + idxStr + QLatin1Char(' ') + pathPadded + tail;
        layout.body.append(row);

        if (!s.ok && (s.failedStepHead.has_value() || s.failedStepDetail.has_value())) {
            const auto contPrefix = continuationPrefix(last);
            if (s.failedStepHead.has_value()) {
                layout.body.append(contPrefix + kCorner + kHoriz + QLatin1Char(' ')
                                   + *s.failedStepHead + QLatin1Char(':'));
                if (s.failedStepDetail.has_value()) {
                    const QString detailIndent = contPrefix + QStringLiteral("   ");
                    layout.body.append(detailIndent + *s.failedStepDetail);
                }
            }
            else {
                layout.body.append(contPrefix + kCorner + kHoriz + QLatin1Char(' ')
                                   + *s.failedStepDetail);
            }
        }
    }

    // --- Result ---
    layout.body.append(QString());
    QString resultLine;
    if (failedScripts == 0) {
        resultLine = QCoreApplication::translate(
                         "UserLog", "  Session result: PASSED (%1 of %2 scripts passed)")
                         .arg(passedScripts)
                         .arg(totalScripts);
    }
    else {
        resultLine = QCoreApplication::translate(
                         "UserLog", "  Session result: FAILED (%1 of %2 scripts did not pass)")
                         .arg(failedScripts)
                         .arg(totalScripts);
    }
    layout.body.append(resultLine);

    return layout;
}

void writeBoxed(const QStringList &title, const QStringList &body) noexcept
{
    int contentMax = 0;
    for (const auto &l : title) {
        contentMax = qMax(contentMax, l.length());
    }
    for (const auto &l : body) {
        contentMax = qMax(contentMax, l.length());
    }
    const int boxWidth = qMax(kBoxWidthFloor, contentMax + kBoxWidthPad);
    const auto hr = repeated(kHr, boxWidth);

    auto &s = out();
    s << hr << '\n';
    for (const auto &l : title) {
        s << l << '\n';
    }
    s << hr << '\n';
    for (const auto &l : body) {
        s << l << '\n';
    }
    s << hr << '\n';
    s.flush();
}
} // namespace

namespace qtiva::utils::log {
void info(const QString &msg) noexcept
{
    auto &s = out();
    s << QLatin1String("[qtiva] ") << msg << '\n';
    s.flush();
}

void error(const QString &msg) noexcept
{
    auto &s = out();
    s << QLatin1String("[qtiva] ") << kCross << QLatin1Char(' ') << msg << '\n';
    s.flush();
}

void appLine(const QString &appId, const QString &line) noexcept
{
    auto &s = out();
    s << QLatin1String("[qtiva | ") << appId << QLatin1String("] ") << line << '\n';
    s.flush();
}

void stepElapsed(bool ok, const QString &apiName, const QString &mappingId, const QString &appId,
                 qint64 elapsedMs) noexcept
{
    QString location;
    if (!mappingId.isEmpty()) {
        location = QStringLiteral(" @ %1").arg(mappingId);
    }
    if (!appId.isEmpty()) {
        location += QStringLiteral(" (%1)").arg(appId);
    }

    auto &s = out();
    s << QLatin1String("[qtiva]  ") << (ok ? kCheck : kCross) << QLatin1Char(' ') << apiName
      << location << QLatin1Char(' ') << kMidDot << QLatin1Char(' ') << fmtSecs(elapsedMs) << '\n';
    s.flush();
}

void criticalBox(const QString &title, const QString &detail) noexcept
{
    QStringList titleBlock;
    // Title bar of the critical-error box (shown when playback cannot even start)
    titleBlock.append(QCoreApplication::translate("UserLog", "  qtiva · session error"));

    QStringList body;
    body.append(QString());
    body.append(QStringLiteral("  ") + title);
    body.append(QString());
    body.append(QStringLiteral("  ") + QString(kCorner) + kHoriz + QLatin1Char(' ') + detail);
    body.append(QString());
    // Closing notice in the critical-error box, after the error detail.
    body.append(QCoreApplication::translate("UserLog", "  No scripts were run."));

    writeBoxed(titleBlock, body);
}

void sessionReport(quint64 totalScripts, quint64 passedScripts, quint64 failedScripts,
                   qint64 totalElapsedMs, const std::vector<ScriptLine> &scripts) noexcept
{
    auto layout
        = buildReportLayout(totalScripts, passedScripts, failedScripts, totalElapsedMs, scripts);
    writeBoxed(layout.title, layout.body);
}
} // namespace qtiva::utils::log
