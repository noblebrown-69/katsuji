#pragma once

#include "page_layout.h"
#include "theme.h"

#include <QTextBlockFormat>
#include <QVector>
#include <QWidget>

class QTextCursor;

namespace katsuji {

struct ParagraphRulerState {
    double firstLineIndentPx = 0.0; // relative to leftIndentPx (QTextBlockFormat::textIndent)
    double leftIndentPx = 0.0;      // QTextBlockFormat::leftMargin
    double rightIndentPx = 0.0;     // QTextBlockFormat::rightMargin
    QVector<double> tabStopsPx;     // sorted left tab stops relative to left margin
};

ParagraphRulerState readParagraphRulerState(const QTextBlockFormat& bf);
void applyParagraphRulerState(QTextCursor& cursor, const ParagraphRulerState& state);

class RulerWidget : public QWidget {
    Q_OBJECT
public:
    explicit RulerWidget(QWidget* parent = nullptr);

    void setPageLayoutConfig(const PageLayoutConfig& cfg);
    void applyTheme(const ThemePalette& palette);
    void setParagraphState(const ParagraphRulerState& state);
    const ParagraphRulerState& paragraphState() const { return state_; }

signals:
    void rulerStateChanged(const ParagraphRulerState& state);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    enum class DragTarget {
        None,
        FirstLine,
        LeftIndent,
        RightIndent,
        TabStop
    };

    double snapPx(double px) const;
    double leftMarginPx() const;
    double rightMarginPx() const;
    double printableWidthPx() const;

    PageLayoutConfig layout_;
    ThemePalette palette_;
    ParagraphRulerState state_;

    DragTarget dragTarget_ = DragTarget::None;
    int dragTabIndex_ = -1;
    bool dragTabRemoved_ = false;
};

} // namespace katsuji
