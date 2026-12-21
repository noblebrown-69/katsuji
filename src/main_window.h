#pragma once

#include "autosave.h"
#include "document_view.h"
#include "spell_checker.h"
#include "find_replace.h"
#include "font_picker.h"
#include "outline_panel.h"
#include "page_layout.h"
#include "style_manager.h"
#include "theme.h"

#include <QMainWindow>

class QAction;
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
    DocumentView* documentView() const { return docView_; }
    FontPicker* fontPicker() const { return fontPicker_; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildUi();
    void buildMenus();
    void buildToolbars();
    void applyTheme(ThemeId id);
    void updateToolbarIcons(const ThemePalette& p);
    void resetEmptyDocumentStyle();
    void performAutosave();
    void checkCrashRecovery();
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
    SpellChecker spellChecker_;
    AutosaveManager* autosaveManager_ = nullptr;
    DocumentView* docView_ = nullptr;
    FontPicker* fontPicker_ = nullptr;
    QComboBox* styleCombo_ = nullptr;
    OutlinePanel* outlinePanel_ = nullptr;
    QDockWidget* outlineDock_ = nullptr;
    FindReplaceBar* findBar_ = nullptr;
    QTimer* outlineTimer_ = nullptr;

    QAction* boldAct_ = nullptr;
    QAction* italicAct_ = nullptr;
    QAction* underlineAct_ = nullptr;
    QAction* alignLeftAct_ = nullptr;
    QAction* alignCenterAct_ = nullptr;
    QAction* alignRightAct_ = nullptr;
    QAction* alignJustifyAct_ = nullptr;

    QLabel* statsLabel_ = nullptr;
    QLabel* autosaveLabel_ = nullptr;
    QLabel* fontStatusLabel_ = nullptr;
    bool syncingUi_ = false;
};

} // namespace katsuji
