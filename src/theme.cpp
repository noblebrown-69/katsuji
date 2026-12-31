#include "theme.h"

#include <QFont>
#include <QPainter>
#include <QPen>
#include <QPixmap>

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
            QColor(QStringLiteral("#6d6962")),  // running header/footer
            QColor(QStringLiteral("#c8ccd4"))   // subtle light-grey corner margin marks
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
            QColor(QStringLiteral("#706c64")),
            QColor(QStringLiteral("#c8ccd4"))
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
            QColor(QStringLiteral("#7b6e5c")),
            QColor(QStringLiteral("#cbbda6"))   // warm parchment corner margin marks
        };
    }
    return themePalette(ThemeId::KatsujiDark);
}

QString themeStyleSheet(const ThemePalette& p) {
    const QString checkedBg = (p.id == ThemeId::KatsujiDark)
        ? QStringLiteral("#16181d")
        : p.chromeAltBg.darker(108).name();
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
            padding: 4px 7px;
        }
        QToolButton:hover, QPushButton:hover {
            border-color: %5;
            background-color: %7;
        }
        QToolButton:checked {
            background-color: %7;
            color: %3;
            border: 1px solid %5;
            border-bottom: 2px solid %5;
        }
        QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit {
            background-color: %2;
            color: %3;
            border: 1px solid %6;
            border-radius: 4px;
            padding: 3px 6px;
        }
        QComboBox QAbstractItemView {
            background-color: %2;
            color: %3;
            border: 1px solid %6;
            selection-background-color: %5;
            selection-color: #161616;
            outline: none;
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
        QStatusBar QLabel {
            color: %4;
            background: transparent;
        }
        QScrollBar:vertical, QScrollBar:horizontal {
            background: %1;
            border: none;
        }
        QScrollBar::handle:vertical, QScrollBar::handle:horizontal {
            background: %6;
            border-radius: 4px;
            min-height: 24px;
            min-width: 24px;
        }
        QScrollBar::handle:hover {
            background: %4;
        }
        QScrollBar::add-line, QScrollBar::sub-line {
            width: 0px;
            height: 0px;
        }
        QScrollBar::add-page, QScrollBar::sub-page {
            background: none;
        }
    )").arg(p.chromeBg.name(),
            p.chromeAltBg.name(),
            p.chromeText.name(),
            p.chromeMuted.name(),
            p.accent.name(),
            p.border.name(),
            checkedBg);
}

QIcon makeToolbarIcon(ToolbarIconKind kind, const ThemePalette& palette) {
    constexpr int logical = 20;
    constexpr int dpr = 2;
    QPixmap pm(logical * dpr, logical * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QColor fg = palette.chromeText;
    const QColor accent = palette.accent;

    auto drawGlyph = [&](const QString& ch, bool bold, bool italic, double ptSize, QRectF rect) {
        QFont f(QStringLiteral("Liberation Serif"));
        f.setStyleHint(QFont::Serif);
        f.setBold(bold);
        f.setItalic(italic);
        f.setPointSizeF(ptSize);
        p.setFont(f);
        p.setPen(fg);
        p.drawText(rect, Qt::AlignCenter, ch);
    };

    auto drawAlignLines = [&](Qt::Alignment align) {
        QPen pen(fg, 1.8, Qt::SolidLine, Qt::RoundCap);
        p.setPen(pen);
        const double ys[4] = {4.5, 8.2, 11.9, 15.6};
        const double widths[4] = {14.0, 9.5, 13.0, 8.0};
        const double leftMargin = 3.0;
        const double fullWidth = 14.0;

        for (int i = 0; i < 4; ++i) {
            const double w = (align == Qt::AlignJustify) ? fullWidth : widths[i];
            double x0 = leftMargin;
            if (align == Qt::AlignHCenter) {
                x0 = leftMargin + (fullWidth - w) * 0.5;
            } else if (align == Qt::AlignRight) {
                x0 = leftMargin + (fullWidth - w);
            }
            p.drawLine(QPointF(x0, ys[i]), QPointF(x0 + w, ys[i]));
        }
    };

    switch (kind) {
    case ToolbarIconKind::Bold:
        drawGlyph(QStringLiteral("B"), true, false, 13.5, QRectF(0, 0, logical, logical));
        break;
    case ToolbarIconKind::Italic:
        drawGlyph(QStringLiteral("I"), false, true, 14.0, QRectF(0, 0, logical, logical));
        break;
    case ToolbarIconKind::Underline:
        drawGlyph(QStringLiteral("U"), false, false, 12.5, QRectF(0, -1.5, logical, logical - 1.0));
        p.setPen(QPen(accent, 1.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(4.5, 16.5), QPointF(15.5, 16.5));
        break;
    case ToolbarIconKind::AlignLeft:
        drawAlignLines(Qt::AlignLeft);
        break;
    case ToolbarIconKind::AlignCenter:
        drawAlignLines(Qt::AlignHCenter);
        break;
    case ToolbarIconKind::AlignRight:
        drawAlignLines(Qt::AlignRight);
        break;
    case ToolbarIconKind::AlignJustify:
        drawAlignLines(Qt::AlignJustify);
        break;
    }

    p.end();
    QIcon icon;
    icon.addPixmap(pm);
    return icon;
}

} // namespace katsuji
