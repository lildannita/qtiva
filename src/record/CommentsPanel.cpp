#include "CommentsPanel.hpp"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLoggingCategory>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "record/Style.hpp"

namespace qtiva::record {
CommentsPanel::CommentsPanel(core::RecordData &recordData, QWidget *parent) noexcept
    : QWidget(parent)
    , recordData_(recordData)
{
    const auto panelMargin = style::panelMargin();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(panelMargin, panelMargin, panelMargin, panelMargin);
    layout->setSpacing(style::formSpacing());

    commentEdit_ = new QPlainTextEdit(this);
    commentEdit_->setPlaceholderText(tr("Enter comment text..."));
    commentEdit_->setMinimumHeight(style::textEditMinHeight());
    commentEdit_->setTabChangesFocus(false);
    layout->addWidget(commentEdit_);

    auto *bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(style::formSpacing());

    blockCheckBox_ = new QCheckBox(tr("Block comment (/* */)"), this);
    bottomRow->addWidget(blockCheckBox_);
    bottomRow->addStretch();

    auto *saveButton = new QPushButton(tr("Save Comment"), this);
    bottomRow->addWidget(saveButton);

    layout->addLayout(bottomRow);

    connect(saveButton, &QPushButton::clicked, this, [this] {
        const QString text = commentEdit_->toPlainText().trimmed();
        if (text.isEmpty()) {
            return;
        }
        recordData_.addComment(text, blockCheckBox_->isChecked());
        commentEdit_->clear();
    });
}
} // namespace qtiva::record
