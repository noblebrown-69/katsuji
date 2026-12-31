#pragma once

#include "checklist.h"
#include "semantic_html.h"

#include <QColor>
#include <QTextEdit>

namespace katsuji {

// Reusable native Qt6 rich-text editor with first-class Keep-style checklists,
// semantic HTML load/save/paste, and optional ledger-id synchronization.
// Used directly in continuous mode by Shoin, and subclassed by PageTextEdit for
// Katsuji's paginated ink-on-paper view.
class KatsujiEditorWidget : public QTextEdit {
    Q_OBJECT
public:
    explicit KatsujiEditorWidget(QWidget* parent = nullptr);

    // Semantic HTML I/O (canonical Docs/CHECKLIST-FORMAT.md)
    void setSemanticHtml(const QString& html);
    QString semanticHtml() const;
    void insertNormalizedHtml(const QString& html);

    // Checklist actions
    void toggleChecklist();
    void toggleList(bool ordered);
    void toggleCurrentChecklistItem();
    void toggleChecklistBlock(int blockNumber, bool emitLedgerSignal = true);

    void setMoveCheckedToBottom(bool enabled);
    bool moveCheckedToBottom() const { return moveCheckedToBottom_; }

    void setLedgerSyncEnabled(bool enabled) { ledgerSyncEnabled_ = enabled; }
    bool ledgerSyncEnabled() const { return ledgerSyncEnabled_; }

    // Theme colors used for painting checkboxes and dimming checked items
    void setChecklistColors(const QColor& textColor, const QColor& accentColor, const QColor& pageBg);
    QColor checklistTextColor() const { return checklistTextColor_; }
    QColor checklistAccentColor() const { return checklistAccentColor_; }
    QColor checklistPageBg() const { return checklistPageBg_; }

    // Heading / block style helper (level: 0 = paragraph, 1..3 = h1..h3)
    void applyHeadingLevel(int level);

    // Re-apply dimmed colors on all checked checklist items (e.g. after a theme change)
    void refreshChecklistVisuals();

signals:
    void checklistItemToggled(int blockNumber, bool checked, const QString& ledgerId);
    void ledgerCheckRequested(const QString& ledgerId);

protected:
    bool event(QEvent* e) override;
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    QMimeData* createMimeDataFromSelection() const override;
    void insertFromMimeData(const QMimeData* source) override;

    QPointF viewportContentOffset() const;
    int hitTestCheckboxBlock(const QPoint& viewportPos) const;

private:
    bool handleChecklistEnter(QTextCursor& cur);
    bool handleChecklistBackspace(QTextCursor& cur);
    bool handleChecklistTab(QTextCursor& cur, bool outdent);
    bool tryAutoformatChecklistOnSpace();

    QColor checklistTextColor_   = QColor(QStringLiteral("#ecebf7"));
    QColor checklistAccentColor_ = QColor(QStringLiteral("#00e5ff"));
    QColor checklistPageBg_      = QColor(QStringLiteral("#121019"));
    bool moveCheckedToBottom_ = false;
    bool ledgerSyncEnabled_   = false;
    bool syncingLedger_       = false;
};

} // namespace katsuji
