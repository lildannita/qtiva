#include "VerificationsPanel.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QStyle>
#include <QStyleFactory>
#include <QTableView>
#include <QTreeView>
#include <QVBoxLayout>

#include "app/AppManager.hpp"
#include "common/ipc_protocol.hpp"
#include "record/Style.hpp"
#include "utils/QtivaStackWidget.hpp"

Q_LOGGING_CATEGORY(lcVerifPanel, "qtiva.record.verif")

namespace qtiva::record {
VerificationsPanel::VerificationsPanel(app::AppManager &appManager, core::RecordData &recordData,
                                       QWidget *parent) noexcept
    : QWidget(parent)
    , appManager_(appManager)
    , recordData_(recordData)
{
    const auto panelMargin = style::panelMargin();
    const auto spacing = style::formSpacing();

    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(panelMargin, panelMargin, panelMargin, panelMargin);
    outerLayout->setSpacing(0);

    mainStack_ = new utils::QtivaStackWidget(this);
    outerLayout->addWidget(mainStack_);

    // ======== Page 0: Placeholder ========
    placeholderLabel_ = new QLabel(tr("Click on an element in a running application\nto display "
                                      "its property tree for verification."),
                                   mainStack_);
    placeholderLabel_->setAlignment(Qt::AlignCenter);
    placeholderLabel_->setWordWrap(true);
    mainStack_->addWidget(placeholderLabel_);

    // ======== Page 1: Main verification UI ========
    auto *mainPage = new QWidget(mainStack_);
    auto *mainLayout = new QVBoxLayout(mainPage);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(spacing);

    // Tree view
    treeModel_ = new QStandardItemModel(this);
    treeModel_->setHorizontalHeaderLabels({ tr("Element") });
    treeView_ = new QTreeView(mainPage);
    treeView_->setModel(treeModel_);
    treeView_->setHeaderHidden(true);
    treeView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    treeView_->setSelectionMode(QAbstractItemView::SingleSelection);
    treeView_->setFixedHeight(style::fixedPanelHeight());
    mainLayout->addWidget(treeView_);
    connect(treeView_, &QTreeView::clicked, this, &VerificationsPanel::onTreeItemClicked);

    // Horizontal separator
    mainLayout->addWidget(style::initSeparator(mainPage, true));

    // Filter input
    filterEdit_ = new QLineEdit(mainPage);
    filterEdit_->setPlaceholderText(tr("Filter properties..."));
    filterEdit_->setClearButtonEnabled(true);
    mainLayout->addWidget(filterEdit_);

    // Properties table
    propsModel_ = new QStandardItemModel(0, 2, this);
    propsModel_->setHorizontalHeaderLabels({ tr("Property"), tr("Value") });

    propsProxy_ = new QSortFilterProxyModel(this);
    propsProxy_->setSourceModel(propsModel_);
    propsProxy_->setFilterCaseSensitivity(Qt::CaseInsensitive);
    propsProxy_->setFilterKeyColumn(-1); // Filter across all columns.

    propsTableView_ = new QTableView(mainPage);

#ifdef Q_OS_MACOS
    // Avoid incorrect native item-view checkbox rendering on macOS.
    if (auto *fusionStyle = QStyleFactory::create(QStringLiteral("Fusion"))) {
        fusionStyle->setParent(propsTableView_);
        propsTableView_->setStyle(fusionStyle);
    }
#endif

    propsTableView_->setModel(propsProxy_);
    propsTableView_->setSelectionMode(QAbstractItemView::SingleSelection);
    propsTableView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    propsTableView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    propsTableView_->setAlternatingRowColors(true);
    propsTableView_->verticalHeader()->setVisible(false);
    propsTableView_->setFixedHeight(style::fixedPanelHeight());

    auto *header = propsTableView_->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(0, QHeaderView::Interactive);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setMinimumSectionSize(40);

    mainLayout->addWidget(propsTableView_);

    connect(filterEdit_, &QLineEdit::textChanged, propsProxy_,
            &QSortFilterProxyModel::setFilterFixedString);
    connect(propsTableView_, &QTableView::clicked, this,
            &VerificationsPanel::onPropertiesRowClicked);

    // Bottom buttons row
    auto *buttonsRow = new QHBoxLayout();
    buttonsRow->setSpacing(spacing);

    selectAllButton_ = new QPushButton(tr("Select All"), mainPage);
    selectAllButton_->setToolTip(tr("Check all visible properties"));
    buttonsRow->addWidget(selectAllButton_);

    clearSelectionButton_ = new QPushButton(tr("Clear Selection"), mainPage);
    clearSelectionButton_->setToolTip(tr("Uncheck all visible properties"));
    buttonsRow->addWidget(clearSelectionButton_);

    buttonsRow->addWidget(style::initSeparator(mainPage));

    acceptButton_ = new QPushButton(tr("Accept Selection"), mainPage);
    acceptButton_->setToolTip(tr("Add checked properties as verification steps"));
    acceptButton_->setEnabled(false);
    buttonsRow->addWidget(acceptButton_);

    mainLayout->addLayout(buttonsRow);

    connect(selectAllButton_, &QPushButton::clicked, this,
            [this] { handleMassiveSelection(true); });
    connect(clearSelectionButton_, &QPushButton::clicked, this,
            [this] { handleMassiveSelection(false); });
    connect(acceptButton_, &QPushButton::clicked, this, &VerificationsPanel::onAcceptClicked);

    mainStack_->addWidget(mainPage);

    // Start on the placeholder page
    mainStack_->setCurrentIndex(0);
}

void VerificationsPanel::setVerificationData(const QString &instanceId,
                                             const QJsonObject &msg) noexcept
{
    currentInstanceId_ = instanceId;

    const auto tree = msg.value(QLatin1String(ipc::key::kElementTree)).toArray();
    const auto props = msg.value(QLatin1String(ipc::key::kProperties)).toObject();

    populateTree(tree);
    populateProperties(props);

    mainStack_->setCurrentIndex(1);
}

void VerificationsPanel::updateProperties(const QJsonObject &msg) noexcept
{
    // A reply to an earlier click: its properties are of another element
    const auto path = msg.value(QLatin1String(ipc::key::kSelectedPath)).toString();
    if (path != currentElementPath_) {
        qCDebug(lcVerifPanel) << "Ignoring properties of" << path << "while" << currentElementPath_
                              << "is selected";
        return;
    }
    const auto props = msg.value(QLatin1String(ipc::key::kProperties)).toObject();
    populateProperties(props);
}

void VerificationsPanel::reset() noexcept
{
    currentInstanceId_.clear();
    currentElementPath_.clear();
    treeModel_->clear();
    propsModel_->removeRows(0, propsModel_->rowCount());
    filterEdit_->clear();
    mainStack_->setCurrentIndex(0);
    acceptButton_->setEnabled(false);
}

// ============================================================================
// Tree interaction
// ============================================================================

void VerificationsPanel::onTreeItemClicked(const QModelIndex &index) noexcept
{
    if (!index.isValid()) {
        return;
    }

    const auto *item = treeModel_->itemFromIndex(index);
    assert(item != nullptr);

    const auto path = item->data(TreeDataRole::PathRole).toString();
    assert(!path.isEmpty());
    if (path == currentElementPath_) {
        return;
    }

    const auto address = item->data(TreeDataRole::AddressRole).toString();
    currentElementPath_ = path;
    // The old element's properties must not be accepted for the new one
    populateProperties({});

    assert(!currentInstanceId_.isEmpty());
    const auto msg = QJsonObject{
        { QLatin1String(ipc::key::kType), QLatin1String(ipc::msg::kSelectElement) },
        { QLatin1String(ipc::key::kPath), path },
        { QLatin1String(ipc::key::kAddress), address },
    };
    appManager_.sendMessage(currentInstanceId_, msg);
}

// ============================================================================
// Properties table interaction
// ============================================================================

void VerificationsPanel::onPropertiesRowClicked(const QModelIndex &proxyIndex) noexcept
{
    if (!proxyIndex.isValid()) {
        return;
    }

    // Map to source model to toggle check state
    const auto sourceIndex = propsProxy_->mapToSource(proxyIndex);
    const auto sourceRow = sourceIndex.row();

    auto *item = propsModel_->item(sourceRow, 0);
    assert(item != nullptr);
    if (!item->isCheckable()) {
        return;
    }
    const auto currentState = item->checkState();
    const auto newState = currentState == Qt::Checked ? Qt::Unchecked : Qt::Checked;
    item->setCheckState(newState);
    updateAcceptButton();
}

void VerificationsPanel::handleMassiveSelection(bool isSelected) noexcept
{
    // Check/uncheck all VISIBLE rows (those that pass the current filter)
    const auto proxyRows = propsProxy_->rowCount();
    for (int i = 0; i < proxyRows; i++) {
        const auto sourceIndex = propsProxy_->mapToSource(propsProxy_->index(i, 0));
        auto *item = propsModel_->item(sourceIndex.row(), 0);
        assert(item != nullptr);
        if (!item->isCheckable()) {
            continue;
        }
        item->setCheckState(isSelected ? Qt::Checked : Qt::Unchecked);
    }
    updateAcceptButton();
}

void VerificationsPanel::updateAcceptButton() noexcept
{
    // Rows hidden by the filter stay checked and are accepted too
    bool anyChecked = false;
    const auto rows = propsModel_->rowCount();
    for (int i = 0; i < rows && !anyChecked; ++i) {
        const auto *item = propsModel_->item(i, 0);
        assert(item != nullptr);
        anyChecked = item->checkState() == Qt::Checked;
    }
    acceptButton_->setEnabled(anyChecked);
}

void VerificationsPanel::onAcceptClicked() noexcept
{
    assert(!currentInstanceId_.isEmpty());
    assert(!currentElementPath_.isEmpty());

    // Iterate ALL rows in the source model, add checked ones as verifications
    const auto rows = propsModel_->rowCount();
    size_t added = 0;
    for (int i = 0; i < rows; i++) {
        auto *checkItem = propsModel_->item(i, 0);
        assert(checkItem != nullptr);
        if (checkItem->checkState() != Qt::Checked) {
            continue;
        }
        recordData_.addVerification(currentInstanceId_, currentElementPath_, checkItem->text(),
                                    checkItem->data(ValueJsonRole).toString());
        checkItem->setCheckState(Qt::Unchecked);
        added++;
    }
    acceptButton_->setEnabled(false);

    qCInfo(lcVerifPanel) << "Added" << added << "verification(s) for" << currentInstanceId_
                         << "element" << currentElementPath_;
}

// ============================================================================
// Internal helpers
// ============================================================================

void VerificationsPanel::populateTree(const QJsonArray &elements) noexcept
{
    treeModel_->clear();
    treeModel_->setHorizontalHeaderLabels({ tr("Element") });

    if (elements.isEmpty()) {
        return;
    }

    // Flat list with parent_index
    QVector<QStandardItem *> items;
    items.reserve(elements.size());

    // Build a map: array index -> QStandardItem*
    for (int i = 0; i < elements.size(); ++i) {
        const auto elem = elements[i].toObject();
        const auto path = elem.value(QLatin1String(ipc::key::kPath)).toString();
        const auto objectName = elem.value(QLatin1String(ipc::key::kObjectName)).toString();
        const auto className = elem.value(QLatin1String(ipc::key::kClassName)).toString();
        const auto address = elem.value(QLatin1String(ipc::key::kAddress)).toString();
        const int parentIdx = elem.value(QLatin1String(ipc::key::kParentIndex)).toInt(-1);
        const auto elemId = objectName.isEmpty()
                                ? className
                                : QStringLiteral("%1 (%2)").arg(className, objectName);

        auto *item = new QStandardItem(elemId);
        item->setEditable(false);
        item->setData(path, TreeDataRole::PathRole);
        item->setData(address, TreeDataRole::AddressRole);
        item->setData(className, TreeDataRole::ClassNameRole);
        item->setData(objectName, TreeDataRole::ObjectNameRole);
        item->setToolTip(QStringLiteral("%1\n%2").arg(path, address));

        // TODO: maybe just `parentIdx == -1`? But if we will have more than 1 root?
        if (parentIdx < 0 || parentIdx >= items.size()) {
            // Root element
            treeModel_->appendRow(item);
        }
        else {
            items[parentIdx]->appendRow(item);
        }

        items.append(item);
    }

    // Expand only the first level (root's direct children visible)
    if (treeModel_->rowCount() > 0) {
        const auto rootIndex = treeModel_->index(0, 0);
        treeView_->expand(rootIndex);

        // Select the root element
        treeView_->setCurrentIndex(rootIndex);
        currentElementPath_ = items[0]->data(TreeDataRole::PathRole).toString();
    }
}

void VerificationsPanel::populateProperties(const QJsonObject &properties) noexcept
{
    // Clear existing rows
    propsModel_->removeRows(0, propsModel_->rowCount());
    filterEdit_->clear();
    acceptButton_->setEnabled(false);

    // Populate rows from the JSON object:
    // { "propertyName": { "display": "text", "value": <JSON> }, ... }
    const auto keys = properties.keys();
    for (const auto &key : keys) {
        const auto property = properties.value(key).toObject();
        const auto value = property.value(QLatin1String(ipc::key::kValue));

        auto *nameItem = new QStandardItem(key);
        nameItem->setEditable(false);
        auto *valueItem
            = new QStandardItem(property.value(QLatin1String(ipc::key::kDisplay)).toString());
        valueItem->setEditable(false);
        // A check state without the checkable flag still shows the box
        nameItem->setCheckState(Qt::Unchecked);
        if (value.isUndefined()) {
            nameItem->setEnabled(false);
            valueItem->setEnabled(false);
            nameItem->setToolTip(tr("Values of this type cannot be verified"));
        }
        else {
            nameItem->setCheckable(true);
            // Wrapped in an array: QJsonDocument takes no bare scalar
            const auto json = QString::fromUtf8(
                QJsonDocument(QJsonArray{ value }).toJson(QJsonDocument::Compact));
            nameItem->setData(json.mid(1, json.size() - 2), ValueJsonRole);
        }

        propsModel_->appendRow({ nameItem, valueItem });
    }

    QTimer::singleShot(0, this, [this]() {
        if (!propsColumnsInitialized_) {
            const int totalWidth = propsTableView_->viewport()->width();
            if (totalWidth > 0) {
                propsTableView_->setColumnWidth(0, totalWidth * 0.4);
                propsColumnsInitialized_ = true;
            }
        }
    });
}
} // namespace qtiva::record
