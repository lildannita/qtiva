#pragma once

#include <QApplication>
#include <QFontMetrics>
#include <QPalette>
#include <QString>
#include <QFrame>

namespace qtiva::record::style {
/// Thin separator initializer.
inline QFrame *initSeparator(QWidget *parent, bool isHorizontal = false) noexcept
{
    auto *separator = new QFrame(parent);
    separator->setFrameShape(isHorizontal ? QFrame::HLine : QFrame::VLine);
    separator->setFrameShadow(QFrame::Plain);
    return separator;
}

/// Base unit derived from the default font height.
inline int baseUnit() noexcept
{
    static const int unit = QFontMetrics(QApplication::font()).height();
    return unit;
}

/// Scale a logical value by the base unit.
inline int scaled(double factor) noexcept
{
    return static_cast<int>(baseUnit() * factor + 0.5);
}

// --- Icon sizes ---

/// Toolbar icon size (main action buttons).
inline int toolbarIconSize() noexcept
{
    return scaled(2.0);
}

/// Small inline icon size (inside list rows, tabs).
inline int smallIconSize() noexcept
{
    return scaled(1.3);
}

/// Tiny icon size (status indicators, inline buttons in tables).
inline int tinyIconSize() noexcept
{
    return scaled(1.1);
}

// --- Spacing and margins ---

/// Standard content margin for panels.
inline int panelMargin() noexcept
{
    return scaled(0.5);
}

/// Compact spacing between items in dense lists.
inline int compactSpacing() noexcept
{
    return scaled(0.15);
}

/// Standard spacing between form elements.
inline int formSpacing() noexcept
{
    return scaled(0.4);
}

/// Minimum width for the main dialog.
inline int dialogMinWidth() noexcept
{
    return scaled(32.0);
}

/// Minimum height for multiline text inputs.
inline int textEditMinHeight() noexcept
{
    return scaled(5.0);
}

/// Maximum width for short input fields (instance ID).
inline int shortFieldMaxWidth() noexcept
{
    return scaled(12.0);
}

/// Minimum width for label columns in running app rows.
inline int labelColumnMinWidth() noexcept
{
    return scaled(6.0);
}

/// Fixed height for scrollable panel sections (running apps list, tree view).
inline int fixedPanelHeight() noexcept
{
    return scaled(12.0);
}

// --- Platform-adaptive color tokens ---

namespace color {
    /// Muted text color for placeholders, disabled states.
    inline QColor muted() noexcept
    {
        auto c = QApplication::palette().color(QPalette::WindowText);
        c.setAlphaF(0.45f);
        return c;
    }

    /// Subtle border/separator color.
    inline QColor border() noexcept
    {
        return QApplication::palette().color(QPalette::Mid);
    }

    /// Accent color (follows platform highlight).
    inline QColor accent() noexcept
    {
        return QApplication::palette().color(QPalette::Highlight);
    }

    /// Error/warning color.
    inline QColor error() noexcept
    {
        return QColor(0xDC, 0x36, 0x45);
    }

    /// Row hover/alternate background.
    inline QColor alternateBase() noexcept
    {
        return QApplication::palette().color(QPalette::AlternateBase);
    }

    /// Slightly darker background for grouped sections (e.g. running apps list).
    inline QColor sectionBackground() noexcept
    {
        return QApplication::palette().color(QPalette::Window).darker(108);
    }
} // namespace color

// --- Cross-platform stylesheet ---

/// Generate the global stylesheet applied to the RecordController dialog.
inline QString dialogStyleSheet() noexcept
{
    const int bu = baseUnit();
    const int radius = bu / 4;
    const int padS = bu / 4;
    const int padM = bu / 3;
    const int padL = bu / 2;

    const auto borderCol = color::border().name();
    const auto accentCol = color::accent().name();
    const auto mutedCol = color::muted().name(QColor::HexArgb);
    const auto errorCol = color::error().name();
    const auto altBase = color::alternateBase().name();

    // Build stylesheet with explicit string concatenation (no arg() ambiguity)
    // With QT_USE_QSTRINGBUILDER, "+" gives a proxy that refers to the temporaries, hence QString
    const auto px = [](int v) -> QString { return QString::number(v) + QStringLiteral("px"); };

    QString ss;

    // --- QToolButton (toolbar) ---
    ss += QStringLiteral(R"(
        QToolButton {
            border: 1px solid transparent;
            border-radius: %1;
            padding: %2 %3;
        }
        QToolButton:hover {
            background-color: %4;
        }
        QToolButton:checked {
            border-color: %5;
            background-color: %4;
        }
        QToolButton:disabled {
            color: %6;
        }
    )")
              .arg(px(radius), px(padM), px(padL), altBase, accentCol, mutedCol);

    // --- QTabWidget ---
    ss += QStringLiteral(R"(
        QTabWidget::pane {
            border: 1px solid %1;
            border-radius: %2;
            padding: %3;
        }
        QTabBar::tab {
            padding: %4 %5;
            border: 1px solid transparent;
            border-top-left-radius: %2;
            border-top-right-radius: %2;
        }
        QTabBar::tab:selected {
            border-bottom-color: %6;
        }
        QTabBar::tab:hover:!selected {
            background-color: %7;
        }
    )")
              .arg(borderCol, px(radius), px(padM), px(padS), px(padL), accentCol, altBase);

    // --- QTableWidget ---
    ss += QStringLiteral(R"(
        QTableWidget {
            alternate-background-color: %1;
            gridline-color: %2;
        }
        QHeaderView::section {
            padding: %3;
            border: none;
            border-bottom: 1px solid %2;
        }
    )")
              .arg(altBase, borderCol, px(padS));

    // --- QLineEdit / QComboBox ---
    ss += QStringLiteral(R"(
        QLineEdit, QComboBox {
            padding: %1;
            border: 1px solid %2;
            border-radius: %3;
        }
        QLineEdit:focus, QComboBox:focus {
            border-color: %4;
        }
    )")
              .arg(px(padS), borderCol, px(radius), accentCol);

    // --- QPushButton ---
    ss += QStringLiteral(R"(
        QPushButton {
            padding: %1 %2;
            border: 1px solid %3;
            border-radius: %4;
        }
        QPushButton:hover {
            background-color: %5;
        }
        QPushButton:pressed {
            background-color: %6;
        }
    )")
              .arg(px(padS), px(padL), borderCol, px(radius), altBase, accentCol);

    // --- QPlainTextEdit ---
    ss += QStringLiteral(R"(
        QPlainTextEdit {
            border: 1px solid %1;
            border-radius: %2;
            padding: %3;
        }
        QPlainTextEdit:focus {
            border-color: %4;
        }
    )")
              .arg(borderCol, px(radius), px(padM), accentCol);

    // --- Validation error state (via dynamic property) ---
    ss += QStringLiteral(R"(
        QLineEdit[validationError="true"] {
            border-color: %1;
        }
    )")
              .arg(errorCol);

    return ss;
}
} // namespace qtiva::record::style
