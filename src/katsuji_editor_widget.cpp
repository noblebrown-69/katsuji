#include "katsuji_editor_widget.h"
#include <QTextTable>

#include <QAbstractTextDocumentLayout>
#include <QEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>

namespace katsuji {

KatsujiEditorWidget::KatsujiEditorWidget(QWidget* parent) : QTextEdit(parent) {
    setAcceptRichText(true);
    setUndoRedoEnabled(true);
    setTabChangesFocus(false);
    setMouseTracking(true);
    if (viewport()) viewport()->setMouseTracking(true);
}

QPointF KatsujiEditorWidget::viewportContentOffset() const {
    return QPointF(
        -static_cast<double>(horizontalScrollBar() ? horizontalScrollBar()->value() : 0),
        -static_cast<double>(verticalScrollBar() ? verticalScrollBar()->value() : 0));
}

void KatsujiEditorWidget::setChecklistColors(const QColor& textColor,
                                             const QColor& accentColor,
                                             const QColor& pageBg) {
    checklistTextColor_ = textColor;
    checklistAccentColor_ = accentColor;
    checklistPageBg_ = pageBg;
    refreshChecklistVisuals();
    if (viewport()) viewport()->update();
}

void KatsujiEditorWidget::refreshChecklistVisuals() {
    QTextDocument* doc = document();
    if (!doc) return;
    const bool wasModified = doc->isModified();
    const bool prevUndo = doc->isUndoRedoEnabled();
    doc->setUndoRedoEnabled(false);
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (isChecklistBlock(b) && isChecklistDone(b)) {
            QTextCursor bc(b);
            applyChecklistDoneVisuals(bc, true, checklistTextColor_, checklistPageBg_);
        }
    }
    doc->setUndoRedoEnabled(prevUndo);
    doc->setModified(wasModified);
}

void KatsujiEditorWidget::setSemanticHtml(const QString& html) {
    SemanticHtmlLoadOptions opts;
    opts.textColor = checklistTextColor_;
    opts.pageBg = checklistPageBg_;
    const QFont df = document()->defaultFont();
    opts.defaultFontFamily = df.family();
    opts.defaultFontPt = df.pointSizeF() > 0.0 ? df.pointSizeF() : 12.0;
    loadSemanticHtml(document(), html, opts);
    if (moveCheckedToBottom_) {
        const bool prevUndo = document()->isUndoRedoEnabled();
        document()->setUndoRedoEnabled(false);
        moveCheckedItemsToBottom(document(), checklistTextColor_, checklistPageBg_);
        document()->setUndoRedoEnabled(prevUndo);
        document()->setModified(false);
    }
    if (viewport()) viewport()->update();
}

QString KatsujiEditorWidget::semanticHtml() const {
    return toSemanticHtml(document());
}

void KatsujiEditorWidget::insertNormalizedHtml(const QString& html) {
    SemanticHtmlLoadOptions opts;
    opts.textColor = checklistTextColor_;
    opts.pageBg = checklistPageBg_;
    const QFont df = document()->defaultFont();
    opts.defaultFontFamily = df.family();
    opts.defaultFontPt = df.pointSizeF() > 0.0 ? df.pointSizeF() : 12.0;
    QTextCursor c = textCursor();
    insertSemanticHtml(c, html, opts);
    setTextCursor(c);
    if (viewport()) viewport()->update();
}

void KatsujiEditorWidget::setMoveCheckedToBottom(bool enabled) {
    moveCheckedToBottom_ = enabled;
    if (enabled && document()) {
        moveCheckedItemsToBottom(document(), checklistTextColor_, checklistPageBg_);
        if (viewport()) viewport()->update();
    }
}

void KatsujiEditorWidget::toggleChecklistBlock(int blockNumber, bool emitLedgerSignal) {
    QTextDocument* doc = document();
    if (!doc || syncingLedger_) return;
    QTextBlock b = doc->findBlockByNumber(blockNumber);
    if (!isChecklistBlock(b)) return;

    const bool newChecked = !isChecklistDone(b);
    const QString lid = checklistLedgerId(b);

    QTextCursor cur(b);
    cur.beginEditBlock();

    QTextBlockFormat bf = b.blockFormat();
    bf.setProperty(PropChecked, newChecked);
    cur.setBlockFormat(bf);
    applyChecklistDoneVisuals(cur, newChecked, checklistTextColor_, checklistPageBg_);

    if (ledgerSyncEnabled_ && !lid.isEmpty()) {
        syncingLedger_ = true;
        syncChecklistLedgerId(doc, blockNumber, lid, newChecked, checklistTextColor_, checklistPageBg_);
        syncingLedger_ = false;
    }

    if (moveCheckedToBottom_) {
        moveCheckedItemsToBottom(doc, checklistTextColor_, checklistPageBg_);
    }

    cur.endEditBlock();
    if (viewport()) viewport()->update();

    emit checklistItemToggled(blockNumber, newChecked, lid);
    if (emitLedgerSignal && newChecked && !lid.isEmpty()) {
        emit ledgerCheckRequested(lid);
    }
}

void KatsujiEditorWidget::toggleCurrentChecklistItem() {
    const QTextBlock b = textCursor().block();
    if (isChecklistBlock(b)) {
        toggleChecklistBlock(b.blockNumber(), true);
    }
}

void KatsujiEditorWidget::toggleChecklist() {
    QTextDocument* doc = document();
    if (!doc) return;
    QTextCursor cur = textCursor();
    const int startPos = cur.selectionStart();
    const int endPos = cur.selectionEnd();
    const QTextBlock firstB = doc->findBlock(startPos);
    const QTextBlock lastB = doc->findBlock(endPos);
    if (!firstB.isValid() || !lastB.isValid()) return;

    bool allChecklist = true;
    for (QTextBlock b = firstB; b.isValid(); b = b.next()) {
        if (!isChecklistBlock(b)) {
            allChecklist = false;
            break;
        }
        if (b == lastB) break;
    }

    cur.beginEditBlock();
    for (QTextBlock b = firstB; b.isValid(); b = b.next()) {
        QTextCursor bc(b);
        if (allChecklist) {
            if (isChecklistDone(b)) {
                applyChecklistDoneVisuals(bc, false, checklistTextColor_, checklistPageBg_);
            }
            bc.setBlockFormat(clearChecklistBlockFormat(b.blockFormat()));
        } else {
            if (QTextList* list = b.textList()) {
                list->remove(b);
            }
            if (!isChecklistBlock(b)) {
                bc.setBlockFormat(makeChecklistBlockFormat(b.blockFormat(), false, 0));
            }
        }
        if (b == lastB) break;
    }
    cur.endEditBlock();
    if (viewport()) viewport()->update();
}

void KatsujiEditorWidget::applyHeadingLevel(int level) {
    QTextDocument* doc = document();
    if (!doc) return;
    QTextCursor cur = textCursor();
    const QTextBlock firstB = doc->findBlock(cur.selectionStart());
    const QTextBlock lastB = doc->findBlock(cur.selectionEnd());
    if (!firstB.isValid() || !lastB.isValid()) return;

    const double basePt = document()->defaultFont().pointSizeF() > 0.0 ? document()->defaultFont().pointSizeF() : 12.0;
    const double targetPt = (level == 1) ? basePt * 1.6
                          : (level == 2) ? basePt * 1.35
                          : (level == 3) ? basePt * 1.15
                          : basePt;

    cur.beginEditBlock();
    for (QTextBlock b = firstB; b.isValid(); b = b.next()) {
        if (isChecklistBlock(b) || b.textList()) {
            if (b == lastB) break;
            continue;
        }
        QTextBlockFormat bf = b.blockFormat();
        bf.setHeadingLevel(qBound(0, level, 3));
        if (level > 0) {
            bf.setTopMargin(level == 1 ? 6.0 : 12.0);
            bf.setBottomMargin(level == 1 ? 8.0 : 4.0);
        } else {
            bf.setTopMargin(3.0);
            bf.setBottomMargin(4.0);
        }
        QTextCursor bc(b);
        bc.setBlockFormat(bf);

        QTextCharFormat cf;
        cf.setFontPointSize(targetPt);
        cf.setFontWeight(level > 0 ? QFont::Bold : QFont::Normal);
        bc.movePosition(QTextCursor::StartOfBlock);
        bc.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        if (bc.hasSelection()) bc.mergeCharFormat(cf);
        bc.setBlockCharFormat(cf);

        if (b == lastB) break;
    }
    cur.endEditBlock();
}

int KatsujiEditorWidget::hitTestCheckboxBlock(const QPoint& viewportPos) const {
    const QTextDocument* doc = document();
    if (!doc) return -1;
    const QAbstractTextDocumentLayout* layout = doc->documentLayout();
    if (!layout) return -1;
    const QPointF offset = viewportContentOffset();
    const QPointF pt(viewportPos);

    QTextBlock startB = cursorForPosition(QPoint(0, qMax(0, viewportPos.y() - 32))).block();
    if (startB.previous().isValid()) startB = startB.previous();
    if (!startB.isValid()) startB = doc->begin();
    for (QTextBlock b = startB; b.isValid(); b = b.next()) {
        if (!b.isVisible()) continue;
        const QRectF br = layout->blockBoundingRect(b).translated(offset);
        if (br.top() > pt.y() + 8.0) break;
        if (!isChecklistBlock(b)) continue;
        const QRectF box = checkboxRectForBlock(b, layout, offset).adjusted(-4.0, -4.0, 4.0, 4.0);
        if (box.contains(pt)) return b.blockNumber();
    }
    return -1;
}

bool KatsujiEditorWidget::event(QEvent* e) {
    if (e->type() == QEvent::ShortcutOverride) {
        auto* ke = static_cast<QKeyEvent*>(e);
        const bool ctrl = (ke->modifiers() & Qt::ControlModifier) != 0;
        const bool shift = (ke->modifiers() & Qt::ShiftModifier) != 0;
        const bool alt = (ke->modifiers() & Qt::AltModifier) != 0;
        if (ctrl && !shift && !alt && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)) {
            if (isChecklistBlock(textCursor().block())) {
                e->accept();
                return true;
            }
        }
        if (ctrl && shift && !alt && ke->key() == Qt::Key_C) {
            e->accept();
            return true;
        }
    }
    return QTextEdit::event(e);
}

void KatsujiEditorWidget::paintEvent(QPaintEvent* event) {
    QTextEdit::paintEvent(event);
    if (!viewport() || !document()) return;

    QPainter painter(viewport());
    const QPointF offset = viewportContentOffset();
    paintChecklistBoxes(painter, document(), event->rect(), offset,
                        checklistTextColor_, checklistAccentColor_, checklistPageBg_);

    // Paint horizontal rules for PropHr blocks
    const QAbstractTextDocumentLayout* layout = document()->documentLayout();
    if (layout) {
        QColor hrCol = checklistTextColor_;
        hrCol.setAlpha(70);
        painter.setPen(QPen(hrCol, 1.0));
        QTextBlock startB = cursorForPosition(QPoint(0, event->rect().top())).block();
        if (startB.previous().isValid()) startB = startB.previous();
        if (!startB.isValid()) startB = document()->begin();
        for (QTextBlock b = startB; b.isValid(); b = b.next()) {
            const QRectF br = layout->blockBoundingRect(b).translated(offset);
            if (br.top() > event->rect().bottom()) break;
            if (!b.blockFormat().property(PropHr).toBool()) continue;
            if (br.bottom() < event->rect().top()) continue;
            const double y = br.center().y();
            painter.drawLine(QPointF(br.left(), y), QPointF(br.right(), y));
        }
    }
}

void KatsujiEditorWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const int bn = hitTestCheckboxBlock(event->pos());
        if (bn >= 0) {
            toggleChecklistBlock(bn, true);
            event->accept();
            return;
        }
    }
    QTextEdit::mousePressEvent(event);
}

void KatsujiEditorWidget::mouseMoveEvent(QMouseEvent* event) {
    if (viewport()) {
        const int bn = hitTestCheckboxBlock(event->pos());
        viewport()->setCursor(bn >= 0 ? Qt::PointingHandCursor : Qt::IBeamCursor);
    }
    QTextEdit::mouseMoveEvent(event);
}

bool KatsujiEditorWidget::handleChecklistEnter(QTextCursor& cur) {
    const QTextBlock b = cur.block();
    if (!isChecklistBlock(b)) return false;

    const int depth = checklistDepth(b);
    cur.beginEditBlock();
    if (cur.hasSelection()) cur.removeSelectedText();

    if (b.text().trimmed().isEmpty()) {
        if (depth > 0) {
            // Nested empty item: outdent one level first
            QTextBlockFormat bf = makeChecklistBlockFormat(b.blockFormat(), false, depth - 1);
            cur.setBlockFormat(bf);
        } else {
            // Top-level empty item: exit checklist into a normal paragraph
            applyChecklistDoneVisuals(cur, false, checklistTextColor_, checklistPageBg_);
            cur.setBlockFormat(clearChecklistBlockFormat(b.blockFormat()));
        }
        cur.endEditBlock();
        setTextCursor(cur);
        if (viewport()) viewport()->update();
        return true;
    }

    // Split item at caret into two checklist items; new item is unchecked & has no ledger id.
    QTextBlockFormat newBf = makeChecklistBlockFormat(QTextBlockFormat{}, false, depth);
    QTextCharFormat cleanCf = cur.charFormat();
    cleanCf.setFontStrikeOut(false);
    cleanCf.clearForeground();

    cur.insertBlock(newBf, cleanCf);
    // If the original item was checked, the split tail inherited strikeout/dimming; clear it on the new unchecked item.
    if (isChecklistDone(b)) {
        applyChecklistDoneVisuals(cur, false, checklistTextColor_, checklistPageBg_);
        cur.movePosition(QTextCursor::StartOfBlock);
    }
    cur.endEditBlock();
    setTextCursor(cur);
    if (viewport()) viewport()->update();
    return true;
}

bool KatsujiEditorWidget::handleChecklistBackspace(QTextCursor& cur) {
    if (cur.hasSelection()) return false;
    const QTextBlock b = cur.block();
    if (!isChecklistBlock(b)) return false;
    if (cur.positionInBlock() != 0) return false;

    const int depth = checklistDepth(b);
    cur.beginEditBlock();

    if (b.text().isEmpty()) {
        if (depth > 0) {
            cur.setBlockFormat(makeChecklistBlockFormat(b.blockFormat(), isChecklistDone(b), depth - 1,
                                                        checklistLedgerId(b), checklistLedgerKind(b)));
        } else {
            applyChecklistDoneVisuals(cur, false, checklistTextColor_, checklistPageBg_);
            cur.setBlockFormat(clearChecklistBlockFormat(b.blockFormat()));
        }
        cur.endEditBlock();
        setTextCursor(cur);
        if (viewport()) viewport()->update();
        return true;
    }

    const QTextBlock prev = b.previous();
    if (depth > 0 && (!isChecklistBlock(prev) || checklistDepth(prev) < depth)) {
        cur.setBlockFormat(makeChecklistBlockFormat(b.blockFormat(), isChecklistDone(b), depth - 1,
                                                    checklistLedgerId(b), checklistLedgerKind(b)));
        cur.endEditBlock();
        setTextCursor(cur);
        if (viewport()) viewport()->update();
        return true;
    }

    if (isChecklistBlock(prev)) {
        // Merge current item into end of previous checklist item
        const int mergePos = prev.position() + prev.length() - 1;
        cur.deletePreviousChar(); // joins blocks, keeping prev's block format
        cur.setPosition(mergePos);
        if (isChecklistDone(prev)) {
            applyChecklistDoneVisuals(cur, true, checklistTextColor_, checklistPageBg_);
            cur.setPosition(mergePos);
        }
        cur.endEditBlock();
        setTextCursor(cur);
        if (viewport()) viewport()->update();
        return true;
    }

    // First checklist item in a list: convert to normal paragraph, keeping text
    applyChecklistDoneVisuals(cur, false, checklistTextColor_, checklistPageBg_);
    cur.setBlockFormat(clearChecklistBlockFormat(b.blockFormat()));
    cur.endEditBlock();
    setTextCursor(cur);
    if (viewport()) viewport()->update();
    return true;
}

bool KatsujiEditorWidget::handleChecklistTab(QTextCursor& cur, bool outdent) {
    const QTextBlock b = cur.block();
    if (!isChecklistBlock(b)) return false;

    const int depth = checklistDepth(b);
    int newDepth = depth;
    if (outdent) {
        if (depth <= 0) return true; // swallow Shift+Tab at depth 0
        newDepth = depth - 1;
    } else {
        const QTextBlock prev = b.previous();
        if (!isChecklistBlock(prev)) return true; // can't indent first item
        const int maxDepth = checklistDepth(prev) + 1;
        newDepth = qMin(depth + 1, maxDepth);
        if (newDepth == depth) return true;
    }

    cur.beginEditBlock();
    QTextBlockFormat bf = makeChecklistBlockFormat(b.blockFormat(), isChecklistDone(b), newDepth,
                                                   checklistLedgerId(b), checklistLedgerKind(b));
    cur.setBlockFormat(bf);
    cur.endEditBlock();
    setTextCursor(cur);
    if (viewport()) viewport()->update();
    return true;
}

bool KatsujiEditorWidget::tryAutoformatChecklistOnSpace() {
    QTextCursor cur = textCursor();
    if (cur.hasSelection()) return false;
    const QTextBlock b = cur.block();
    if (!b.isValid() || cur.positionInBlock() > 12 || isChecklistBlock(b) || b.textList()) return false;

    const QString before = b.text().left(cur.positionInBlock());
    static const QRegularExpression re(QStringLiteral("^\\s*(?:[-*\\x{2022}]\\s*)?\\[([ xX]?)\\]$"));
    const auto m = re.match(before);
    if (!m.hasMatch()) return false;

    const bool done = !m.captured(1).isEmpty() && m.captured(1) != QLatin1String(" ");
    cur.beginEditBlock();
    cur.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
    cur.removeSelectedText();
    cur.setBlockFormat(makeChecklistBlockFormat(b.blockFormat(), done, 0));
    if (done) applyChecklistDoneVisuals(cur, true, checklistTextColor_, checklistPageBg_);
    cur.endEditBlock();
    setTextCursor(cur);
    if (viewport()) viewport()->update();
    return true;
}

void KatsujiEditorWidget::keyPressEvent(QKeyEvent* event) {
    const bool ctrl = (event->modifiers() & Qt::ControlModifier) != 0;
    const bool shift = (event->modifiers() & Qt::ShiftModifier) != 0;
    const bool alt = (event->modifiers() & Qt::AltModifier) != 0;

    if (ctrl && shift && !alt && event->key() == Qt::Key_C) {
        toggleChecklist();
        event->accept();
        return;
    }

    QTextCursor cur = textCursor();
    if (isChecklistBlock(cur.block())) {
        if (ctrl && !shift && !alt && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
            toggleCurrentChecklistItem();
            event->accept();
            return;
        }
        if (!ctrl && !shift && !alt && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
            if (handleChecklistEnter(cur)) {
                event->accept();
                return;
            }
        }
        if (!ctrl && !alt && event->key() == Qt::Key_Backspace) {
            if (handleChecklistBackspace(cur)) {
                event->accept();
                return;
            }
        }
        if (!ctrl && !alt && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)) {
            const bool outdent = shift || (event->key() == Qt::Key_Backtab);
            if (handleChecklistTab(cur, outdent)) {
                event->accept();
                return;
            }
        }
    } else {
        if (!ctrl && !alt && event->key() == Qt::Key_Space) {
            if (tryAutoformatChecklistOnSpace()) {
                event->accept();
                return;
            }
        }
    }

    // Qt 6.4's QTextEdit inserts a tab character inside table cells; move between cells instead
    // (Tab in the last cell adds a row, as in Google Docs and Word).
    if (!ctrl && !alt && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)) {
        QTextCursor cur = textCursor();
        if (QTextTable* table = cur.currentTable()) {
            const QTextTableCell cell = table->cellAt(cur);
            if (cell.isValid()) {
                const bool back = shift || event->key() == Qt::Key_Backtab;
                int idx = cell.row() * table->columns() + cell.column() + (back ? -1 : 1);
                const int count = table->rows() * table->columns();
                if (idx >= count) {
                    table->appendRows(1);
                    idx = count;
                }
                if (idx >= 0) {
                    const QTextTableCell target = table->cellAt(idx / table->columns(), idx % table->columns());
                    QTextCursor tc = target.firstCursorPosition();
                    tc.setPosition(target.lastPosition(), QTextCursor::KeepAnchor);
                    setTextCursor(tc);
                }
                event->accept();
                return;
            }
        }
    }

    QTextEdit::keyPressEvent(event);
}

QMimeData* KatsujiEditorWidget::createMimeDataFromSelection() const {
    auto* mime = new QMimeData();
    const QTextCursor cur = textCursor();
    const QString html = selectionToSemanticHtml(cur);
    if (!html.isEmpty()) {
        mime->setHtml(html);
    }

    // Build clean plain text (checklist items exported as "- [ ] " / "- [x] ")
    const QTextDocument* doc = document();
    const int startPos = cur.selectionStart();
    const int endPos = cur.selectionEnd();
    QStringList lines;
    for (QTextBlock b = doc->findBlock(startPos); b.isValid() && b.position() <= endPos; b = b.next()) {
        const int s = qMax(0, startPos - b.position());
        const int e = qMin(b.text().size(), endPos - b.position());
        QString seg = b.text().mid(s, qMax(0, e - s));
        if (isChecklistBlock(b) && s == 0) {
            const QString indent(checklistDepth(b) * 2, QLatin1Char(' '));
            seg = indent + (isChecklistDone(b) ? QStringLiteral("- [x] ") : QStringLiteral("- [ ] ")) + seg;
        }
        lines.push_back(seg);
    }
    mime->setText(lines.join(QLatin1Char('\n')));
    return mime;
}

void KatsujiEditorWidget::insertFromMimeData(const QMimeData* source) {
    if (!source) return;
    if (source->hasHtml()) {
        insertNormalizedHtml(source->html());
        return;
    }
    if (source->hasText()) {
        const QString text = source->text();
        const QString mdHtml = plainTextChecklistToHtml(text);
        if (!mdHtml.isEmpty()) {
            insertNormalizedHtml(mdHtml);
            return;
        }
        QTextEdit::insertFromMimeData(source);
        return;
    }
    QTextEdit::insertFromMimeData(source);
}

void KatsujiEditorWidget::toggleList(bool ordered) {
    QTextCursor cur = textCursor();
    cur.beginEditBlock();
    const int first = document()->findBlock(cur.selectionStart()).blockNumber();
    // A selection ending at the start of the next block does not include that block.
    const int endPos = (cur.hasSelection() && document()->findBlock(cur.selectionEnd()).position() == cur.selectionEnd())
                           ? cur.selectionEnd() - 1 : cur.selectionEnd();
    const int last = document()->findBlock(endPos).blockNumber();
    const QTextListFormat::Style want = ordered ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc;

    bool allSame = true;
    for (int i = first; i <= last; ++i) {
        QTextList* l = document()->findBlockByNumber(i).textList();
        if (!l || l->format().style() != want) { allSame = false; break; }
    }
    for (int i = first; i <= last; ++i) {
        QTextBlock b = document()->findBlockByNumber(i);
        if (isChecklistBlock(b)) {
            QTextCursor bc(b);
            bc.setBlockFormat(clearChecklistBlockFormat(b.blockFormat())); applyChecklistDoneVisuals(bc, false, checklistTextColor_, checklistPageBg_);
        }
    }
    if (allSame) {
        for (int i = first; i <= last; ++i) {
            QTextBlock b = document()->findBlockByNumber(i);
            if (QTextList* l = b.textList()) l->remove(b);
            QTextBlockFormat bf = b.blockFormat();
            bf.setIndent(0);
            QTextCursor bc(b);
            bc.setBlockFormat(bf);
        }
    } else {
        QTextCursor lc(document()->findBlockByNumber(first));
        lc.setPosition(document()->findBlockByNumber(last).position() + document()->findBlockByNumber(last).length() - 1,
                       QTextCursor::KeepAnchor);
        QTextListFormat lf;
        lf.setStyle(want);
        lf.setIndent(1);
        lc.createList(lf);
    }
    cur.endEditBlock();
    viewport()->update();
}

} // namespace katsuji
