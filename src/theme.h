#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

namespace katsuji {

enum class ThemeId {
    KatsujiDark,
    KatsujiLight,
    MonasteryParchment
};

enum class ToolbarIconKind {
    Bold,
    Italic,
    Underline,
    AlignLeft,
    AlignCenter,
    AlignRight,
    AlignJustify
};

struct ThemePalette {
    ThemeId id;
    QString name;
    QColor deskBg;
    QColor chromeBg;
    QColor chromeAltBg;
    QColor chromeText;
    QColor chromeMuted;
    QColor accent;
    QColor border;
    QColor pageBg;
    QColor pageText;
    QColor pageShadow;
    QColor headerFooterText;
    QColor marginGuide;
};

ThemePalette themePalette(ThemeId id);
QString themeStyleSheet(const ThemePalette& p);
QIcon makeToolbarIcon(ToolbarIconKind kind, const ThemePalette& p);

} // namespace katsuji
