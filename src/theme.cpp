#include "theme.h"

namespace katsuji {

ThemePalette themePalette(ThemeId id) {
    switch (id) {
    case ThemeId::KatsujiDark:
        return ThemePalette{
            ThemeId::KatsujiDark,
            QStringLiteral("Katsuji Dark"),
            QColor(QStringLiteral("#1b1c20")),  // obsidian desk
            QColor(QStringLiteral("#23252b")),  // chrome
            QColor(QStringLiteral("#2d3038")),  // chrome alt
            QColor(QStringLiteral("#ece8df")),  // warm ivory text
            QColor(QStringLiteral("#9d988c")),  // muted
            QColor(QStringLiteral("#c9a259")),  // warm brass accent
            QColor(QStringLiteral("#3a3d46")),  // border
            QColor(QStringLiteral("#ffffff")),  // crisp ink-on-paper sheet
            QColor(QStringLiteral("#1a1a1a")),  // ink
            QColor(QStringLiteral("#0d0e11")),  // page shadow
            QColor(QStringLiteral("#6d6962"))   // running header/footer
        };
    case ThemeId::KatsujiLight:
        return ThemePalette{
            ThemeId::KatsujiLight,
            QStringLiteral("Katsuji Light"),
            QColor(QStringLiteral("#e5e3de")),
            QColor(QStringLiteral("#f5f4f0")),
            QColor(QStringLiteral("#ebe9e3")),
            QColor(QStringLiteral("#22211e")),
            QColor(QStringLiteral("#6c6962")),
            QColor(QStringLiteral("#8f6224")),
            QColor(QStringLiteral("#d2cfc7")),
            QColor(QStringLiteral("#ffffff")),
            QColor(QStringLiteral("#191919")),
            QColor(QStringLiteral("#b8b5ad")),
            QColor(QStringLiteral("#706c64"))
        };
    case ThemeId::MonasteryParchment:
        return ThemePalette{
            ThemeId::MonasteryParchment,
            QStringLiteral("Monastery Parchment"),
            QColor(QStringLiteral("#d9cfbc")),
            QColor(QStringLiteral("#efe7d7")),
            QColor(QStringLiteral("#e5dac4")),
            QColor(QStringLiteral("#2e261d")),
            QColor(QStringLiteral("#766855")),
            QColor(QStringLiteral("#8c4a27")),
            QColor(QStringLiteral("#cbbda4")),
            QColor(QStringLiteral("#fbf7ee")),  // warm parchment page
            QColor(QStringLiteral("#241e17")),
            QColor(QStringLiteral("#b8aa92")),
            QColor(QStringLiteral("#7b6e5c"))
        };
    }
    return themePalette(ThemeId::KatsujiDark);
}

QString themeStyleSheet(const ThemePalette& p) {
    return QStringLiteral(R"(
        QMainWindow, QDialog {
            background-color: %1;
            color: %3;
        }
        QMenuBar {
            background-color: %1;
            color: %3;
            border-bottom: 1px solid %6;
        }
        QMenuBar::item:selected, QMenu::item:selected {
            background-color: %5;
            color: #161616;
        }
        QMenu {
            background-color: %2;
            color: %3;
            border: 1px solid %6;
        }
        QToolBar {
            background-color: %1;
            border-bottom: 1px solid %6;
            spacing: 4px;
            padding: 4px 6px;
        }
        QToolButton, QPushButton {
            background-color: %2;
            color: %3;
            border: 1px solid %6;
            border-radius: 4px;
            padding: 3px 8px;
        }
        QToolButton:hover, QPushButton:hover {
            border-color: %5;
        }
        QToolButton:checked {
            background-color: %5;
            color: #161616;
            border-color: %5;
        }
        QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit {
            background-color: %2;
            color: %3;
            border: 1px solid %6;
            border-radius: 4px;
            padding: 3px 6px;
        }
        QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus, QLineEdit:focus {
            border-color: %5;
        }
        QDockWidget {
            color: %3;
            titlebar-close-icon: none;
        }
        QDockWidget::title {
            background-color: %2;
            padding: 6px 8px;
            border-bottom: 1px solid %6;
            font-weight: 600;
        }
        QTreeWidget {
            background-color: %1;
            color: %3;
            border: none;
        }
        QTreeWidget::item:selected {
            background-color: %5;
            color: #161616;
        }
        QStatusBar {
            background-color: %1;
            color: %4;
            border-top: 1px solid %6;
        }
    )").arg(p.chromeBg.name(),
            p.chromeAltBg.name(),
            p.chromeText.name(),
            p.chromeMuted.name(),
            p.accent.name(),
            p.border.name());
}

} // namespace katsuji
