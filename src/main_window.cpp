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
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QTextBlock>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

namespace katsuji {

MainWindow::MainWindow(const QString& portableDocsDir, QWidget* parent)
    : QMainWindow(parent), portableDocsDir_(portableDocsDir) {
    resize(1240, 860);
    setWindowIcon(qApp->windowIcon());
    buildUi();
    buildMenus();
    buildToolbars();
    applyTheme(ThemeId::KatsujiDark);
    updateWindowTitle();
    updateStatusBar();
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

    statsLabel_ = new QLabel(this);
    fontStatusLabel_ = new QLabel(this);
    statusBar()->addWidget(statsLabel_, 1);
    statusBar()->addPermanentWidget(fontStatusLabel_);

    outlineTimer_ = new QTimer(this);
    outlineTimer_->setSingleShot(true);
    outlineTimer_->setInterval(250);
    connect(outlineTimer_, &QTimer::timeout, this, &MainWindow::refreshOutline);

    connect(docView_->editor(), &QTextEdit::textChanged, this, [this]() {
        outlineTimer_->start();
        updateStatusBar();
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

    // Apply default Body style on startup
    QTextCursor startCursor = docView_->editor()->textCursor();
    styleManager_.applyStyle(startCursor, StyleId::Body);
    docView_->editor()->document()->setModified(false);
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

    auto* boldAct = tb->addAction(QStringLiteral("B"));
    boldAct->setShortcut(QKeySequence::Bold);
    connect(boldAct, &QAction::triggered, this, [this]() {
        QTextCharFormat fmt;
        const bool isBold = docView_->editor()->fontWeight() >= QFont::Bold;
        fmt.setFontWeight(isBold ? QFont::Normal : QFont::Bold);
        docView_->editor()->mergeCurrentCharFormat(fmt);
    });

    auto* italicAct = tb->addAction(QStringLiteral("I"));
    italicAct->setShortcut(QKeySequence::Italic);
    connect(italicAct, &QAction::triggered, this, [this]() {
        QTextCharFormat fmt;
        fmt.setFontItalic(!docView_->editor()->fontItalic());
        docView_->editor()->mergeCurrentCharFormat(fmt);
    });

    auto* underlineAct = tb->addAction(QStringLiteral("U"));
    underlineAct->setShortcut(QKeySequence::Underline);
    connect(underlineAct, &QAction::triggered, this, [this]() {
        QTextCharFormat fmt;
        fmt.setFontUnderline(!docView_->editor()->fontUnderline());
        docView_->editor()->mergeCurrentCharFormat(fmt);
    });

    tb->addSeparator();
    tb->addAction(QStringLiteral("L"), this, [this]() { docView_->editor()->setAlignment(Qt::AlignLeft); });
    tb->addAction(QStringLiteral("C"), this, [this]() { docView_->editor()->setAlignment(Qt::AlignHCenter); });
    tb->addAction(QStringLiteral("R"), this, [this]() { docView_->editor()->setAlignment(Qt::AlignRight); });
    tb->addAction(QStringLiteral("J"), this, [this]() { docView_->editor()->setAlignment(Qt::AlignJustify); });
}

void MainWindow::applyTheme(ThemeId id) {
    currentTheme_ = id;
    const ThemePalette p = themePalette(id);
    qApp->setStyleSheet(themeStyleSheet(p));
    docView_->applyTheme(p);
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
    syncingUi_ = true;
    const QTextCursor c = docView_->editor()->textCursor();
    const StyleId sid = styleManager_.styleFromBlock(c.block());
    const int sIdx = styleCombo_->findData(static_cast<int>(sid));
    if (sIdx >= 0) styleCombo_->setCurrentIndex(sIdx);

    const QTextCharFormat cf = c.charFormat();
    const QTextBlockFormat bf = c.blockFormat();
    const QFont f = cf.font();
    fontPicker_->syncFromFormat(
        f,
        bf.lineHeight() >= 100.0 ? bf.lineHeight() : 125.0,
        bf.topMargin(),
        bf.bottomMargin(),
        f.letterSpacing(),
        f.kerning(),
        (f.styleStrategy() & QFont::NoFontMerging) == 0);
    syncingUi_ = false;
    updateStatusBar();
}

bool MainWindow::openFilePath(const QString& filePath) {
    QString err;
    if (!loadDocument(filePath, docView_->editor()->document(), styleManager_, &err)) {
        QMessageBox::warning(this, QStringLiteral("Open Failed"), err);
        return false;
    }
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
    currentFilePath_.clear();
    QTextCursor c = docView_->editor()->textCursor();
    styleManager_.applyStyle(c, StyleId::Body);
    docView_->editor()->document()->setModified(false);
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
    if (!saveDocument(currentFilePath_, docView_->editor()->document(),
                      docView_->pageLayoutConfig(), styleManager_, &err)) {
        QMessageBox::warning(this, QStringLiteral("Save Failed"), err);
        return false;
    }
    docView_->editor()->document()->setModified(false);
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

void MainWindow::closeEvent(QCloseEvent* event) {
    if (maybeSave()) event->accept();
    else event->ignore();
}

} // namespace katsuji
