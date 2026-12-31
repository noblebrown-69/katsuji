#pragma once

#include <QColor>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextFormat>

class QAbstractTextDocumentLayout;
class QPainter;
class QTextCursor;
class QTextDocument;

namespace katsuji {

// Custom QTextBlockFormat properties stored on checklist items.
// Storing them on QTextBlockFormat gives atomic Qt undo/redo for free.
constexpr int PropChecklist      = QTextFormat::UserProperty + 101; // bool
constexpr int PropChecked        = QTextFormat::UserProperty + 102; // bool
constexpr int PropChecklistDepth = QTextFormat::UserProperty + 103; // int (0 = top-level)
constexpr int PropLedgerId       = QTextFormat::UserProperty + 104; // QString
constexpr int PropLedgerKind     = QTextFormat::UserProperty + 105; // QString

constexpr double kChecklistBaseMarginPx = 28.0;
constexpr double kChecklistIndentStepPx = 24.0;
constexpr double kChecklistBoxSizePx    = 14.0;
constexpr double kChecklistBoxGapPx     = 9.0;

bool isChecklistBlock(const QTextBlock& block);
bool isChecklistDone(const QTextBlock& block);
int checklistDepth(const QTextBlock& block);
QString checklistLedgerId(const QTextBlock& block);
QString checklistLedgerKind(const QTextBlock& block);

QTextBlockFormat makeChecklistBlockFormat(const QTextBlockFormat& base,
                                          bool done,
                                          int depth = 0,
                                          const QString& ledgerId = QString(),
                                          const QString& ledgerKind = QString());

QTextBlockFormat clearChecklistBlockFormat(const QTextBlockFormat& base);

// Computes the dimmed text color for checked items based on page text & background.
QColor dimmedChecklistColor(const QColor& textColor, const QColor& pageBg);

// Applies or removes strikethrough + dimmed foreground on all text in the block.
// Caller should wrap in beginEditBlock()/endEditBlock() for atomic undo.
void applyChecklistDoneVisuals(QTextCursor& blockCursor,
                               bool done,
                               const QColor& textColor,
                               const QColor& pageBg);

// Returns the checkbox rectangle in viewport coordinates for a checklist block.
QRectF checkboxRectForBlock(const QTextBlock& block,
                            const QAbstractTextDocumentLayout* layout,
                            const QPointF& contentOffset);

// Paints checkboxes for all visible checklist blocks in clipRect.
void paintChecklistBoxes(QPainter& painter,
                         const QTextDocument* doc,
                         const QRect& clipRect,
                         const QPointF& contentOffset,
                         const QColor& textColor,
                         const QColor& accentColor,
                         const QColor& pageBg);

// Moves checked top-level items (along with their nested sub-items) to the bottom
// of each contiguous checklist run in doc. Returns true if anything moved.
bool moveCheckedItemsToBottom(QTextDocument* doc,
                              const QColor& textColor,
                              const QColor& pageBg);

// Synchronizes all checklist items sharing the same non-empty data-ledger-id.
// Returns the number of sibling items updated.
int syncChecklistLedgerId(QTextDocument* doc,
                          int sourceBlockNumber,
                          const QString& ledgerId,
                          bool checked,
                          const QColor& textColor,
                          const QColor& pageBg);

} // namespace katsuji
