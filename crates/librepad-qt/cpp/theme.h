#pragma once

#include <QColor>
#include <QString>

namespace librepad::ui {

enum class ThemeMode {
    System,
    Dark,
    Light,
};

struct PaletteTokens {
    bool isDark;
    QColor windowBg;
    QColor surfaceBg;
    QColor editorBg;
    QColor editorFg;
    QColor currentLineBg;
    QColor gutterBg;
    QColor gutterFg;
    QColor gutterActiveFg;
    QColor border;
    QColor accent;
    QColor searchMatchBg;
    QColor searchActiveBg;
    QColor mdHeading;
    QColor mdEmphasis;
    QColor mdCode;
    QColor mdQuote;
    QColor mdLink;
};

ThemeMode themeModeFromString(const QString& value);
QString themeModeToString(ThemeMode mode);
QString themeModeLabel(ThemeMode mode);
bool systemPrefersDark();
PaletteTokens resolvePalette(ThemeMode mode);
void applyApplicationTheme(ThemeMode mode);

}  // namespace librepad::ui
