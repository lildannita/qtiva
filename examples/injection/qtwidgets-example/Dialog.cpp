#include "Dialog.hpp"
#include "ui_Dialog.h"

#include <QString>

Dialog::Dialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::Dialog)
{
    ui->setupUi(this);
    connect(ui->pushButton, &QPushButton::clicked, this, &Dialog::updateLabelText);
    updateLabelText();
}

Dialog::~Dialog()
{
    delete ui;
}

void Dialog::updateLabelText() noexcept
{
    const auto isChecked = ui->pushButton->isChecked();
    const auto text = QStringLiteral("Button is %1checked").arg(isChecked ? "" : "not ");
    ui->label->setText(text);
}
