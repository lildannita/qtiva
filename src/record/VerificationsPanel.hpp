#pragma once

#include <QWidget>
#include "cpp/RecordData.hpp"

QT_BEGIN_NAMESPACE
class QJsonArray;
class QJsonObject;
class QLabel;
class QLineEdit;
class QPushButton;
class QSortFilterProxyModel;
class QStackedWidget;
class QStandardItemModel;
class QTreeView;
class QTableView;
QT_END_NAMESPACE

namespace qtiva::app {
class AppManager;
} // namespace qtiva::app

namespace qtiva::record {
/// Panel for inspecting GUI element properties and adding verification steps
/// to the recorded test script.
///
/// Workflow:
///   1. User switches to Verification mode (RecordController sends kSetMode).
///   2. User clicks an element in the AUT - agent sends kVerificationData.
///   3. This panel populates the tree and properties table.
///   4. User can click tree items to re-select elements (kSelectElement sent to agent).
///   5. Agent responds with kVerificationProperties - table is updated.
///   6. User checks desired properties and clicks Accept to add to RecordData.
class VerificationsPanel : public QWidget {
    Q_OBJECT
public:
    explicit VerificationsPanel(app::AppManager &appManager, core::RecordData &recordData,
                                QWidget *parent = nullptr) noexcept;

    /// Populate the tree and properties from a kVerificationData message.
    /// Switches from the placeholder to the main UI.
    void setVerificationData(const QString &instanceId, const QJsonObject &msg) noexcept;

    /// Update only the properties table from a kVerificationProperties message.
    void updateProperties(const QJsonObject &msg) noexcept;

    /// Reset to the placeholder state (e.g. source app closed, mode switched).
    void reset() noexcept;

private:
    app::AppManager &appManager_;
    core::RecordData &recordData_;
};

} // namespace qtiva::record
