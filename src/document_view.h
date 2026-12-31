#pragma once

#include "font_picker.h"
#include "katsuji_editor_widget.h"
#include "page_layout.h"
#include "ruler_widget.h"
#include "spell_checker.h"
#include "style_manager.h"
#include "theme.h"

#include <QTextEdit>
#include <QWidget>

class QScrollArea;
class QTimer;

namespace katsuji {

struct DocumentStats {
    int words = 0;
    int characters = 0;
    int pages = 1;
};

// Paginated ink-on-paper text editor sheet.
class PageTextEdit : public KatsujiEditorWidget {
    Q_OBJECT
public:
    explicit PageTextEdit(QWidget* parent = nullptr);

    void setPageLayoutConfig(const PageLayoutConfig& cfg);
    const PageLayoutConfig& pageLayoutConfig() const { return layout_; }
    // Re-stamps the page margins (root frame), document margin, and tab behaviour from
    // the current PageLayoutConfig. QTextDocument::clear()/setHtml()/setMarkdown() reset
    // the root frame format, so every document reset/load path must call this afterwards.
    void restorePageGeometry();
    void applyTheme(const ThemePalette& palette);
    void setShowMarginGuides(bool show);
    bool showMarginGuides() const { return showMarginGuides_; }

    void setSpellChecker(SpellChecker* checker, const StyleManager* styles);
    void setSpellcheckEnabled(bool enabled);
    bool isSpellcheckEnabled() const { return spellcheckEnabled_; }
    void refreshSpellcheck();

    void applyTypography(const TypographySettings& t);
    void insertPageBreak();
    void insertFootnote(const QString& footnoteText);
    bool insertInlineImage(const QString& imagePath, double maxWidthFraction = 0.85);
    DocumentStats computeStats() const;

signals:
    void layoutMetricsChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void syncDocumentPageGeometry();
    void scheduleSpellcheck();

    PageLayoutConfig layout_;
    ThemePalette palette_;
    int footnoteCounter_ = 0;
    bool showMarginGuides_ = true;

    SpellChecker* spellChecker_ = nullptr;
    const StyleManager* styleManager_ = nullptr;
    bool spellcheckEnabled_ = true;
    QTimer* spellTimer_ = nullptr;
};

// Studio desk scroll container with pinned 1:1 horizontal ruler above the centered page sheet.
class DocumentView : public QWidget {
    Q_OBJECT
public:
    explicit DocumentView(QWidget* parent = nullptr);

    PageTextEdit* editor() const { return editor_; }
    RulerWidget* ruler() const { return ruler_; }
    void setRulerVisible(bool visible);
    bool isRulerVisible() const;

    void setPageLayoutConfig(const PageLayoutConfig& cfg);
    const PageLayoutConfig& pageLayoutConfig() const { return editor_->pageLayoutConfig(); }
    void applyTheme(const ThemePalette& palette);

private:
    void updatePageSheetGeometry();

    QWidget* rulerStrip_ = nullptr;
    RulerWidget* ruler_ = nullptr;
    QScrollArea* scrollArea_ = nullptr;
    QWidget* deskWidget_ = nullptr;
    PageTextEdit* editor_ = nullptr;
    ThemePalette palette_;
};

} // namespace katsuji
