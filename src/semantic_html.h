#pragma once

#include <QColor>
#include <QString>
#include <QTextFormat>

class QTextCursor;
class QTextDocument;

namespace katsuji {

// Additional semantic block properties (beyond checklist.h's 101..105)
constexpr int PropBlockquote = QTextFormat::UserProperty + 106; // bool
constexpr int PropHr         = QTextFormat::UserProperty + 107; // bool
constexpr int PropCodeBlock  = QTextFormat::UserProperty + 108; // bool
constexpr int PropPageBreak  = QTextFormat::UserProperty + 109; // bool
inline constexpr int PropTableHeader = QTextFormat::UserProperty + 110;

// Options for semantic HTML loading.
struct SemanticHtmlLoadOptions {
    QColor textColor = QColor(QStringLiteral("#ecebf7"));
    QColor pageBg    = QColor(QStringLiteral("#121019"));
    QString defaultFontFamily;
    double defaultFontPt = 12.0;
};

// Loads HTML (canonical Shoin HTML, F.R.I.D.A.Y. nested checklist HTML, foreign
// Keep/Docs checklist HTML, or markdown checklist lines inside paragraphs) into
// doc, normalizing checklists into native Katsuji checklist blocks.
// Does NOT mark doc modified; clears undo stack cleanly.
void loadSemanticHtml(QTextDocument* doc,
                      const QString& html,
                      const SemanticHtmlLoadOptions& opts = SemanticHtmlLoadOptions{});

// Inserts normalized semantic HTML at cursor (for paste / execCommand("insertHTML")).
// If cursor is inside a checklist item and the pasted HTML is a single checklist,
// inserts items as sibling checklist items after the current item.
void insertSemanticHtml(QTextCursor& cursor,
                        const QString& html,
                        const SemanticHtmlLoadOptions& opts = SemanticHtmlLoadOptions{});

// Converts plain text containing markdown checklist lines ("- [ ] ...", "[x] ...")
// into canonical checklist HTML. Returns empty string if no checklist lines exist.
QString plainTextChecklistToHtml(const QString& plainText);

// Serializes doc into clean semantic HTML following Docs/CHECKLIST-FORMAT.md
// with no QTextDocument inline-style soup.
QString toSemanticHtml(const QTextDocument* doc);

// Serializes the current selection in cursor to clean semantic HTML (for copy).
QString selectionToSemanticHtml(const QTextCursor& cursor);

} // namespace katsuji
