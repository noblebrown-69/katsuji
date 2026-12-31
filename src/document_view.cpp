#include "document_view.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QContextMenuEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>

namespace katsuji {

PageTextEdit::PageTextEdit(QWidget* parent) : KatsujiEditorWidget(parent) {
    setFrameShape(QFrame::NoFrame);
    setAcceptRichText(true);
    setUndoRedoEnabled(true);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setTabChangesFocus(false);
    setTabStopDistance(48.0); // 0.5 in at 96 DPI

    palette_ = themePalette(ThemeId::KatsujiDark);
    applyTheme(palette_);
    setPageLayoutConfig(layout_);

    spellTimer_ = new QTimer(this);
    spellTimer_->setSingleShot(true);
    spellTimer_->setInterval(250);
    connect(spellTimer_, &QTimer::timeout, this, &PageTextEdit::refreshSpellcheck);

    // Safety net for any path that replaces the document contents (clear, setHtml,
    // setMarkdown, undo of a load): Qt resets rootFrame()->frameFormat(), which drops
    // the page margins to 0. Re-stamp them whenever they drift from the layout.
    connect(document(), &QTextDocument::contentsChanged, this, [this]() {
        const QTextFrameFormat f = document()->rootFrame()->frameFormat();
        const double dpi = 96.0;
        if (!qFuzzyCompare(f.leftMargin() + 1.0, layout_.marginLeftIn * dpi + 1.0) ||
            !qFuzzyCompare(f.rightMargin() + 1.0, layout_.marginRightIn * dpi + 1.0) ||
            !qFuzzyCompare(f.topMargin() + 1.0, layout_.marginTopIn * dpi + 1.0) ||
            !qFuzzyCompare(f.bottomMargin() + 1.0, layout_.marginBottomIn * dpi + 1.0) ||
            document()->documentMargin() != 0.0) {
            syncDocumentPageGeometry();
        }
    });

    connect(this, &QTextEdit::textChanged, this, &PageTextEdit::scheduleSpellcheck);
    connect(this, &QTextEdit::cursorPositionChanged, this, &PageTextEdit::scheduleSpellcheck);

    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
            this, [this]() {
                const QSizeF pagePx = layout_.pageSizePixels(96.0);
                const int pageCount = qMax(1, static_cast<int>(std::ceil(
                    document()->documentLayout()->documentSize().height() / pagePx.height())));
                const int desiredH = qMax(static_cast<int>(pagePx.height()),
                                          pageCount * static_cast<int>(pagePx.height()));
                if (minimumHeight() != desiredH) {
                    setFixedHeight(desiredH);
                }
                emit layoutMetricsChanged();
                viewport()->update();
            });
}

void PageTextEdit::setPageLayoutConfig(const PageLayoutConfig& cfg) {
    layout_ = cfg;
    syncDocumentPageGeometry();
    emit layoutMetricsChanged();
    viewport()->update();
}

void PageTextEdit::syncDocumentPageGeometry() {
    const QSizeF pagePx = layout_.pageSizePixels(96.0);
    setFixedWidth(static_cast<int>(std::round(pagePx.width())));

    const double dpi = 96.0;
    const double leftPx = layout_.marginLeftIn * dpi;
    const double rightPx = layout_.marginRightIn * dpi;
    const double topPx = layout_.marginTopIn * dpi;
    const double bottomPx = layout_.marginBottomIn * dpi;

    document()->setPageSize(pagePx);
    document()->setDocumentMargin(0.0);

    QTextFrameFormat rootFmt = document()->rootFrame()->frameFormat();
    rootFmt.setLeftMargin(leftPx);
    rootFmt.setRightMargin(rightPx);
    rootFmt.setTopMargin(topPx);
    rootFmt.setBottomMargin(bottomPx);
    document()->rootFrame()->setFrameFormat(rootFmt);

    // Changing the root frame format does not re-lay-out an empty document, so the
    // caret of a blank page would stay at the previous margin origin (e.g. after
    // File > Page Setup on a fresh document). Force a relayout; this does not mark
    // the document modified or touch the undo stack.
    document()->markContentsDirty(0, document()->characterCount());

    const int pageCount = qMax(1, document()->pageCount());
    setFixedHeight(static_cast<int>(std::round(pageCount * pagePx.height())));
}

void PageTextEdit::restorePageGeometry() {
    syncDocumentPageGeometry();
    setTabStopDistance(48.0); // 0.5 in at 96 DPI
    setTabChangesFocus(false);
    viewport()->update();
}

void PageTextEdit::setShowMarginGuides(bool show) {
    if (showMarginGuides_ == show) return;
    showMarginGuides_ = show;
    viewport()->update();
}

void PageTextEdit::setSpellChecker(SpellChecker* checker, const StyleManager* styles) {
    spellChecker_ = checker;
    styleManager_ = styles;
    refreshSpellcheck();
}

void PageTextEdit::setSpellcheckEnabled(bool enabled) {
    spellcheckEnabled_ = enabled;
    if (!spellcheckEnabled_) {
        setExtraSelections({});
    } else {
        refreshSpellcheck();
    }
}

void PageTextEdit::scheduleSpellcheck() {
    if (spellcheckEnabled_ && spellChecker_ && spellChecker_->isReady()) {
        spellTimer_->start();
    }
}

void PageTextEdit::refreshSpellcheck() {
    if (!spellcheckEnabled_ || !spellChecker_ || !spellChecker_->isReady() || !styleManager_) {
        setExtraSelections({});
        return;
    }

    const int caretPos = textCursor().hasSelection() ? -1 : textCursor().position();
    const QVector<MisspelledSpan> spans = spellChecker_->findMisspellings(document(), *styleManager_, caretPos);

    QList<QTextEdit::ExtraSelection> extras;
    extras.reserve(spans.size());

    QTextCharFormat errFmt;
    errFmt.setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
    errFmt.setUnderlineColor(QColor(QStringLiteral("#d9534f")));

    for (const MisspelledSpan& sp : spans) {
        QTextEdit::ExtraSelection sel;
        QTextCursor c(document());
        c.setPosition(sp.start);
        c.setPosition(sp.start + sp.length, QTextCursor::KeepAnchor);
        sel.cursor = c;
        sel.format = errFmt;
        extras.append(sel);
    }

    setExtraSelections(extras);
}

void PageTextEdit::applyTheme(const ThemePalette& palette) {
    palette_ = palette;
    setChecklistColors(palette.pageText, palette.accent, palette.pageBg);
    setStyleSheet(QStringLiteral(
        "QTextEdit { background-color: %1; color: %2; selection-background-color: %3; selection-color: #161616; }")
                      .arg(palette.pageBg.name(), palette.pageText.name(), palette.accent.name()));
    viewport()->update();
}

void PageTextEdit::applyTypography(const TypographySettings& t) {
    QTextCursor c = textCursor();
    c.beginEditBlock();

    QFont font = QFontDatabase::font(t.family, t.styleName, static_cast<int>(std::round(t.pointSize)));
    if (font.family().isEmpty() && !t.family.isEmpty()) {
        font.setFamily(t.family);
    }
    font.setPointSizeF(t.pointSize);
    font.setKerning(t.kerning);
    font.setLetterSpacing(QFont::AbsoluteSpacing, t.letterSpacingPt);
    font.setStyleStrategy(t.ligatures
                              ? static_cast<QFont::StyleStrategy>(QFont::PreferDefault | QFont::PreferAntialias)
                              : static_cast<QFont::StyleStrategy>(QFont::NoFontMerging | QFont::PreferAntialias));

    QTextCharFormat cf;
    cf.setFont(font);
    c.mergeCharFormat(cf);
    mergeCurrentCharFormat(cf);

    QTextBlockFormat bf = c.blockFormat();
    bf.setLineHeight(t.lineHeightPercent, QTextBlockFormat::ProportionalHeight);
    bf.setTopMargin(t.spaceBeforePt);
    bf.setBottomMargin(t.spaceAfterPt);
    c.mergeBlockFormat(bf);

    c.endEditBlock();
}

void PageTextEdit::insertPageBreak() {
    QTextCursor c = textCursor();
    c.beginEditBlock();
    QTextBlockFormat bf = c.blockFormat();
    bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
    c.insertBlock(bf);
    c.endEditBlock();
    setTextCursor(c);
}

void PageTextEdit::insertFootnote(const QString& footnoteText) {
    if (footnoteText.trimmed().isEmpty()) return;
    ++footnoteCounter_;
    const int num = footnoteCounter_;

    QTextCursor c = textCursor();
    c.beginEditBlock();

    QTextCharFormat supFmt = c.charFormat();
    supFmt.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
    supFmt.setFontPointSize(qMax(7.0, supFmt.fontPointSize() * 0.72));
    c.insertText(QStringLiteral("[%1]").arg(num), supFmt);

    QTextCursor endCursor(document());
    endCursor.movePosition(QTextCursor::End);
    if (num == 1) {
        QTextBlockFormat ruleBf;
        ruleBf.setTopMargin(18.0);
        ruleBf.setBottomMargin(4.0);
        endCursor.insertBlock(ruleBf);
        QTextCharFormat ruleCf;
        ruleCf.setFontPointSize(9.5);
        ruleCf.setForeground(QColor(QStringLiteral("#6d6962")));
        endCursor.insertText(QStringLiteral("────────────────────────"), ruleCf);
    }
    QTextBlockFormat fnBf;
    fnBf.setTopMargin(2.0);
    fnBf.setBottomMargin(2.0);
    endCursor.insertBlock(fnBf);
    QTextCharFormat fnCf;
    fnCf.setFontPointSize(9.5);
    fnCf.setForeground(QColor(QStringLiteral("#3b3833")));
    endCursor.insertText(QStringLiteral("[%1] %2").arg(num).arg(footnoteText.trimmed()), fnCf);

    c.endEditBlock();
}

bool PageTextEdit::insertInlineImage(const QString& imagePath, double maxWidthFraction) {
    QImage img(imagePath);
    if (img.isNull()) return false;

    const QSizeF pagePx = layout_.pageSizePixels(96.0);
    const double contentWidth = pagePx.width() - (layout_.marginLeftIn + layout_.marginRightIn) * 96.0;
    const double maxW = qMax(80.0, contentWidth * maxWidthFraction);

    double targetW = static_cast<double>(img.width());
    double targetH = static_cast<double>(img.height());
    if (targetW > maxW) {
        const double ratio = maxW / targetW;
        targetW = maxW;
        targetH = targetH * ratio;
    }

    const QUrl uri = QUrl::fromLocalFile(QFileInfo(imagePath).absoluteFilePath());
    document()->addResource(QTextDocument::ImageResource, uri, img);

    QTextImageFormat imgFmt;
    imgFmt.setName(uri.toString());
    imgFmt.setWidth(targetW);
    imgFmt.setHeight(targetH);

    QTextCursor c = textCursor();
    c.insertImage(imgFmt);
    return true;
}

DocumentStats PageTextEdit::computeStats() const {
    DocumentStats st;
    const QString text = toPlainText();
    st.characters = text.size();
    static const QRegularExpression wordRe(QStringLiteral(R"(\b\w+\b)"));
    auto it = wordRe.globalMatch(text);
    while (it.hasNext()) {
        it.next();
        ++st.words;
    }
    int explicitBreaks = 0;
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
        if ((b.blockFormat().pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore) != 0) {
            ++explicitBreaks;
        }
    }
    const double pageH = layout_.pageSizePixels(96.0).height();
    const double docH = document()->documentLayout()->documentSize().height();
    const int heightPages = pageH > 1.0 ? qMax(1, static_cast<int>(std::ceil(docH / pageH))) : 1;
    st.pages = qMax(qMax(1, document()->pageCount()), qMax(heightPages, 1 + explicitBreaks));
    return st;
}

void PageTextEdit::contextMenuEvent(QContextMenuEvent* event) {
    QMenu* menu = createStandardContextMenu();

    if (spellcheckEnabled_ && spellChecker_ && spellChecker_->isReady()) {
        QTextCursor wc = cursorForPosition(event->pos());
        wc.select(QTextCursor::WordUnderCursor);
        const QString word = wc.selectedText();
        if (!word.isEmpty() && !spellChecker_->checkWord(word)) {
            QAction* firstAct = menu->actions().isEmpty() ? nullptr : menu->actions().first();
            const QStringList suggestions = spellChecker_->suggest(word, 6);

            if (!suggestions.isEmpty()) {
                for (const QString& sug : suggestions) {
                    auto* act = new QAction(sug, menu);
                    QFont boldFont = act->font();
                    boldFont.setBold(true);
                    act->setFont(boldFont);
                    connect(act, &QAction::triggered, this, [this, wc, sug]() mutable {
                        wc.beginEditBlock();
                        wc.insertText(sug);
                        wc.endEditBlock();
                        setTextCursor(wc);
                        refreshSpellcheck();
                    });
                    menu->insertAction(firstAct, act);
                }
            } else {
                auto* noneAct = new QAction(QStringLiteral("(No spelling suggestions)"), menu);
                noneAct->setEnabled(false);
                menu->insertAction(firstAct, noneAct);
            }

            menu->insertSeparator(firstAct);

            auto* addAct = new QAction(QStringLiteral("Add \"%1\" to Dictionary").arg(word), menu);
            connect(addAct, &QAction::triggered, this, [this, word]() {
                if (spellChecker_) {
                    spellChecker_->addWord(word);
                    refreshSpellcheck();
                }
            });
            menu->insertAction(firstAct, addAct);

            auto* ignAct = new QAction(QStringLiteral("Ignore \"%1\"").arg(word), menu);
            connect(ignAct, &QAction::triggered, this, [this, word]() {
                if (spellChecker_) {
                    spellChecker_->ignoreWord(word);
                    refreshSpellcheck();
                }
            });
            menu->insertAction(firstAct, ignAct);
            menu->insertSeparator(firstAct);
        }
    }

    menu->exec(event->globalPos());
    delete menu;
}

void PageTextEdit::paintEvent(QPaintEvent* event) {
    KatsujiEditorWidget::paintEvent(event);

    const QSizeF pagePx = layout_.pageSizePixels(96.0);
    const double pageH = pagePx.height();
    const double pageW = pagePx.width();
    if (pageH <= 10.0) return;

    const int totalPages = qMax(1, static_cast<int>(std::ceil(height() / pageH)));

    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing, true);

    QFont hfFont = document()->defaultFont();
    hfFont.setPointSizeF(9.0);
    hfFont.setItalic(false);
    hfFont.setBold(false);
    p.setFont(hfFont);

    const double leftX = layout_.marginLeftIn * 96.0;
    const double rightW = pageW - (layout_.marginLeftIn + layout_.marginRightIn) * 96.0;

    for (int page = 1; page <= totalPages; ++page) {
        const double topY = (page - 1) * pageH;

        if (page > 1) {
            QPen sepPen(palette_.deskBg, 2.0);
            p.setPen(sepPen);
            p.drawLine(QPointF(0.0, topY), QPointF(pageW, topY));
            p.setPen(QPen(palette_.border, 1.0, Qt::DashLine));
            p.drawLine(QPointF(12.0, topY + 2.0), QPointF(pageW - 12.0, topY + 2.0));
        }

        if (showMarginGuides_) {
            const double x0 = layout_.marginLeftIn * 96.0;
            const double x1 = pageW - layout_.marginRightIn * 96.0;
            const double y0 = topY + layout_.marginTopIn * 96.0;
            const double y1 = topY + pageH - layout_.marginBottomIn * 96.0;
            const double arm = 15.0;

            p.save();
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setPen(QPen(palette_.marginGuide, 1.0));

            p.drawLine(QPointF(qMax(2.0, x0 - arm), y0), QPointF(x0, y0));
            p.drawLine(QPointF(x0, qMax(topY + 2.0, y0 - arm)), QPointF(x0, y0));

            p.drawLine(QPointF(x1, y0), QPointF(qMin(pageW - 2.0, x1 + arm), y0));
            p.drawLine(QPointF(x1, qMax(topY + 2.0, y0 - arm)), QPointF(x1, y0));

            p.drawLine(QPointF(qMax(2.0, x0 - arm), y1), QPointF(x0, y1));
            p.drawLine(QPointF(x0, y1), QPointF(x0, qMin(topY + pageH - 2.0, y1 + arm)));

            p.drawLine(QPointF(x1, y1), QPointF(qMin(pageW - 2.0, x1 + arm), y1));
            p.drawLine(QPointF(x1, y1), QPointF(x1, qMin(topY + pageH - 2.0, y1 + arm)));

            p.restore();
        }

        p.setPen(palette_.headerFooterText);
        if (!layout_.headerTemplate.trimmed().isEmpty()) {
            const QString hdr = layout_.expandTemplate(layout_.headerTemplate, page, totalPages);
            QRectF hdrRect(leftX, topY + 18.0, rightW, 24.0);
            p.drawText(hdrRect, Qt::AlignRight | Qt::AlignVCenter, hdr);
        }
        if (!layout_.footerTemplate.trimmed().isEmpty()) {
            const QString ftr = layout_.expandTemplate(layout_.footerTemplate, page, totalPages);
            QRectF ftrRect(leftX, topY + pageH - 42.0, rightW, 24.0);
            p.drawText(ftrRect, Qt::AlignCenter, ftr);
        }
    }
}

void PageTextEdit::resizeEvent(QResizeEvent* event) {
    QTextEdit::resizeEvent(event);
}

// ---------------------------------------------------------------------------
// DocumentView
// ---------------------------------------------------------------------------

DocumentView::DocumentView(QWidget* parent) : QWidget(parent) {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // Pinned horizontal ruler strip centered 1:1 with the page sheet
    rulerStrip_ = new QWidget(this);
    auto* rulerLayout = new QHBoxLayout(rulerStrip_);
    rulerLayout->setContentsMargins(36, 0, 36, 0);
    rulerLayout->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    ruler_ = new RulerWidget(rulerStrip_);
    rulerLayout->addWidget(ruler_);
    rootLayout->addWidget(rulerStrip_);

    scrollArea_ = new QScrollArea(this);
    scrollArea_->setWidgetResizable(true);
    scrollArea_->setFrameShape(QFrame::NoFrame);
    scrollArea_->setAlignment(Qt::AlignHCenter | Qt::AlignTop);

    deskWidget_ = new QWidget(scrollArea_);
    auto* deskLayout = new QHBoxLayout(deskWidget_);
    deskLayout->setContentsMargins(36, 22, 36, 48);
    deskLayout->setAlignment(Qt::AlignHCenter | Qt::AlignTop);

    editor_ = new PageTextEdit(deskWidget_);
    auto* shadow = new QGraphicsDropShadowEffect(editor_);
    shadow->setBlurRadius(22.0);
    shadow->setOffset(0.0, 6.0);
    shadow->setColor(QColor(0, 0, 0, 95));
    editor_->setGraphicsEffect(shadow);

    deskLayout->addWidget(editor_);
    scrollArea_->setWidget(deskWidget_);
    rootLayout->addWidget(scrollArea_, 1);

    connect(ruler_, &RulerWidget::rulerStateChanged, this, [this](const ParagraphRulerState& st) {
        QTextCursor c = editor_->textCursor();
        applyParagraphRulerState(c, st);
        editor_->setTextCursor(c);
    });

    palette_ = themePalette(ThemeId::KatsujiDark);
    applyTheme(palette_);
}

void DocumentView::setRulerVisible(bool visible) {
    rulerStrip_->setVisible(visible);
}

bool DocumentView::isRulerVisible() const {
    return rulerStrip_->isVisible();
}

void DocumentView::setPageLayoutConfig(const PageLayoutConfig& cfg) {
    editor_->setPageLayoutConfig(cfg);
    ruler_->setPageLayoutConfig(cfg);
    updatePageSheetGeometry();
}

void DocumentView::applyTheme(const ThemePalette& palette) {
    palette_ = palette;
    const QString bg = palette.deskBg.name();
    rulerStrip_->setStyleSheet(QStringLiteral("QWidget { background-color: %1; border-bottom: 1px solid %2; }")
                                   .arg(palette.chromeBg.name(), palette.border.name()));
    ruler_->applyTheme(palette);
    scrollArea_->setStyleSheet(QStringLiteral("QScrollArea { background-color: %1; }").arg(bg));
    deskWidget_->setStyleSheet(QStringLiteral("QWidget { background-color: %1; }").arg(bg));
    editor_->applyTheme(palette);
}

void DocumentView::updatePageSheetGeometry() {
    deskWidget_->adjustSize();
}

} // namespace katsuji
