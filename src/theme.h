#pragma once

#include <QColor>
#include <QString>

namespace katsuji {

enum class ThemeId {
    KatsujiDark,
    KatsujiLight,
    MonasteryParchment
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
};

ThemePalette themePalette(ThemeId id);
QString themeStyleSheet(const ThemePalette& p);

} // namespace katsuji
