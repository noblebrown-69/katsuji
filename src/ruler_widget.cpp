#include "ruler_widget.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QTextCursor>
#include <QTextOption>
#include <algorithm>
#include <cmath>

namespace katsuji {

ParagraphRulerState readParagraphRulerState(const QTextBlockFormat& bf) {
    ParagraphRulerState st;
    st.firstLineIndentPx = bf.textIndent();
    st.leftIndentPx = bf.leftMargin();
    st.rightIndentPx = bf.rightMargin();
    const QList<QTextOption::Tab> tabs = bf.tabPositions();
    for (const QTextOption::Tab& t : tabs) {
        if (t.position > 0.0) {
            st.tabStopsPx.push_back(t.position);
        }
    }
    std::sort(st.tabStopsPx.begin(), st.tabStopsPx.end());
    return st;
}

void applyParagraphRulerState(QTextCursor& cursor, const ParagraphRulerState& state) {
    cursor.beginEditBlock();
    QTextBlockFormat bf = cursor.blockFormat();
    bf.setTextIndent(state.firstLineIndentPx);
    bf.setLeftMargin(qMax(0.0, state.leftIndentPx));
    bf.setRightMargin(qMax(0.0, state.rightIndentPx));

    QList<QTextOption::Tab> tabs;
    QVector<double> sorted = state.tabStopsPx;
    std::sort(sorted.begin(), sorted.end());
    for (double pos : sorted) {
        if (pos > 0.0) {
            tabs.append(QTextOption::Tab(pos, QTextOption::LeftTab));
        }
    }
    bf.setTabPositions(tabs);

    QTextCursor blockCursor = cursor;
    if (!blockCursor.hasSelection()) {
        blockCursor.select(QTextCursor::BlockUnderCursor);
    }
    blockCursor.mergeBlockFormat(bf);
    cursor.endEditBlock();
}

RulerWidget::RulerWidget(QWidget* parent) : QWidget(parent) {
    setFixedHeight(26);
    setMouseTracking(true);
    setCursor(Qt::ArrowCursor);
    palette_ = themePalette(ThemeId::KatsujiDark);
    setPageLayoutConfig(layout_);
    setToolTip(QStringLiteral("Drag triangles for first-line, left, and right indents; click track to add a tab stop, drag off to remove"));
}

void RulerWidget::setPageLayoutConfig(const PageLayoutConfig& cfg) {
    layout_ = cfg;
    const QSizeF pagePx = layout_.pageSizePixels(96.0);
    setFixedWidth(static_cast<int>(std::round(pagePx.width())));
    update();
}

void RulerWidget::applyTheme(const ThemePalette& palette) {
    palette_ = palette;
    update();
}

void RulerWidget::setParagraphState(const ParagraphRulerState& state) {
    state_ = state;
    update();
}

double RulerWidget::leftMarginPx() const {
    return layout_.marginLeftIn * 96.0;
}

double RulerWidget::rightMarginPx() const {
    return layout_.marginRightIn * 96.0;
}

double RulerWidget::printableWidthPx() const {
    return qMax(48.0, static_cast<double>(width()) - leftMarginPx() - rightMarginPx());
}

double RulerWidget::snapPx(double px) const {
    constexpr double eighthInch = 96.0 / 8.0; // 12 px
    return std::round(px / eighthInch) * eighthInch;
}

void RulerWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const double w = static_cast<double>(width());
    const double h = static_cast<double>(height());
    const double x0 = leftMarginPx();
    const double x1 = w - rightMarginPx();

    // Base margin background
    p.fillRect(rect(), palette_.chromeBg);
    // Printable track background
    p.fillRect(QRectF(x0, 2.0, qMax(0.0, x1 - x0), h - 4.0), palette_.chromeAltBg);

    // Subtle bottom border
    p.setPen(QPen(palette_.border, 1.0));
    p.drawLine(QPointF(0.0, h - 0.5), QPointF(w, h - 0.5));
    p.drawLine(QPointF(x0, 2.0), QPointF(x0, h - 2.0));
    p.drawLine(QPointF(x1, 2.0), QPointF(x1, h - 2.0));

    // Tick marks (1/8", 1/4", 1/2", 1") measured from printable left edge (x0)
    constexpr double eighth = 96.0 / 8.0; // 12 px
    QFont numFont = font();
    numFont.setPointSizeF(7.5);
    p.setFont(numFont);

    const int maxEighths = static_cast<int>(std::floor((x1 - x0) / eighth));
    for (int i = 0; i <= maxEighths; ++i) {
        const double x = x0 + i * eighth;
        double tickH = 3.0;
        if (i % 8 == 0) {
            tickH = 9.0;
        } else if (i % 4 == 0) {
            tickH = 7.0;
        } else if (i % 2 == 0) {
            tickH = 5.0;
        }
        p.setPen(QPen(palette_.chromeMuted, 1.0));
        p.drawLine(QPointF(x, h - 2.0 - tickH), QPointF(x, h - 2.0));

        if (i > 0 && i % 8 == 0) {
            const int inch = i / 8;
            p.setPen(palette_.chromeMuted);
            p.drawText(QRectF(x - 10.0, 2.0, 20.0, 12.0), Qt::AlignCenter, QString::number(inch));
        }
    }

    // Draw tab stops (crisp L-shaped left-tab symbols)
    p.setPen(QPen(palette_.chromeText, 1.6, Qt::SolidLine, Qt::SquareCap));
    for (int idx = 0; idx < state_.tabStopsPx.size(); ++idx) {
        if (dragTarget_ == DragTarget::TabStop && idx == dragTabIndex_ && dragTabRemoved_) continue;
        const double tx = x0 + state_.tabStopsPx[idx];
        if (tx < x0 || tx > x1) continue;
        p.drawLine(QPointF(tx, h - 10.0), QPointF(tx, h - 4.0));
        p.drawLine(QPointF(tx, h - 4.0), QPointF(tx + 5.0, h - 4.0));
    }

    // Helper to draw brass/accent triangles
    const QColor markerFill = palette_.accent;
    const QColor markerStroke = palette_.chromeBg;

    // 1. First-line indent marker (top-left downward triangle)
    const double firstX = qBound(x0, x0 + state_.leftIndentPx + state_.firstLineIndentPx, x1 - 12.0);
    {
        QPainterPath tri;
        tri.moveTo(firstX - 5.0, 2.0);
        tri.lineTo(firstX + 5.0, 2.0);
        tri.lineTo(firstX, 10.5);
        tri.closeSubpath();
        p.setBrush(markerFill);
        p.setPen(QPen(markerStroke, 0.8));
        p.drawPath(tri);
    }

    // 2. Left/hanging indent marker (bottom-left upward triangle + base)
    const double leftX = qBound(x0, x0 + state_.leftIndentPx, x1 - 12.0);
    {
        QPainterPath tri;
        tri.moveTo(leftX, 14.0);
        tri.lineTo(leftX + 5.0, 21.0);
        tri.lineTo(leftX - 5.0, 21.0);
        tri.closeSubpath();
        p.setBrush(markerFill);
        p.setPen(QPen(markerStroke, 0.8));
        p.drawPath(tri);
        p.fillRect(QRectF(leftX - 4.5, 21.5, 9.0, 2.5), markerFill);
    }

    // 3. Right indent marker (bottom-right upward triangle)
    const double rightX = qBound(x0 + 12.0, x1 - state_.rightIndentPx, x1);
    {
        QPainterPath tri;
        tri.moveTo(rightX, 14.0);
        tri.lineTo(rightX + 5.0, 23.0);
        tri.lineTo(rightX - 5.0, 23.0);
        tri.closeSubpath();
        p.setBrush(markerFill);
        p.setPen(QPen(markerStroke, 0.8));
        p.drawPath(tri);
    }
}

void RulerWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    const double mx = event->position().x();
    const double my = event->position().y();
    const double x0 = leftMarginPx();
    const double x1 = static_cast<double>(width()) - rightMarginPx();

    const double firstX = x0 + state_.leftIndentPx + state_.firstLineIndentPx;
    const double leftX = x0 + state_.leftIndentPx;
    const double rightX = x1 - state_.rightIndentPx;

    dragTarget_ = DragTarget::None;
    dragTabIndex_ = -1;
    dragTabRemoved_ = false;

    if (my <= 12.5 && std::abs(mx - firstX) <= 7.0) {
        dragTarget_ = DragTarget::FirstLine;
    } else if (my >= 12.5 && std::abs(mx - leftX) <= 7.0) {
        dragTarget_ = DragTarget::LeftIndent;
    } else if (my >= 12.5 && std::abs(mx - rightX) <= 7.0) {
        dragTarget_ = DragTarget::RightIndent;
    } else {
        // Check existing tab stops
        for (int i = 0; i < state_.tabStopsPx.size(); ++i) {
            const double tx = x0 + state_.tabStopsPx[i];
            if (std::abs(mx - tx) <= 6.0) {
                dragTarget_ = DragTarget::TabStop;
                dragTabIndex_ = i;
                break;
            }
        }
        // Clicking empty printable track adds a new tab stop
        if (dragTarget_ == DragTarget::None && mx > x0 + 6.0 && mx < x1 - 6.0) {
            const double newPos = qBound(12.0, snapPx(mx - x0), printableWidthPx() - 12.0);
            state_.tabStopsPx.push_back(newPos);
            std::sort(state_.tabStopsPx.begin(), state_.tabStopsPx.end());
            for (int i = 0; i < state_.tabStopsPx.size(); ++i) {
                if (std::abs(state_.tabStopsPx[i] - newPos) < 0.5) {
                    dragTabIndex_ = i;
                    break;
                }
            }
            dragTarget_ = DragTarget::TabStop;
            update();
            emit rulerStateChanged(state_);
        }
    }
}

void RulerWidget::mouseMoveEvent(QMouseEvent* event) {
    if (dragTarget_ == DragTarget::None) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    const double mx = event->position().x();
    const double my = event->position().y();
    const double x0 = leftMarginPx();
    const double x1 = static_cast<double>(width()) - rightMarginPx();
    const double pWidth = printableWidthPx();

    if (dragTarget_ == DragTarget::FirstLine) {
        const double absFirst = qBound(0.0, snapPx(mx - x0), pWidth - state_.rightIndentPx - 24.0);
        state_.firstLineIndentPx = absFirst - state_.leftIndentPx;
    } else if (dragTarget_ == DragTarget::LeftIndent) {
        const double newLeft = qBound(0.0, snapPx(mx - x0), pWidth - state_.rightIndentPx - 24.0);
        state_.leftIndentPx = newLeft;
    } else if (dragTarget_ == DragTarget::RightIndent) {
        const double newRight = qBound(0.0, snapPx(x1 - mx), pWidth - state_.leftIndentPx - 24.0);
        state_.rightIndentPx = newRight;
    } else if (dragTarget_ == DragTarget::TabStop && dragTabIndex_ >= 0 && dragTabIndex_ < state_.tabStopsPx.size()) {
        if (my < -10.0 || my > height() + 10.0) {
            dragTabRemoved_ = true;
        } else {
            dragTabRemoved_ = false;
            state_.tabStopsPx[dragTabIndex_] = qBound(12.0, snapPx(mx - x0), pWidth - 12.0);
        }
    }

    update();
    if (!dragTabRemoved_) {
        emit rulerStateChanged(state_);
    }
}

void RulerWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (dragTarget_ == DragTarget::TabStop && dragTabRemoved_ &&
        dragTabIndex_ >= 0 && dragTabIndex_ < state_.tabStopsPx.size()) {
        state_.tabStopsPx.removeAt(dragTabIndex_);
        emit rulerStateChanged(state_);
    }
    dragTarget_ = DragTarget::None;
    dragTabIndex_ = -1;
    dragTabRemoved_ = false;
    update();
    QWidget::mouseReleaseEvent(event);
}

} // namespace katsuji
