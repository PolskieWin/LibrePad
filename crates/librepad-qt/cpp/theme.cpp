#include "theme.h"

#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleFactory>
#include <QStyleHints>

namespace librepad::ui {

ThemeMode themeModeFromString(const QString& value) {
    const QString lower = value.trimmed().toLower();
    if (lower == QLatin1String("dark")) {
        return ThemeMode::Dark;
    }
    if (lower == QLatin1String("light")) {
        return ThemeMode::Light;
    }
    return ThemeMode::System;
}

QString themeModeToString(ThemeMode mode) {
    switch (mode) {
        case ThemeMode::Dark:
            return QStringLiteral("dark");
        case ThemeMode::Light:
            return QStringLiteral("light");
        case ThemeMode::System:
            return QStringLiteral("system");
    }
    return QStringLiteral("system");
}

QString themeModeLabel(ThemeMode mode) {
    switch (mode) {
        case ThemeMode::Dark:
            return QStringLiteral("Dark");
        case ThemeMode::Light:
            return QStringLiteral("Light");
        case ThemeMode::System:
            return QStringLiteral("System");
    }
    return QStringLiteral("System");
}

bool systemPrefersDark() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (const QStyleHints* hints = QGuiApplication::styleHints()) {
        const Qt::ColorScheme scheme = hints->colorScheme();
        if (scheme == Qt::ColorScheme::Dark) {
            return true;
        }
        if (scheme == Qt::ColorScheme::Light) {
            return false;
        }
    }
#endif
    const QPalette basePal = QGuiApplication::palette();
    return basePal.color(QPalette::Window).lightness() < 128;
}

PaletteTokens resolvePalette(ThemeMode mode) {
    const bool dark = (mode == ThemeMode::Dark) ||
                      (mode == ThemeMode::System && systemPrefersDark());

    if (dark) {
        // Low-contrast, eye-friendly charcoal palette (no harsh pure #000/#FFF glare).
        return PaletteTokens{
            true,
            QColor(0x1E, 0x22, 0x2A),  // windowBg
            QColor(0x25, 0x2A, 0x34),  // surfaceBg
            QColor(0x18, 0x1B, 0x21),  // editorBg
            QColor(0xD5, 0xDC, 0xE6),  // editorFg
            QColor(0x22, 0x27, 0x31),  // currentLineBg
            QColor(0x1B, 0x1E, 0x25),  // gutterBg
            QColor(0x5E, 0x67, 0x78),  // gutterFg
            QColor(0xA9, 0xB4, 0xC7),  // gutterActiveFg
            QColor(0x32, 0x38, 0x44),  // border
            QColor(0x61, 0xAF, 0xEF),  // accent
            QColor(0x3B, 0x4E, 0x66),  // searchMatchBg
            QColor(0x7A, 0x5C, 0x2E),  // searchActiveBg
            QColor(0x7C, 0xB7, 0xF5),  // mdHeading
            QColor(0xE0, 0xAF, 0x68),  // mdEmphasis
            QColor(0x98, 0xC3, 0x79),  // mdCode
            QColor(0x88, 0x92, 0xA6),  // mdQuote
            QColor(0x56, 0xB6, 0xC2),  // mdLink
        };
    }

    return PaletteTokens{
        false,
        QColor(0xF3, 0xF4, 0xF6),  // windowBg
        QColor(0xE8, 0xEA, 0xEF),  // surfaceBg
        QColor(0xFC, 0xFC, 0xFD),  // editorBg
        QColor(0x24, 0x29, 0x2F),  // editorFg
        QColor(0xEF, 0xF3, 0xF8),  // currentLineBg
        QColor(0xF3, 0xF5, 0xF8),  // gutterBg
        QColor(0x8B, 0x94, 0x9E),  // gutterFg
        QColor(0x3B, 0x43, 0x4B),  // gutterActiveFg
        QColor(0xD4, 0xD9, 0xE1),  // border
        QColor(0x09, 0x69, 0xDA),  // accent
        QColor(0xFF, 0xEA, 0x9F),  // searchMatchBg
        QColor(0xF6, 0xB9, 0x54),  // searchActiveBg
        QColor(0x05, 0x50, 0xAE),  // mdHeading
        QColor(0x9A, 0x67, 0x00),  // mdEmphasis
        QColor(0x11, 0x63, 0x29),  // mdCode
        QColor(0x57, 0x60, 0x6A),  // mdQuote
        QColor(0x09, 0x69, 0xDA),  // mdLink
    };
}

void applyApplicationTheme(ThemeMode mode) {
    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
        qApp->setStyle(fusion);
    }

    const PaletteTokens t = resolvePalette(mode);
    QPalette pal;
    pal.setColor(QPalette::Window, t.windowBg);
    pal.setColor(QPalette::WindowText, t.editorFg);
    pal.setColor(QPalette::Base, t.editorBg);
    pal.setColor(QPalette::AlternateBase, t.surfaceBg);
    pal.setColor(QPalette::ToolTipBase, t.surfaceBg);
    pal.setColor(QPalette::ToolTipText, t.editorFg);
    pal.setColor(QPalette::Text, t.editorFg);
    pal.setColor(QPalette::Button, t.surfaceBg);
    pal.setColor(QPalette::ButtonText, t.editorFg);
    pal.setColor(QPalette::BrightText, t.editorFg);
    pal.setColor(QPalette::Link, t.accent);
    pal.setColor(QPalette::Highlight, t.accent);
    pal.setColor(QPalette::HighlightedText, t.isDark ? QColor(0x14, 0x17, 0x1C) : Qt::white);
    pal.setColor(QPalette::Mid, t.border);
    pal.setColor(QPalette::Dark, t.border);
    pal.setColor(QPalette::Shadow, t.border);

    const QColor disabledFg = t.gutterFg;
    pal.setColor(QPalette::Disabled, QPalette::Text, disabledFg);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabledFg);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, disabledFg);

    qApp->setPalette(pal);

    const QString qss = QStringLiteral(
        "QMainWindow::separator { background: %1; width: 1px; height: 1px; }"
        "QMenuBar { background: %2; border-bottom: 1px solid %1; padding: 2px 4px; }"
        "QMenuBar::item { padding: 4px 8px; border-radius: 4px; }"
        "QMenuBar::item:selected { background: %3; }"
        "QMenu { background: %3; border: 1px solid %1; padding: 4px; }"
        "QMenu::item { padding: 5px 22px 5px 10px; border-radius: 4px; }"
        "QMenu::item:selected { background: %4; color: %5; }"
        "QTabWidget::pane { border-top: 1px solid %1; border-left: none; border-right: none; border-bottom: none; }"
        "QTabBar::tab { background: %2; color: %6; padding: 6px 12px; border: none; border-right: 1px solid %1; min-width: 90px; max-width: 240px; }"
        "QTabBar::tab:selected { background: %7; color: %8; border-bottom: 2px solid %4; }"
        "QTabBar::tab:hover:!selected { background: %3; }"
        "QToolBar { background: %2; border-bottom: 1px solid %1; spacing: 4px; padding: 2px 6px; }"
        "QStatusBar { background: %2; border-top: 1px solid %1; color: %6; }"
        "QStatusBar::item { border: none; }"
    )
        .arg(t.border.name())
        .arg(t.windowBg.name())
        .arg(t.surfaceBg.name())
        .arg(t.accent.name())
        .arg(t.isDark ? QStringLiteral("#14171C") : QStringLiteral("#FFFFFF"))
        .arg(t.gutterActiveFg.name())
        .arg(t.editorBg.name())
        .arg(t.editorFg.name());

    qApp->setStyleSheet(qss);
}

}  // namespace librepad::ui
