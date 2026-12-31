#include "main_window.h"
#include "doc_io.h"
#include "table_ops.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QKeySequence>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>
#include <QTextBlock>
#include <QTime>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

namespace katsuji {

MainWindow::MainWindow(const QString& portableDocsDir, QWidget* parent)
    : QMainWindow(parent), portableDocsDir_(portableDocsDir) {
    resize(1240, 860);
    setWindowIcon(qApp->windowIcon());

    const QString userDict = QDir(portableDocsDir_).filePath(QStringLiteral(".katsuji-dict.txt"));
    spellChecker_.initialize(userDict);
    autosaveManager_ = new AutosaveManager(portableDocsDir_, this);
    connect(autosaveManager_, &AutosaveManager::saveRequested, this, &MainWindow::performAutosave);

    buildUi();
    buildMenus();
    buildToolbars();
    applyTheme(ThemeId::KatsujiDark);
    syncFormatControlsFromCursor();
    updateWindowTitle();
    updateStatusBar();

    QTimer::singleShot(0, this, &MainWindow::checkCrashRecovery);
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* vbox = new QVBoxLayout(central);
    vbox->setContentsMargins(0, 0, 0, 0);
    vbox->setSpacing(0);

    docView_ = new DocumentView(central);
    vbox->addWidget(docView_, 1);

    findBar_ = new FindReplaceBar(docView_->editor(), central);
    findBar_->hide();
    vbox->addWidget(findBar_);

    setCentralWidget(central);

    outlinePanel_ = new OutlinePanel(this);
    outlineDock_ = new QDockWidget(QStringLiteral("Outline"), this);
    outlineDock_->setWidget(outlinePanel_);
    outlineDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    outlineDock_->setMinimumWidth(210);
    addDockWidget(Qt::LeftDockWidgetArea, outlineDock_);

    QSettings settings(QStringLiteral("noblebrown-69"), QStringLiteral("Katsuji"));
    docView_->editor()->setSpellChecker(&spellChecker_, &styleManager_);
    docView_->editor()->setSpellcheckEnabled(settings.value(QStringLiteral("view/spellcheck"), true).toBool());
    docView_->setRulerVisible(settings.value(QStringLiteral("view/ruler"), true).toBool());

    statsLabel_ = new QLabel(this);
    autosaveLabel_ = new QLabel(this);
    fontStatusLabel_ = new QLabel(this);
    statusBar()->addWidget(statsLabel_, 1);
    statusBar()->addPermanentWidget(autosaveLabel_);
    statusBar()->addPermanentWidget(fontStatusLabel_);

    outlineTimer_ = new QTimer(this);
    outlineTimer_->setSingleShot(true);
    outlineTimer_->setInterval(250);
    connect(outlineTimer_, &QTimer::timeout, this, &MainWindow::refreshOutline);

    connect(docView_->editor(), &QTextEdit::textChanged, this, [this]() {
        outlineTimer_->start();
        updateStatusBar();
        if (autosaveManager_ && docView_->editor()->document()->isModified()) {
            autosaveManager_->notifyDocumentModified();
        }
    });
    connect(docView_->editor(), &QTextEdit::cursorPositionChanged,
            this, &MainWindow::syncFormatControlsFromCursor);
    connect(docView_->editor()->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { updateWindowTitle(); });

    connect(outlinePanel_, &OutlinePanel::headingActivated, this, [this](int blockNum) {
        QTextBlock b = docView_->editor()->document()->findBlockByNumber(blockNum);
        if (b.isValid()) {
            QTextCursor c(b);
            docView_->editor()->setTextCursor(c);
            docView_->editor()->ensureCursorVisible();
            docView_->editor()->setFocus();
        }
    });
    connect(outlinePanel_, &OutlinePanel::insertTocRequested, this, [this]() {
        QTextCursor c = docView_->editor()->textCursor();
        styleManager_.insertTableOfContents(c, docView_->editor()->document());
        refreshOutline();
    });

    resetEmptyDocumentStyle();
}

void MainWindow::buildMenus() {
    auto* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    fileMenu->addAction(QStringLiteral("&New"), QKeySequence::New, this, &MainWindow::actionNew);
    fileMenu->addAction(QStringLiteral("&Open..."), QKeySequence::Open, this, &MainWindow::actionOpen);
    fileMenu->addAction(QStringLiteral("&Save"), QKeySequence::Save, this, &MainWindow::actionSave);
    fileMenu->addAction(QStringLiteral("Save &As..."), QKeySequence::SaveAs, this, &MainWindow::actionSaveAs);
    fileMenu->addSeparator();
    fileMenu->addAction(QStringLiteral("Export &PDF..."), QKeySequence(QStringLiteral("Ctrl+Shift+P")),
                        this, &MainWindow::actionExportPdf);
    fileMenu->addAction(QStringLiteral("Page Se&tup..."), this, &MainWindow::actionPageSetup);
    auto* autosaveAct = fileMenu->addAction(QStringLiteral("&Autosave"));
    autosaveAct->setCheckable(true);
    autosaveAct->setChecked(autosaveManager_->isEnabled());
    connect(autosaveAct, &QAction::toggled, this, [this](bool on) {
        autosaveManager_->setEnabled(on);
    });
    fileMenu->addSeparator();
    fileMenu->addAction(QStringLiteral("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    auto* editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
    editMenu->addAction(QStringLiteral("&Undo"), QKeySequence::Undo, docView_->editor(), &QTextEdit::undo);
    editMenu->addAction(QStringLiteral("&Redo"), QKeySequence::Redo, docView_->editor(), &QTextEdit::redo);
    editMenu->addSeparator();
    editMenu->addAction(QStringLiteral("Cu&t"), QKeySequence::Cut, docView_->editor(), &QTextEdit::cut);
    editMenu->addAction(QStringLiteral("&Copy"), QKeySequence::Copy, docView_->editor(), &QTextEdit::copy);
    editMenu->addAction(QStringLiteral("&Paste"), QKeySequence::Paste, docView_->editor(), &QTextEdit::paste);
    editMenu->addSeparator();
    editMenu->addAction(QStringLiteral("&Find && Replace..."), QKeySequence::Find, this, [this]() {
        findBar_->focusFind(docView_->editor()->textCursor().selectedText());
    });

    auto* insertMenu = menuBar()->addMenu(QStringLiteral("&Insert"));
    insertMenu->addAction(QStringLiteral("&Checklist"), QKeySequence(QStringLiteral("Ctrl+Shift+C")),
                          this, [this]() { docView_->editor()->toggleChecklist(); });
    auto* moveCheckedAct = insertMenu->addAction(QStringLiteral("Move Checked Items to &Bottom"));
    moveCheckedAct->setCheckable(true);
    moveCheckedAct->setChecked(false);
    connect(moveCheckedAct, &QAction::toggled, this, [this](bool on) {
        docView_->editor()->setMoveCheckedToBottom(on);
    });
    insertMenu->addSeparator();
    insertMenu->addAction(QStringLiteral("&Page Break"), QKeySequence(QStringLiteral("Ctrl+Return")),
                          this, [this]() { docView_->editor()->insertPageBreak(); });
    insertMenu->addAction(QStringLiteral("&Footnote..."), this, &MainWindow::actionInsertFootnote);
    insertMenu->addAction(QStringLiteral("&Table..."), this, &MainWindow::actionInsertTable);
    insertMenu->addAction(QStringLiteral("&Image..."), this, &MainWindow::actionInsertImage);
    insertMenu->addAction(QStringLiteral("Table of &Contents"), this, [this]() {
        QTextCursor c = docView_->editor()->textCursor();
        styleManager_.insertTableOfContents(c, docView_->editor()->document());
        refreshOutline();
    });

    auto* tableMenu = menuBar()->addMenu(QStringLiteral("&Table"));
    tableMenu->addAction(QStringLiteral("Insert Table..."), this, &MainWindow::actionInsertTable);
    tableMenu->addSeparator();
    tableMenu->addAction(QStringLiteral("Add Row Below"), this, [this]() {
        QTextCursor c = docView_->editor()->textCursor();
        table_ops::addRowBelow(c);
    });
    tableMenu->addAction(QStringLiteral("Add Column Right"), this, [this]() {
        QTextCursor c = docView_->editor()->textCursor();
        table_ops::addColumnRight(c);
    });
    tableMenu->addAction(QStringLiteral("Delete Row"), this, [this]() {
        QTextCursor c = docView_->editor()->textCursor();
        table_ops::deleteCurrentRow(c);
    });
    tableMenu->addAction(QStringLiteral("Delete Column"), this, [this]() {
        QTextCursor c = docView_->editor()->textCursor();
        table_ops::deleteCurrentColumn(c);
    });
    tableMenu->addSeparator();
    tableMenu->addAction(QStringLiteral("Merge Selected Cells"), this, [this]() {
        QTextCursor c = docView_->editor()->textCursor();
        table_ops::mergeSelectedCells(c);
    });
    tableMenu->addAction(QStringLiteral("Cell Shading..."), this, [this]() {
        const QColor col = QColorDialog::getColor(QColor(QStringLiteral("#eee8dc")), this,
                                                  QStringLiteral("Cell Shading Color"));
        if (col.isValid()) {
            QTextCursor c = docView_->editor()->textCursor();
            table_ops::setCellShading(c, col);
        }
    });

    auto* viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    viewMenu->addAction(outlineDock_->toggleViewAction());
    auto* marginGuidesAct = viewMenu->addAction(QStringLiteral("Show &Margin Guides"));
    marginGuidesAct->setCheckable(true);
    marginGuidesAct->setChecked(true);
    connect(marginGuidesAct, &QAction::toggled, this, [this](bool on) {
        docView_->editor()->setShowMarginGuides(on);
    });
    auto* rulerAct = viewMenu->addAction(QStringLiteral("Show &Ruler"));
    rulerAct->setCheckable(true);
    rulerAct->setChecked(docView_->isRulerVisible());
    connect(rulerAct, &QAction::toggled, this, [this](bool on) {
        docView_->setRulerVisible(on);
        QSettings(QStringLiteral("noblebrown-69"), QStringLiteral("Katsuji"))
            .setValue(QStringLiteral("view/ruler"), on);
    });
    auto* spellAct = viewMenu->addAction(QStringLiteral("&Spellcheck"));
    spellAct->setCheckable(true);
    spellAct->setChecked(docView_->editor()->isSpellcheckEnabled());
    connect(spellAct, &QAction::toggled, this, [this](bool on) {
        docView_->editor()->setSpellcheckEnabled(on);
        QSettings(QStringLiteral("noblebrown-69"), QStringLiteral("Katsuji"))
            .setValue(QStringLiteral("view/spellcheck"), on);
    });
    viewMenu->addSeparator();
    auto* themeMenu = viewMenu->addMenu(QStringLiteral("&Theme"));
    auto* themeGroup = new QActionGroup(this);
    auto addTheme = [&](const QString& label, ThemeId id) {
        QAction* act = themeMenu->addAction(label);
        act->setCheckable(true);
        act->setChecked(id == currentTheme_);
        themeGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, id]() { applyTheme(id); });
    };
    addTheme(QStringLiteral("Katsuji Dark"), ThemeId::KatsujiDark);
    addTheme(QStringLiteral("Katsuji Light"), ThemeId::KatsujiLight);
    addTheme(QStringLiteral("Monastery Parchment"), ThemeId::MonasteryParchment);
}

void MainWindow::buildToolbars() {
    auto* tb = addToolBar(QStringLiteral("Typography & Format"));
    tb->setMovable(false);

    styleCombo_ = new QComboBox(tb);
    styleCombo_->setMinimumWidth(115);
    for (const NamedStyle& s : styleManager_.styles()) {
        styleCombo_->addItem(s.name, static_cast<int>(s.id));
    }
    tb->addWidget(styleCombo_);
    connect(styleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (syncingUi_ || idx < 0) return;
        const auto id = static_cast<StyleId>(styleCombo_->itemData(idx).toInt());
        QTextCursor c = docView_->editor()->textCursor();
        styleManager_.applyStyle(c, id);
        docView_->editor()->setTextCursor(c);
        docView_->editor()->setCurrentCharFormat(styleManager_.charFormatForStyle(id));
        refreshOutline();
        syncFormatControlsFromCursor();
    });

    tb->addSeparator();

    fontPicker_ = new FontPicker(tb);
    tb->addWidget(fontPicker_);
    connect(fontPicker_, &FontPicker::typographyChanged, this, [this](const TypographySettings& t) {
        if (syncingUi_) return;
        docView_->editor()->applyTypography(t);
        updateStatusBar();
    });

    tb->addSeparator();
    tb->setIconSize(QSize(20, 20));

    boldAct_ = tb->addAction(QStringLiteral("Bold"));
    boldAct_->setCheckable(true);
    boldAct_->setShortcut(QKeySequence::Bold);
    boldAct_->setToolTip(QStringLiteral("Bold (Ctrl+B)"));
    connect(boldAct_, &QAction::triggered, this, [this](bool checked) {
        QTextCharFormat fmt;
        fmt.setFontWeight(checked ? QFont::Bold : QFont::Normal);
        docView_->editor()->mergeCurrentCharFormat(fmt);
        docView_->editor()->setFocus();
    });

    italicAct_ = tb->addAction(QStringLiteral("Italic"));
    italicAct_->setCheckable(true);
    italicAct_->setShortcut(QKeySequence::Italic);
    italicAct_->setToolTip(QStringLiteral("Italic (Ctrl+I)"));
    connect(italicAct_, &QAction::triggered, this, [this](bool checked) {
        QTextCharFormat fmt;
        fmt.setFontItalic(checked);
        docView_->editor()->mergeCurrentCharFormat(fmt);
        docView_->editor()->setFocus();
    });

    underlineAct_ = tb->addAction(QStringLiteral("Underline"));
    underlineAct_->setCheckable(true);
    underlineAct_->setShortcut(QKeySequence::Underline);
    underlineAct_->setToolTip(QStringLiteral("Underline (Ctrl+U)"));
    connect(underlineAct_, &QAction::triggered, this, [this](bool checked) {
        QTextCharFormat fmt;
        fmt.setFontUnderline(checked);
        docView_->editor()->mergeCurrentCharFormat(fmt);
        docView_->editor()->setFocus();
    });

    tb->addSeparator();
    auto* alignGroup = new QActionGroup(this);
    alignGroup->setExclusive(true);

    alignLeftAct_ = tb->addAction(QStringLiteral("Align Left"));
    alignLeftAct_->setCheckable(true);
    alignLeftAct_->setChecked(true);
    alignLeftAct_->setToolTip(QStringLiteral("Align Left"));
    alignGroup->addAction(alignLeftAct_);
    connect(alignLeftAct_, &QAction::triggered, this, [this]() {
        docView_->editor()->setAlignment(Qt::AlignLeft);
        docView_->editor()->setFocus();
    });

    alignCenterAct_ = tb->addAction(QStringLiteral("Align Center"));
    alignCenterAct_->setCheckable(true);
    alignCenterAct_->setToolTip(QStringLiteral("Align Center"));
    alignGroup->addAction(alignCenterAct_);
    connect(alignCenterAct_, &QAction::triggered, this, [this]() {
        docView_->editor()->setAlignment(Qt::AlignHCenter);
        docView_->editor()->setFocus();
    });

    alignRightAct_ = tb->addAction(QStringLiteral("Align Right"));
    alignRightAct_->setCheckable(true);
    alignRightAct_->setToolTip(QStringLiteral("Align Right"));
    alignGroup->addAction(alignRightAct_);
    connect(alignRightAct_, &QAction::triggered, this, [this]() {
        docView_->editor()->setAlignment(Qt::AlignRight);
        docView_->editor()->setFocus();
    });

    alignJustifyAct_ = tb->addAction(QStringLiteral("Justify"));
    alignJustifyAct_->setCheckable(true);
    alignJustifyAct_->setToolTip(QStringLiteral("Justify"));
    alignGroup->addAction(alignJustifyAct_);
    connect(alignJustifyAct_, &QAction::triggered, this, [this]() {
        docView_->editor()->setAlignment(Qt::AlignJustify);
        docView_->editor()->setFocus();
    });
    tb->addSeparator();
    auto* checklistAct = tb->addAction(QStringLiteral("☑"));
    checklistAct->setToolTip(QStringLiteral("Toggle Checklist (Ctrl+Shift+C)"));
    connect(checklistAct, &QAction::triggered, this, [this]() {
        docView_->editor()->toggleChecklist();
        docView_->editor()->setFocus();
    });

    tb->addSeparator();
    auto* bulletAct = tb->addAction(QStringLiteral("•≡"));
    bulletAct->setToolTip(QStringLiteral("Bulleted List (Ctrl+Shift+8)"));
    connect(bulletAct, &QAction::triggered, this, [this]() {
        docView_->editor()->toggleList(false);
        docView_->editor()->setFocus();
    });
    auto* numberAct = tb->addAction(QStringLiteral("1.≡"));
    numberAct->setToolTip(QStringLiteral("Numbered List (Ctrl+Shift+7)"));
    connect(numberAct, &QAction::triggered, this, [this]() {
        docView_->editor()->toggleList(true);
        docView_->editor()->setFocus();
    });

    QMenu* formatMenu = menuBar()->addMenu(QStringLiteral("F&ormat"));
    QAction* bulletMenu = formatMenu->addAction(QStringLiteral("Bulleted List"));
    bulletMenu->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+8")));
    connect(bulletMenu, &QAction::triggered, bulletAct, &QAction::trigger);
    QAction* numberMenu = formatMenu->addAction(QStringLiteral("Numbered List"));
    numberMenu->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+7")));
    connect(numberMenu, &QAction::triggered, numberAct, &QAction::trigger);
    formatMenu->addSeparator();
    // Reuse Insert > Checklist's action: two actions with the same shortcut make it ambiguous.
    bool sharedChecklist = false;
    for (QAction* top : menuBar()->actions()) {
        if (!top->menu() || top->menu() == formatMenu) continue;
        for (QAction* a : top->menu()->actions()) {
            if (a->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+C"))) {
                formatMenu->addAction(a);
                sharedChecklist = true;
                break;
            }
        }
    }
    if (!sharedChecklist) {
        QAction* checkMenu = formatMenu->addAction(QStringLiteral("Checklist"));
        connect(checkMenu, &QAction::triggered, checklistAct, &QAction::trigger);
    }
}

void MainWindow::applyTheme(ThemeId id) {
    currentTheme_ = id;
    const ThemePalette p = themePalette(id);
    qApp->setStyleSheet(themeStyleSheet(p));
    docView_->applyTheme(p);
    updateToolbarIcons(p);
}

void MainWindow::updateToolbarIcons(const ThemePalette& p) {
    if (boldAct_) boldAct_->setIcon(makeToolbarIcon(ToolbarIconKind::Bold, p));
    if (italicAct_) italicAct_->setIcon(makeToolbarIcon(ToolbarIconKind::Italic, p));
    if (underlineAct_) underlineAct_->setIcon(makeToolbarIcon(ToolbarIconKind::Underline, p));
    if (alignLeftAct_) alignLeftAct_->setIcon(makeToolbarIcon(ToolbarIconKind::AlignLeft, p));
    if (alignCenterAct_) alignCenterAct_->setIcon(makeToolbarIcon(ToolbarIconKind::AlignCenter, p));
    if (alignRightAct_) alignRightAct_->setIcon(makeToolbarIcon(ToolbarIconKind::AlignRight, p));
    if (alignJustifyAct_) alignJustifyAct_->setIcon(makeToolbarIcon(ToolbarIconKind::AlignJustify, p));
}

void MainWindow::resetEmptyDocumentStyle() {
    PageTextEdit* ed = docView_->editor();
    const QFont bodyFont = styleManager_.bodyFont();
    ed->document()->setDefaultFont(bodyFont);
    ed->setFont(bodyFont);

    QTextCursor startCursor = ed->textCursor();
    styleManager_.applyStyle(startCursor, StyleId::Body);
    ed->setTextCursor(startCursor);
    ed->setCurrentCharFormat(styleManager_.charFormatForStyle(StyleId::Body));
    ed->document()->setModified(false);
}

void MainWindow::updateWindowTitle() {
    const QString name = currentFilePath_.isEmpty()
        ? QStringLiteral("Untitled")
        : QFileInfo(currentFilePath_).fileName();
    const QString mod = docView_->editor()->document()->isModified() ? QStringLiteral(" *") : QString();
    setWindowTitle(QStringLiteral("%1%2 — Katsuji").arg(name, mod));
}

void MainWindow::updateStatusBar() {
    const DocumentStats st = docView_->editor()->computeStats();
    statsLabel_->setText(QStringLiteral("Words: %1   |   Chars: %2   |   Pages: %3")
                             .arg(st.words)
                             .arg(st.characters)
                             .arg(st.pages));
    const QFont f = docView_->editor()->currentFont();
    fontStatusLabel_->setText(QStringLiteral("%1 · %2 pt")
                                  .arg(f.family())
                                  .arg(f.pointSizeF(), 0, 'f', 1));
}

void MainWindow::refreshOutline() {
    outlinePanel_->setOutline(styleManager_.extractOutline(docView_->editor()->document()));
}

void MainWindow::syncFormatControlsFromCursor() {
    if (!styleCombo_ || !fontPicker_) return;
    syncingUi_ = true;
    PageTextEdit* ed = docView_->editor();
    const QTextCursor c = ed->textCursor();
    const StyleId sid = styleManager_.styleFromBlock(c.block());
    const int sIdx = styleCombo_->findData(static_cast<int>(sid));
    if (sIdx >= 0) styleCombo_->setCurrentIndex(sIdx);

    QTextCharFormat cf = c.charFormat();
    const QTextCharFormat bcf = c.blockCharFormat();
    const QTextBlockFormat bf = c.blockFormat();

    QFont f = cf.font();
    const QFont fallback = !bcf.fontFamilies().isNull() ? bcf.font() : ed->document()->defaultFont();
    if (cf.fontFamilies().isNull() || f.family().isEmpty()) {
        f.setFamily(fallback.family());
    }
    if (cf.fontPointSize() <= 0.0) {
        f.setPointSizeF(fallback.pointSizeF() > 0.0 ? fallback.pointSizeF() : styleManager_.bodyFont().pointSizeF());
    }

    fontPicker_->syncFromFormat(
        f,
        bf.lineHeight() >= 100.0 ? bf.lineHeight() : 125.0,
        bf.topMargin(),
        bf.bottomMargin(),
        f.letterSpacing(),
        f.kerning(),
        (f.styleStrategy() & QFont::NoFontMerging) == 0);

    if (boldAct_) boldAct_->setChecked(f.bold() || cf.fontWeight() >= QFont::Bold);
    if (italicAct_) italicAct_->setChecked(f.italic() || cf.fontItalic());
    if (underlineAct_) underlineAct_->setChecked(f.underline() || cf.fontUnderline());

    const Qt::Alignment align = ed->alignment();
    if (align & Qt::AlignHCenter) {
        if (alignCenterAct_) alignCenterAct_->setChecked(true);
    } else if (align & Qt::AlignRight) {
        if (alignRightAct_) alignRightAct_->setChecked(true);
    } else if (align & Qt::AlignJustify) {
        if (alignJustifyAct_) alignJustifyAct_->setChecked(true);
    } else {
        if (alignLeftAct_) alignLeftAct_->setChecked(true);
    }

    if (docView_ && docView_->ruler()) {
        docView_->ruler()->setParagraphState(readParagraphRulerState(bf));
    }
    syncingUi_ = false;
    updateStatusBar();
}

bool MainWindow::openFilePath(const QString& filePath) {
    QString err;
    if (!loadDocument(filePath, docView_->editor()->document(), styleManager_, &err)) {
        docView_->editor()->restorePageGeometry();
        QMessageBox::warning(this, QStringLiteral("Open Failed"), err);
        return false;
    }
    docView_->editor()->restorePageGeometry();
    currentFilePath_ = filePath;
    docView_->editor()->document()->setModified(false);
    refreshOutline();
    updateWindowTitle();
    updateStatusBar();
    return true;
}

void MainWindow::actionNew() {
    if (!maybeSave()) return;
    docView_->editor()->clear();
    docView_->editor()->restorePageGeometry();
    currentFilePath_.clear();
    resetEmptyDocumentStyle();
    syncFormatControlsFromCursor();
    refreshOutline();
    updateWindowTitle();
    updateStatusBar();
}

void MainWindow::actionOpen() {
    if (!maybeSave()) return;
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Open Document"),
        portableDocsDir_,
        QStringLiteral("Documents (*.katsuji *.html *.md *.docx *.odt);;All Files (*)"));
    if (!path.isEmpty()) openFilePath(path);
}

bool MainWindow::actionSave() {
    if (currentFilePath_.isEmpty()) return actionSaveAs();
    QString err;
    if (!saveDocumentAtomic(currentFilePath_, docView_->editor()->document(),
                            docView_->pageLayoutConfig(), styleManager_, &err)) {
        QMessageBox::warning(this, QStringLiteral("Save Failed"), err);
        return false;
    }
    if (autosaveManager_) {
        autosaveManager_->clearRecoverySnapshot();
        autosaveManager_->stopTimers();
    }
    docView_->editor()->document()->setModified(false);
    if (autosaveLabel_) {
        autosaveLabel_->setText(QStringLiteral("Saved · %1   ")
                                    .arg(QTime::currentTime().toString(QStringLiteral("h:mm AP"))));
    }
    updateWindowTitle();
    return true;
}

bool MainWindow::actionSaveAs() {
    const QString path = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Save Document"),
        QDir(portableDocsDir_).filePath(QStringLiteral("Untitled.katsuji")),
        QStringLiteral("Katsuji HTML (*.katsuji *.html);;Word Document (*.docx);;OpenDocument (*.odt);;Markdown (*.md)"));
    if (path.isEmpty()) return false;
    currentFilePath_ = path;
    return actionSave();
}

void MainWindow::actionExportPdf() {
    const QString base = currentFilePath_.isEmpty()
        ? QStringLiteral("Untitled.pdf")
        : (QFileInfo(currentFilePath_).completeBaseName() + QStringLiteral(".pdf"));
    const QString path = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Export Print-Ready PDF"),
        QDir(portableDocsDir_).filePath(base),
        QStringLiteral("PDF Document (*.pdf)"));
    if (path.isEmpty()) return;

    QString err;
    if (!exportPdf(path, docView_->editor()->document(), docView_->pageLayoutConfig(), &err)) {
        QMessageBox::warning(this, QStringLiteral("PDF Export Failed"), err);
    } else {
        statusBar()->showMessage(QStringLiteral("Exported PDF: %1").arg(path), 4000);
    }
}

void MainWindow::actionPageSetup() {
    PageSetupDialog dlg(docView_->pageLayoutConfig(), this);
    if (dlg.exec() == QDialog::Accepted) {
        docView_->setPageLayoutConfig(dlg.resultConfig());
        updateStatusBar();
    }
}

void MainWindow::actionInsertTable() {
    InsertTableDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        QTextCursor c = docView_->editor()->textCursor();
        table_ops::insertTable(c, dlg.resultSpec());
        // insertTable leaves c in the first cell; sync it so typing and Tab act inside the table.
        docView_->editor()->setTextCursor(c);
        docView_->editor()->setFocus();
    }
}

void MainWindow::actionInsertImage() {
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Insert Inline Image"),
        portableDocsDir_,
        QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (!path.isEmpty()) {
        docView_->editor()->insertInlineImage(path);
    }
}

void MainWindow::actionInsertFootnote() {
    bool ok = false;
    const QString note = QInputDialog::getText(
        this, QStringLiteral("Insert Footnote"), QStringLiteral("Footnote text:"),
        QLineEdit::Normal, QString(), &ok);
    if (ok && !note.trimmed().isEmpty()) {
        docView_->editor()->insertFootnote(note);
    }
}

bool MainWindow::maybeSave() {
    if (!docView_->editor()->document()->isModified()) return true;
    const auto ret = QMessageBox::warning(
        this, QStringLiteral("Katsuji"),
        QStringLiteral("The document has unsaved changes. Save before continuing?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (ret == QMessageBox::Save) return actionSave();
    if (ret == QMessageBox::Cancel) return false;
    return true;
}

void MainWindow::performAutosave() {
    if (!autosaveManager_ || !autosaveManager_->isEnabled()) return;
    if (!docView_->editor()->document()->isModified()) return;

    QString status;
    QString err;
    if (autosaveManager_->performSave(currentFilePath_, docView_->editor()->document(),
                                      docView_->pageLayoutConfig(), styleManager_, &status, &err)) {
        if (!currentFilePath_.isEmpty()) {
            docView_->editor()->document()->setModified(false);
            updateWindowTitle();
        }
        if (autosaveLabel_) {
            autosaveLabel_->setText(status + QStringLiteral("   "));
        }
    }
}

void MainWindow::checkCrashRecovery() {
    if (!autosaveManager_ || !currentFilePath_.isEmpty() || !isVisible()) return;
    if (!autosaveManager_->hasRecoverySnapshot()) return;

    const auto reply = QMessageBox::question(
        this,
        QStringLiteral("Restore Unsaved Document — Katsuji"),
        QStringLiteral("Katsuji found an unsaved crash-recovery snapshot from an earlier session.\nWould you like to restore it?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::Yes);

    if (reply == QMessageBox::Yes) {
        QString err;
        if (loadDocument(autosaveManager_->recoveryFilePath(),
                         docView_->editor()->document(), styleManager_, &err)) {
            docView_->editor()->restorePageGeometry();
            docView_->editor()->document()->setModified(true);
            refreshOutline();
            syncFormatControlsFromCursor();
            updateWindowTitle();
            if (autosaveLabel_) autosaveLabel_->setText(QStringLiteral("Recovered unsaved draft   "));
        }
    } else {
        autosaveManager_->clearRecoverySnapshot();
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (maybeSave()) {
        if (autosaveManager_) {
            autosaveManager_->stopTimers();
            autosaveManager_->clearRecoverySnapshot();
        }
        event->accept();
    } else {
        event->ignore();
    }
}

} // namespace katsuji
