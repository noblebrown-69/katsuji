#pragma once

#include "document_view.h"
#include "find_replace.h"
#include "font_picker.h"
#include "outline_panel.h"
#include "page_layout.h"
#include "style_manager.h"
#include "theme.h"

#include <QMainWindow>

class QComboBox;
class QDockWidget;
class QLabel;
class QTimer;

namespace katsuji {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString& portableDocsDir, QWidget* parent = nullptr);
    bool openFilePath(const QString& filePath);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildUi();
    void buildMenus();
    void buildToolbars();
    void applyTheme(ThemeId id);
    void updateWindowTitle();
    void updateStatusBar();
    void refreshOutline();
    void syncFormatControlsFromCursor();

    void actionNew();
    void actionOpen();
    bool actionSave();
    bool actionSaveAs();
    void actionExportPdf();
    void actionPageSetup();
    void actionInsertTable();
    void actionInsertImage();
    void actionInsertFootnote();
    bool maybeSave();

    QString portableDocsDir_;
    QString currentFilePath_;
    ThemeId currentTheme_ = ThemeId::KatsujiDark;

    StyleManager styleManager_;
    DocumentView* docView_ = nullptr;
    FontPicker* fontPicker_ = nullptr;
    QComboBox* styleCombo_ = nullptr;
    OutlinePanel* outlinePanel_ = nullptr;
    QDockWidget* outlineDock_ = nullptr;
    FindReplaceBar* findBar_ = nullptr;
    QTimer* outlineTimer_ = nullptr;

    QLabel* statsLabel_ = nullptr;
    QLabel* fontStatusLabel_ = nullptr;
    bool syncingUi_ = false;
};

} // namespace katsuji
