#pragma once

#include "font_picker.h"
#include "page_layout.h"
#include "theme.h"

#include <QTextEdit>
#include <QWidget>

class QScrollArea;

namespace katsuji {

struct DocumentStats {
    int words = 0;
    int characters = 0;
    int pages = 1;
};

// Paginated ink-on-paper text editor sheet.
class PageTextEdit : public QTextEdit {
    Q_OBJECT
public:
    explicit PageTextEdit(QWidget* parent = nullptr);

    void setPageLayoutConfig(const PageLayoutConfig& cfg);
    const PageLayoutConfig& pageLayoutConfig() const { return layout_; }
    void applyTheme(const ThemePalette& palette);
    void setShowMarginGuides(bool show);
    bool showMarginGuides() const { return showMarginGuides_; }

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

private:
    void syncDocumentPageGeometry();

    PageLayoutConfig layout_;
    ThemePalette palette_;
    int footnoteCounter_ = 0;
    bool showMarginGuides_ = true;
};

// Studio desk scroll container that centers the ink-on-paper page sheet.
class DocumentView : public QWidget {
    Q_OBJECT
public:
    explicit DocumentView(QWidget* parent = nullptr);

    PageTextEdit* editor() const { return editor_; }
    void setPageLayoutConfig(const PageLayoutConfig& cfg);
    const PageLayoutConfig& pageLayoutConfig() const { return editor_->pageLayoutConfig(); }
    void applyTheme(const ThemePalette& palette);

private:
    void updatePageSheetGeometry();

    QScrollArea* scrollArea_ = nullptr;
    QWidget* deskWidget_ = nullptr;
    PageTextEdit* editor_ = nullptr;
    ThemePalette palette_;
};

} // namespace katsuji
