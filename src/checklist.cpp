#include "checklist.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextLayout>
#include <QVector>
#include <algorithm>
#include <cmath>

namespace katsuji {

bool isChecklistBlock(const QTextBlock& block) {
    if (!block.isValid()) return false;
    return block.blockFormat().property(PropChecklist).toBool();
}

bool isChecklistDone(const QTextBlock& block) {
    if (!isChecklistBlock(block)) return false;
    return block.blockFormat().property(PropChecked).toBool();
}

int checklistDepth(const QTextBlock& block) {
    if (!isChecklistBlock(block)) return 0;
    return qMax(0, block.blockFormat().property(PropChecklistDepth).toInt());
}

QString checklistLedgerId(const QTextBlock& block) {
    if (!isChecklistBlock(block)) return QString();
    return block.blockFormat().property(PropLedgerId).toString();
}

QString checklistLedgerKind(const QTextBlock& block) {
    if (!isChecklistBlock(block)) return QString();
    return block.blockFormat().property(PropLedgerKind).toString();
}

QTextBlockFormat makeChecklistBlockFormat(const QTextBlockFormat& base,
                                          bool done,
                                          int depth,
                                          const QString& ledgerId,
                                          const QString& ledgerKind) {
    QTextBlockFormat bf = base;
    const int d = qMax(0, depth);
    bf.setHeadingLevel(0);
    bf.setProperty(PropChecklist, true);
    bf.setProperty(PropChecked, done);
    bf.setProperty(PropChecklistDepth, d);
    if (!ledgerId.isEmpty()) bf.setProperty(PropLedgerId, ledgerId);
    else bf.clearProperty(PropLedgerId);
    if (!ledgerKind.isEmpty()) bf.setProperty(PropLedgerKind, ledgerKind);
    else bf.clearProperty(PropLedgerKind);
    bf.setLeftMargin(kChecklistBaseMarginPx + d * kChecklistIndentStepPx);
    bf.setTextIndent(0.0);
    bf.setTopMargin(2.0);
    bf.setBottomMargin(3.0);
    return bf;
}

QTextBlockFormat clearChecklistBlockFormat(const QTextBlockFormat& base) {
    QTextBlockFormat bf = base;
    bf.clearProperty(PropChecklist);
    bf.clearProperty(PropChecked);
    bf.clearProperty(PropChecklistDepth);
    bf.clearProperty(PropLedgerId);
    bf.clearProperty(PropLedgerKind);
    bf.setLeftMargin(0.0);
    bf.setTextIndent(0.0);
    return bf;
}

QColor dimmedChecklistColor(const QColor& textColor, const QColor& pageBg) {
    // Blend 55% text + 45% page background so done items are readable on both light and dark themes.
    const double t = 0.52;
    return QColor(
        static_cast<int>(std::round(textColor.red() * t + pageBg.red() * (1.0 - t))),
        static_cast<int>(std::round(textColor.green() * t + pageBg.green() * (1.0 - t))),
        static_cast<int>(std::round(textColor.blue() * t + pageBg.blue() * (1.0 - t))));
}

void applyChecklistDoneVisuals(QTextCursor& blockCursor,
                               bool done,
                               const QColor& textColor,
                               const QColor& pageBg) {
    QTextBlock b = blockCursor.block();
    if (!b.isValid()) return;

    QTextCharFormat cf;
    cf.setFontStrikeOut(done);
    if (done) {
        cf.setForeground(dimmedChecklistColor(textColor, pageBg));
    } else {
        cf.clearForeground();
    }

    QTextCursor sel(b);
    sel.movePosition(QTextCursor::StartOfBlock);
    sel.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    if (sel.hasSelection()) {
        sel.mergeCharFormat(cf);
    }
    QTextCharFormat bcf = b.charFormat();
    bcf.setFontStrikeOut(done);
    if (done) {
        bcf.setForeground(dimmedChecklistColor(textColor, pageBg));
    } else {
        bcf.clearForeground();
    }
    QTextCursor bc(b);
    bc.setBlockCharFormat(bcf);
}

QRectF checkboxRectForBlock(const QTextBlock& block,
                            const QAbstractTextDocumentLayout* layout,
                            const QPointF& contentOffset) {
    if (!isChecklistBlock(block) || !layout) return QRectF();
    const QRectF br = layout->blockBoundingRect(block).translated(contentOffset);
    if (!br.isValid()) return QRectF();

    double lineH = br.height();
    if (QTextLayout* tl = block.layout(); tl && tl->lineCount() > 0) {
        lineH = tl->lineAt(0).height();
    }
    const double boxSize = kChecklistBoxSizePx;
    // Left edge of the block's text is at br.left(); place checkbox to its left.
    const double x = br.left() - kChecklistBoxGapPx - boxSize;
    const double y = br.top() + qMax(1.0, (lineH - boxSize) * 0.5);
    return QRectF(x, y, boxSize, boxSize);
}

void paintChecklistBoxes(QPainter& painter,
                         const QTextDocument* doc,
                         const QRect& clipRect,
                         const QPointF& contentOffset,
                         const QColor& textColor,
                         const QColor& accentColor,
                         const QColor& pageBg) {
    if (!doc) return;
    const QAbstractTextDocumentLayout* layout = doc->documentLayout();
    if (!layout) return;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (!b.isVisible() || !isChecklistBlock(b)) continue;
        const QRectF br = layout->blockBoundingRect(b).translated(contentOffset);
        if (br.bottom() < clipRect.top() - 20) continue;
        if (br.top() > clipRect.bottom() + 20) break;

        const QRectF box = checkboxRectForBlock(b, layout, contentOffset);
        if (!box.isValid()) continue;

        const bool done = isChecklistDone(b);
        const double radius = 2.5;

        if (done) {
            QColor fill = accentColor.isValid() ? accentColor : textColor;
            painter.setPen(QPen(fill, 1.4));
            painter.setBrush(fill);
            painter.drawRoundedRect(box, radius, radius);

            // Crisp checkmark inside the filled box
            QColor checkColor = (fill.lightness() > 135) ? QColor(QStringLiteral("#121019"))
                                                         : QColor(QStringLiteral("#ffffff"));
            QPen checkPen(checkColor, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            painter.setPen(checkPen);
            painter.setBrush(Qt::NoBrush);
            QPainterPath path;
            path.moveTo(box.left() + box.width() * 0.22, box.top() + box.height() * 0.54);
            path.lineTo(box.left() + box.width() * 0.43, box.top() + box.height() * 0.74);
            path.lineTo(box.left() + box.width() * 0.80, box.top() + box.height() * 0.28);
            painter.drawPath(path);
        } else {
            QColor border = textColor;
            border.setAlpha(195);
            painter.setPen(QPen(border, 1.5));
            QColor fill = pageBg;
            painter.setBrush(fill);
            painter.drawRoundedRect(box, radius, radius);
        }
    }

    painter.restore();
}

namespace {

struct CapturedRun {
    QString text;
    QTextCharFormat fmt;
};

struct CapturedBlock {
    QTextBlockFormat bf;
    QTextCharFormat bcf;
    QVector<CapturedRun> runs;
    bool done = false;
    int depth = 0;
};

CapturedBlock captureBlock(const QTextBlock& b) {
    CapturedBlock cb;
    cb.bf = b.blockFormat();
    cb.bcf = b.charFormat();
    cb.done = isChecklistDone(b);
    cb.depth = checklistDepth(b);
    for (auto it = b.begin(); !it.atEnd(); ++it) {
        const QTextFragment frag = it.fragment();
        if (!frag.isValid()) continue;
        cb.runs.push_back({frag.text(), frag.charFormat()});
    }
    return cb;
}

} // namespace

bool moveCheckedItemsToBottom(QTextDocument* doc,
                              const QColor& /*textColor*/,
                              const QColor& /*pageBg*/) {
    if (!doc) return false;

    // Identify contiguous checklist runs (each run is a sequence of checklist blocks).
    struct RunSpan {
        int startBlock = -1;
        int endBlock = -1; // inclusive
    };
    QVector<RunSpan> spans;
    int idx = 0;
    int runStart = -1;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next(), ++idx) {
        if (isChecklistBlock(b)) {
            if (runStart < 0) runStart = idx;
        } else {
            if (runStart >= 0) {
                spans.push_back({runStart, idx - 1});
                runStart = -1;
            }
        }
    }
    if (runStart >= 0) {
        spans.push_back({runStart, idx - 1});
    }

    bool anyChanged = false;
    QTextCursor c(doc);
    c.beginEditBlock();

    for (const RunSpan& span : spans) {
        if (span.endBlock <= span.startBlock) continue;

        QVector<CapturedBlock> blocks;
        for (int i = span.startBlock; i <= span.endBlock; ++i) {
            blocks.push_back(captureBlock(doc->findBlockByNumber(i)));
        }

        // Group each top-level (minimum-depth) item with its immediately following nested children.
        int minDepth = blocks[0].depth;
        for (const auto& cb : blocks) minDepth = qMin(minDepth, cb.depth);

        struct Group {
            bool done = false;
            QVector<CapturedBlock> items;
        };
        QVector<Group> groups;
        for (const auto& cb : blocks) {
            if (groups.isEmpty() || cb.depth <= minDepth) {
                Group g;
                g.done = cb.done;
                g.items.push_back(cb);
                groups.push_back(std::move(g));
            } else {
                groups.back().items.push_back(cb);
            }
        }

        QVector<CapturedBlock> reordered;
        reordered.reserve(blocks.size());
        for (const auto& g : groups) {
            if (!g.done) {
                for (const auto& cb : g.items) reordered.push_back(cb);
            }
        }
        for (const auto& g : groups) {
            if (g.done) {
                for (const auto& cb : g.items) reordered.push_back(cb);
            }
        }

        bool same = true;
        for (int i = 0; i < blocks.size(); ++i) {
            if (blocks[i].done != reordered[i].done || blocks[i].depth != reordered[i].depth ||
                blocks[i].runs.size() != reordered[i].runs.size()) {
                same = false;
                break;
            }
            for (int r = 0; r < blocks[i].runs.size(); ++r) {
                if (blocks[i].runs[r].text != reordered[i].runs[r].text) {
                    same = false;
                    break;
                }
            }
            if (!same) break;
        }
        if (same) continue;

        anyChanged = true;
        const QTextBlock firstB = doc->findBlockByNumber(span.startBlock);
        const QTextBlock lastB = doc->findBlockByNumber(span.endBlock);
        c.setPosition(firstB.position());
        c.setPosition(lastB.position() + lastB.length() - 1, QTextCursor::KeepAnchor);
        c.removeSelectedText();

        for (int i = 0; i < reordered.size(); ++i) {
            if (i > 0) c.insertBlock();
            c.setBlockFormat(reordered[i].bf);
            c.setBlockCharFormat(reordered[i].bcf);
            for (const auto& run : reordered[i].runs) {
                c.insertText(run.text, run.fmt);
            }
        }
    }

    c.endEditBlock();
    return anyChanged;
}

int syncChecklistLedgerId(QTextDocument* doc,
                          int sourceBlockNumber,
                          const QString& ledgerId,
                          bool checked,
                          const QColor& textColor,
                          const QColor& pageBg) {
    if (!doc || ledgerId.isEmpty()) return 0;
    int updated = 0;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (b.blockNumber() == sourceBlockNumber) continue;
        if (!isChecklistBlock(b)) continue;
        if (checklistLedgerId(b) != ledgerId) continue;
        if (isChecklistDone(b) == checked) continue;

        QTextCursor bc(b);
        QTextBlockFormat bf = b.blockFormat();
        bf.setProperty(PropChecked, checked);
        bc.setBlockFormat(bf);
        applyChecklistDoneVisuals(bc, checked, textColor, pageBg);
        ++updated;
    }
    return updated;
}

} // namespace katsuji
