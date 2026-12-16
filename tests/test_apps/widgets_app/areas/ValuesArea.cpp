#include "areas/ValuesArea.hpp"

#include "EventLog.hpp"
#include "areas/AreaUtils.hpp"

#include <QCalendarWidget>
#include <QComboBox>
#include <QDial>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QProgressBar>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolBox>
#include <QVBoxLayout>

namespace {
void logValue(QAbstractSlider *slider, EventLog *log)
{
    QObject::connect(slider, &QAbstractSlider::valueChanged, log, [slider, log](int value) {
        log->add(slider, QStringLiteral("value %1").arg(value));
    });
}

template <typename Slider>
Slider *makeSlider(const char *name, Qt::Orientation orientation, QWidget *parent)
{
    auto *slider = areas::makeNamed<Slider>(name, parent);
    slider->setOrientation(orientation);
    slider->setRange(0, 100);
    slider->setSingleStep(1);
    slider->setPageStep(10);
    return slider;
}

QWidget *makePage(const char *name, const QString &text, QWidget *parent)
{
    auto *page = areas::makeNamed<QLabel>(name, parent);
    page->setText(text);
    return page;
}
} // namespace

ValuesArea::ValuesArea(EventLog *log, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("valuesArea"));
    auto *layout = new QVBoxLayout(this);

    // --- Sliders, dial and scroll bar ---
    // Range 0-100, single step 1, page step 10
    {
        auto *group = areas::makeGroup("valuesSlidersGroup", tr("Sliders"), this);
        auto *form = new QFormLayout(group);

        auto *horizontal = makeSlider<QSlider>("valuesSlider", Qt::Horizontal, group);
        logValue(horizontal, log);
        form->addRow(tr("Horizontal slider"), horizontal);

        auto *progress = areas::makeNamed<QProgressBar>("valuesProgress", group);
        progress->setRange(0, 100);
        QObject::connect(horizontal, &QSlider::valueChanged, progress, &QProgressBar::setValue);
        form->addRow(tr("Follows the slider"), progress);

        auto *vertical = makeSlider<QSlider>("valuesVerticalSlider", Qt::Vertical, group);
        vertical->setMinimumHeight(100);
        logValue(vertical, log);
        form->addRow(tr("Vertical slider"), vertical);

        auto *dial = makeSlider<QDial>("valuesDial", Qt::Horizontal, group);
        dial->setNotchesVisible(true);
        logValue(dial, log);
        form->addRow(tr("Dial"), dial);

        auto *scrollBar = makeSlider<QScrollBar>("valuesScrollBar", Qt::Horizontal, group);
        logValue(scrollBar, log);
        form->addRow(tr("Scroll bar"), scrollBar);

        layout->addWidget(group);
    }

    // --- Spin box arrows ---
    {
        auto *group = areas::makeGroup("valuesSpinGroup", tr("Spin box arrows"), this);
        group->setLocale(QLocale::c());
        auto *form = new QFormLayout(group);

        auto *spin = areas::makeNamed<QSpinBox>("valuesSpin", group);
        spin->setRange(0, 100);
        spin->setValue(50);
        QObject::connect(
            spin, qOverload<int>(&QSpinBox::valueChanged), log,
            [spin, log](int value) { log->add(spin, QStringLiteral("value %1").arg(value)); });
        form->addRow(tr("Integer, step 1"), spin);

        auto *doubleSpin = areas::makeNamed<QDoubleSpinBox>("valuesDoubleSpin", group);
        doubleSpin->setRange(0, 10);
        doubleSpin->setSingleStep(0.5);
        doubleSpin->setValue(5);
        QObject::connect(doubleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), log,
                         [doubleSpin, log](double value) {
                             log->add(doubleSpin, QStringLiteral("value %1").arg(value));
                         });
        form->addRow(tr("Decimal, step 0.5"), doubleSpin);

        layout->addWidget(group);
    }

    // --- Combo boxes ---
    {
        auto *group = areas::makeGroup("valuesComboGroup", tr("Combo boxes"), this);
        auto *form = new QFormLayout(group);

        auto *combo = areas::makeNamed<QComboBox>("valuesCombo", group);
        combo->addItems({ tr("Red"), tr("Green"), tr("Blue") });
        QObject::connect(combo, &QComboBox::currentTextChanged, log,
                         [combo, log](const QString &text) {
                             log->add(combo, QStringLiteral("selected ") + text);
                         });
        form->addRow(tr("Combo box"), combo);

        // Font names differ between platforms, scripts that pick one are platform-specific
        auto *font = areas::makeNamed<QFontComboBox>("valuesFontCombo", group);
        QObject::connect(font, &QFontComboBox::currentFontChanged, log,
                         [font, log](const QFont &value) {
                             log->add(font, QStringLiteral("selected ") + value.family());
                         });
        form->addRow(tr("Font combo box"), font);

        layout->addWidget(group);
    }

    // --- Tabs and tool box ---
    {
        auto *group = areas::makeGroup("valuesPagesGroup", tr("Tabs and tool box"), this);
        auto *form = new QFormLayout(group);

        auto *tabs = areas::makeNamed<QTabWidget>("valuesTabs", group);
        tabs->addTab(makePage("valuesTabOne", tr("First tab"), tabs), tr("One"));
        tabs->addTab(makePage("valuesTabTwo", tr("Second tab"), tabs), tr("Two"));
        tabs->addTab(makePage("valuesTabThree", tr("Third tab"), tabs), tr("Three"));
        tabs->setMaximumHeight(100);
        QObject::connect(tabs, &QTabWidget::currentChanged, log, [tabs, log](int index) {
            log->add(tabs, QStringLiteral("tab ") + tabs->tabText(index));
        });
        form->addRow(tr("Tab widget"), tabs);

        auto *toolBox = areas::makeNamed<QToolBox>("valuesToolBox", group);
        toolBox->addItem(makePage("valuesToolPageOne", tr("First page"), toolBox), tr("One"));
        toolBox->addItem(makePage("valuesToolPageTwo", tr("Second page"), toolBox), tr("Two"));
        toolBox->addItem(makePage("valuesToolPageThree", tr("Third page"), toolBox), tr("Three"));
        QObject::connect(toolBox, &QToolBox::currentChanged, log, [toolBox, log](int index) {
            log->add(toolBox, QStringLiteral("page ") + toolBox->itemText(index));
        });
        form->addRow(tr("Tool box"), toolBox);

        layout->addWidget(group);
    }

    // --- Calendar ---
    // C locale: month names and the first day of the week must not depend on the system
    {
        auto *group = areas::makeGroup("valuesCalendarGroup", tr("Calendar"), this);
        auto *groupLayout = new QVBoxLayout(group);

        auto *calendar = areas::makeNamed<QCalendarWidget>("valuesCalendar", group);
        calendar->setLocale(QLocale::c());
        calendar->setSelectedDate(QDate(2026, 1, 15));
        QObject::connect(calendar, &QCalendarWidget::selectionChanged, log, [calendar, log] {
            log->add(calendar,
                     QStringLiteral("date ") + calendar->selectedDate().toString(Qt::ISODate));
        });
        groupLayout->addWidget(calendar);

        layout->addWidget(group);
    }

    layout->addStretch();
}
