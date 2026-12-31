#include "self_test.h"
#include <QMimeData>
#include <memory>
#include <zlib.h>
#include "checklist.h"
#include "semantic_html.h"
#include "autosave.h"
#include "doc_io.h"
#include "ruler_widget.h"
#include "spell_checker.h"
#include "document_view.h"
#include "find_replace.h"
#include "font_picker.h"
#include "main_window.h"
#include "page_layout.h"
#include "style_manager.h"
#include "table_ops.h"
#include "zip_min.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QMenu>
#include <QMenuBar>
#include <QTemporaryDir>
#include <QWindow>
#include <QApplication>
#include <QImage>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextFrame>
#include <QTextFrameFormat>
#include <QTimer>
#include <QDialog>
#include <QTextFragment>
#include <QDir>
#include <QIcon>
#include <QKeyEvent>
#include <QPixmap>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>
#include <QPoint>
#include <QPointF>
#include <cstdio>
#include <cmath>

namespace katsuji {

namespace {

bool check(bool cond, const char* label, int& passed, int& failed) {
    if (cond) {
        ++passed;
        std::printf("  [PASS] %s\n", label);
        return true;
    } else {
        ++failed;
        std::printf("  [FAIL] %s\n", label);
        return false;
    }
}

QByteArray readFirstBytes(const QString& path, int n) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.read(n);
}

} // namespace

int runSelfTest() {
    std::printf("=== Katsuji v0.2.1 Self-Test Suite ===\n");
    int passed = 0;
    int failed = 0;

    QTemporaryDir tmpDir;
    if (!check(tmpDir.isValid(), "Create temporary test directory", passed, failed)) {
        return 1;
    }

    StyleManager styles;
    DocumentView view;
    PageTextEdit* editor = view.editor();

    PageLayoutConfig layout;
    layout.preset = PaperPreset::UsLetter;
    layout.documentTitle = QStringLiteral("Katsuji Press Proof");
    layout.headerTemplate = QStringLiteral("{title}");
    layout.footerTemplate = QStringLiteral("Page {page} of {pages}");
    view.setPageLayoutConfig(layout);

    // 1. Typography & FontPicker check
    FontPicker picker;
    TypographySettings typo = picker.currentTypography();
    typo.pointSize = 11.5;
    typo.lineHeightPercent = 135.0;
    typo.spaceAfterPt = 8.0;
    typo.kerning = true;
    typo.ligatures = true;
    check(!typo.family.isEmpty(), "FontPicker resolves installed system font family", passed, failed);
    check(!qApp->windowIcon().isNull() && !QPixmap(QStringLiteral(":/icons/katsuji.png")).isNull(),
          "Embedded multi-size QIcon and :/icons/katsuji.png resource are non-null", passed, failed);
    check(qFuzzyCompare(layout.marginTopIn, 0.5) && qFuzzyCompare(layout.marginBottomIn, 0.5) &&
              qFuzzyCompare(layout.marginLeftIn, 0.5) && qFuzzyCompare(layout.marginRightIn, 0.5),
          "Default PageLayoutConfig margins are 0.5 in on all four sides", passed, failed);

    // Tab-key regression check on a fresh MainWindow
    {
        MainWindow mw(tmpDir.path());
        PageTextEdit* mwEd = mw.documentView()->editor();
        const TypographySettings beforeTab = mw.fontPicker()->currentTypography();
        QKeyEvent tabPress(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier, QStringLiteral("\t"));
        QApplication::sendEvent(mwEd, &tabPress);
        const TypographySettings afterTab = mw.fontPicker()->currentTypography();
        check(mwEd->toPlainText() == QStringLiteral("\t") &&
                  afterTab.family == beforeTab.family &&
                  qFuzzyCompare(afterTab.pointSize, beforeTab.pointSize) &&
                  afterTab.pointSize >= 11.0,
              "Pressing Tab inserts \\t without changing font family or point size", passed, failed);
    }

    // 2. Build multi-page document with styles, headings, custom fonts, footnote, table
    QTextCursor c = editor->textCursor();
    styles.applyStyle(c, StyleId::Title);
    c.insertText(QStringLiteral("Katsuji Movable Type Specimen"));
    c.insertBlock();

    styles.applyStyle(c, StyleId::Heading1);
    c.insertText(QStringLiteral("Chapter 1: Lean Typography"));
    c.insertBlock();

    styles.applyStyle(c, StyleId::Body);
    editor->setTextCursor(c);
    editor->applyTypography(typo);
    c = editor->textCursor();
    c.insertText(QStringLiteral("Draft specimen alpha. This alpha paragraph verifies WYSIWYG font handling and alpha replacement."));
    editor->setTextCursor(c);
    editor->insertFootnote(QStringLiteral("Typeset in native Qt6 C++ with 1:1 PDF font embedding."));

    c = editor->textCursor();
    c.movePosition(QTextCursor::End);
    c.insertBlock();
    styles.applyStyle(c, StyleId::Heading2);
    c.insertText(QStringLiteral("1.1 Table & Layout Verification"));
    c.insertBlock();

    TableSpec spec;
    spec.rows = 2;
    spec.cols = 3;
    QTextTable* tbl = table_ops::insertTable(c, spec);
    check(tbl != nullptr && tbl->rows() == 2 && tbl->columns() == 3,
          "Insert 2x3 native table", passed, failed);
    if (tbl) {
        tbl->cellAt(0, 0).firstCursorPosition().insertText(QStringLiteral("Metric"));
        tbl->cellAt(0, 1).firstCursorPosition().insertText(QStringLiteral("Target"));
        tbl->cellAt(0, 2).firstCursorPosition().insertText(QStringLiteral("Status"));
        tbl->cellAt(1, 0).firstCursorPosition().insertText(QStringLiteral("Startup"));
        tbl->cellAt(1, 1).firstCursorPosition().insertText(QStringLiteral("< 100 ms"));
        tbl->cellAt(1, 2).firstCursorPosition().insertText(QStringLiteral("Pass"));

        QTextCursor rowCur = tbl->cellAt(1, 0).firstCursorPosition();
        const bool addedRow = table_ops::addRowBelow(rowCur);
        check(addedRow && tbl->rows() == 3, "Table addRowBelow increases row count to 3", passed, failed);
        if (tbl->rows() >= 3) {
            tbl->cellAt(2, 0).firstCursorPosition().insertText(QStringLiteral("PDF Export"));
            tbl->cellAt(2, 1).firstCursorPosition().insertText(QStringLiteral("1:1 Embedded"));
            tbl->cellAt(2, 2).firstCursorPosition().insertText(QStringLiteral("Pass"));
        }
    }

    // Explicit page break to verify multi-page layout
    c.movePosition(QTextCursor::End);
    editor->setTextCursor(c);
    editor->insertPageBreak();

    c = editor->textCursor();
    styles.applyStyle(c, StyleId::Heading1);
    c.insertText(QStringLiteral("Chapter 2: Second Page Proof"));
    c.insertBlock();
    styles.applyStyle(c, StyleId::Body);
    c.insertText(QStringLiteral("Second page body verifying running headers, footers, and page breaks."));

    // 3. Outline extraction & TOC
    const QVector<OutlineEntry> outline = styles.extractOutline(editor->document());
    check(outline.size() == 3 && outline[0].level == 1 && outline[1].level == 2 && outline[2].level == 1,
          "Outline extraction finds 3 headings (H1, H2, H1)", passed, failed);

    // 4. Single-pass Replace All + single-step Undo/Redo
    const QString beforeReplace = editor->toPlainText();
    const int replaced = replaceAllSinglePass(editor->document(),
                                              QStringLiteral("alpha"),
                                              QStringLiteral("omega"),
                                              false, false);
    check(replaced == 3 && editor->toPlainText().contains(QStringLiteral("omega")) &&
              !editor->toPlainText().contains(QStringLiteral("alpha")),
          "Single-pass Replace All replaces all 3 occurrences", passed, failed);

    editor->undo();
    check(editor->toPlainText() == beforeReplace,
          "Single Undo reverts entire Replace All atomically", passed, failed);
    editor->redo();
    check(!editor->toPlainText().contains(QStringLiteral("alpha")),
          "Single Redo reapplies entire Replace All atomically", passed, failed);

    const DocumentStats stats = editor->computeStats();
    check(stats.words >= 30 && stats.pages >= 2,
          "Document stats reports multi-page word count", passed, failed);

    // 5. Export .odt, .docx, .md, .pdf and verify structure & magic bytes
    const QString odtPath  = tmpDir.filePath(QStringLiteral("proof.odt"));
    const QString docxPath = tmpDir.filePath(QStringLiteral("proof.docx"));
    const QString mdPath   = tmpDir.filePath(QStringLiteral("proof.md"));
    const QString pdfPath  = tmpDir.filePath(QStringLiteral("proof.pdf"));

    QString err;
    check(saveDocument(odtPath, editor->document(), layout, styles, &err),
          "Export .odt succeeds", passed, failed);
    check(QFileInfo(odtPath).size() > 500 && readFirstBytes(odtPath, 2) == QByteArrayLiteral("PK"),
          "Verify .odt is non-empty valid ZIP container (PK magic)", passed, failed);

    err.clear();
    check(saveDocument(docxPath, editor->document(), layout, styles, &err),
          "Export .docx succeeds", passed, failed);
    check(QFileInfo(docxPath).size() > 500 && readFirstBytes(docxPath, 2) == QByteArrayLiteral("PK"),
          "Verify .docx is non-empty valid ZIP container (PK magic)", passed, failed);

    // Verify .docx OOXML entries + round-trip load
    ZipArchive docxZip;
    check(docxZip.readFromFile(docxPath, &err) &&
              docxZip.hasEntry(QStringLiteral("[Content_Types].xml")) &&
              docxZip.hasEntry(QStringLiteral("word/document.xml")),
          "Verify .docx ZIP contains [Content_Types].xml and word/document.xml", passed, failed);

    QTextDocument roundTripDoc;
    check(loadDocument(docxPath, &roundTripDoc, styles, &err) &&
              roundTripDoc.toPlainText().contains(QStringLiteral("Chapter 1: Lean Typography")) &&
              roundTripDoc.toPlainText().contains(QStringLiteral("omega")),
          "Round-trip load .docx preserves headings and body text", passed, failed);

    err.clear();
    check(saveDocument(mdPath, editor->document(), layout, styles, &err),
          "Export .md succeeds", passed, failed);
    check(QFileInfo(mdPath).size() > 100,
          "Verify .md is non-empty", passed, failed);

    err.clear();
    check(exportPdf(pdfPath, editor->document(), layout, &err),
          "Export .pdf succeeds", passed, failed);
    check(QFileInfo(pdfPath).size() > 1000 && readFirstBytes(pdfPath, 5) == QByteArrayLiteral("%PDF-"),
          "Verify .pdf is non-empty with valid %PDF- header", passed, failed);

    // 6. v0.2 Autosave atomic write & untitled crash recovery
    {
        AutosaveManager am(tmpDir.path());
        const QString namedPath = tmpDir.filePath(QStringLiteral("atomic-test.katsuji"));
        QString statusMsg;
        check(am.performSave(namedPath, editor->document(), layout, styles, &statusMsg, &err) &&
                  QFileInfo(namedPath).size() > 100 && statusMsg.startsWith(QStringLiteral("Autosaved")),
              "Autosave atomic write creates valid named document", passed, failed);

        check(am.performSave(QString(), editor->document(), layout, styles, &statusMsg, &err) &&
                  am.hasRecoverySnapshot(),
              "Untitled autosave creates crash-recovery snapshot", passed, failed);

        QTextDocument recoveredDoc;
        check(loadDocument(am.recoveryFilePath(), &recoveredDoc, styles, &err) &&
                  recoveredDoc.toPlainText().contains(QStringLiteral("Chapter 1: Lean Typography")),
              "Crash-recovery snapshot reloads cleanly", passed, failed);

        am.clearRecoverySnapshot();
        check(!am.hasRecoverySnapshot(),
              "Recovery snapshot is removed cleanly on clear", passed, failed);
    }

    // 7. v0.2 Live Hunspell spellcheck + suggestions + portable user dictionary
    {
        const QString dictPath = tmpDir.filePath(QStringLiteral(".katsuji-dict.txt"));
        SpellChecker sc;
        const bool ready = sc.initialize(dictPath);
        check(ready, "Hunspell SpellChecker initializes en_US dictionary", passed, failed);
        if (ready) {
            check(sc.checkWord(QStringLiteral("typography")) &&
                      !sc.checkWord(QStringLiteral("mispelled")) &&
                      !sc.checkWord(QStringLiteral("teh")),
                  "Spellcheck accepts valid words and flags misspellings", passed, failed);

            const QStringList sugs = sc.suggest(QStringLiteral("mispelled"), 6);
            check(!sugs.isEmpty() && sugs.contains(QStringLiteral("misspelled")),
                  "Spellcheck returns valid suggestions for misspelling", passed, failed);

            const QString customWord = QStringLiteral("Katsujipressword");
            check(!sc.checkWord(customWord) && sc.addWord(customWord) && sc.checkWord(customWord),
                  "Spellcheck addWord() accepts custom word immediately", passed, failed);

            SpellChecker scReload;
            check(scReload.initialize(dictPath) && scReload.checkWord(customWord),
                  "Custom dictionary persists across SpellChecker instances", passed, failed);
        }
    }

    // 8. v0.2 Interactive ruler indents & tab stops
    {
        QTextDocument rulerDoc;
        QTextCursor rc(&rulerDoc);
        rc.insertText(QStringLiteral("Indented paragraph with custom tab stops."));
        ParagraphRulerState st;
        st.firstLineIndentPx = 36.0;
        st.leftIndentPx = 24.0;
        st.rightIndentPx = 48.0;
        st.tabStopsPx = {96.0, 192.0, 288.0};
        applyParagraphRulerState(rc, st);

        const ParagraphRulerState readBack = readParagraphRulerState(rc.blockFormat());
        check(qFuzzyCompare(readBack.firstLineIndentPx, 36.0) &&
                  qFuzzyCompare(readBack.leftIndentPx, 24.0) &&
                  qFuzzyCompare(readBack.rightIndentPx, 48.0) &&
                  readBack.tabStopsPx.size() == 3 &&
                  qFuzzyCompare(readBack.tabStopsPx[0], 96.0) &&
                  qFuzzyCompare(readBack.tabStopsPx[2], 288.0),
              "Ruler indents and tab stops round-trip through QTextBlockFormat", passed, failed);
    }


    // 9. v0.2.1 Regression: File > New (and every other document reset/load path) keeps page margins
    {
        auto marginsOk = [](PageTextEdit* ed, double l, double r, double t, double b) {
            const QTextFrameFormat f = ed->document()->rootFrame()->frameFormat();
            return std::fabs(f.leftMargin() - l) < 0.01 && std::fabs(f.rightMargin() - r) < 0.01 &&
                   std::fabs(f.topMargin() - t) < 0.01 && std::fabs(f.bottomMargin() - b) < 0.01 &&
                   ed->document()->documentMargin() == 0.0;
        };
        auto caretOrigin = [](PageTextEdit* ed) {
            QTextCursor c(ed->document());
            c.movePosition(QTextCursor::Start);
            ed->setTextCursor(c);
            QApplication::processEvents();
            return ed->cursorRect().topLeft();
        };
        auto blockOrigin = [](PageTextEdit* ed) {
            return ed->document()->documentLayout()->blockBoundingRect(ed->document()->begin()).topLeft();
        };
        auto findAction = [](MainWindow& mw, const QString& name) -> QAction* {
            for (QAction* a : mw.findChildren<QAction*>()) {
                QString t = a->text();
                t.remove(QLatin1Char('&'));
                if (t == name) return a;
            }
            return nullptr;
        };

        const QString docsDir = tmpDir.filePath(QStringLiteral("newdoc-docs"));
        QDir().mkpath(docsDir);
        MainWindow mw(docsDir);
        mw.resize(1240, 860);
        mw.show();
        QApplication::processEvents();
        PageTextEdit* ed = mw.documentView()->editor();
        QAction* newAct = findAction(mw, QStringLiteral("New"));
        check(newAct != nullptr, "File > New action exists in the menu bar", passed, failed);

        check(marginsOk(ed, 48.0, 48.0, 48.0, 48.0) && caretOrigin(ed) == QPoint(48, 48),
              "Startup: empty document has 0.5 in root-frame margins and caret at (48, 48)", passed, failed);

        // Noble's workflow: make a document with non-default font, indents and tab stops, save it, File > New.
        ed->insertPlainText(QStringLiteral("Margins scuffed draft"));
        {
            QTextCursor c = ed->textCursor();
            QTextCharFormat cf;
            cf.setFontFamilies({QStringLiteral("Liberation Sans")});
            cf.setFontPointSize(16.0);
            c.select(QTextCursor::Document);
            c.mergeCharFormat(cf);
            ParagraphRulerState st;
            st.firstLineIndentPx = 36.0;
            st.leftIndentPx = 24.0;
            st.rightIndentPx = 48.0;
            st.tabStopsPx = {96.0, 192.0};
            applyParagraphRulerState(c, st);
        }
        const QString savedPath = QDir(docsDir).filePath(QStringLiteral("saved-draft.katsuji"));
        check(saveDocument(savedPath, ed->document(), mw.documentView()->pageLayoutConfig(), styles, &err) &&
                  QFileInfo(savedPath).size() > 10,
              "Workflow: edited document (custom font, indents, tab stops) saves to .katsuji", passed, failed);
        ed->document()->setModified(false);
        if (newAct) newAct->trigger();
        QApplication::processEvents();

        check(ed->toPlainText().isEmpty() && !ed->document()->isModified(),
              "File > New clears the editor into a fresh unmodified document", passed, failed);
        check(marginsOk(ed, 48.0, 48.0, 48.0, 48.0),
              "File > New keeps 0.5 in (48 px) root-frame margins on all four sides", passed, failed);
        const QPoint newCaret = caretOrigin(ed);
        check(newCaret == QPoint(48, 48),
              "File > New: caret sits at the 0.5 in margin origin (48, 48), not (0, 0)", passed, failed);
        const ParagraphRulerState freshRuler = readParagraphRulerState(ed->textCursor().blockFormat());
        check(qFuzzyIsNull(freshRuler.firstLineIndentPx) && qFuzzyIsNull(freshRuler.leftIndentPx) &&
                  qFuzzyIsNull(freshRuler.rightIndentPx) && freshRuler.tabStopsPx.isEmpty(),
              "File > New resets paragraph indents and tab stops", passed, failed);
        check(std::fabs(ed->tabStopDistance() - 48.0) < 0.01 && !ed->tabChangesFocus() &&
                  ed->document()->defaultFont().family() == styles.bodyFont().family(),
              "File > New keeps default body font, 0.5 in tab distance, Tab inserts tabs", passed, failed);
        const double rulerLeft = mw.documentView()->pageLayoutConfig().marginLeftIn * 96.0;
        check(std::fabs(rulerLeft - 48.0) < 0.01 && std::fabs(rulerLeft - newCaret.x()) < 0.01,
              "File > New: ruler layout 0.5 in margin band lines up with the caret origin", passed, failed);

        // Type into the fresh document: the text must land at the margin origin by the crop marks.
        for (QChar ch : QStringLiteral("Margins scuffed")) {
            QKeyEvent kp(QEvent::KeyPress, ch.unicode(), Qt::NoModifier, QString(ch));
            QApplication::sendEvent(ed, &kp);
        }
        QApplication::processEvents();
        const QPointF typedOrigin = blockOrigin(ed);
        std::printf("  [INFO] after File > New + typing: text origin (%.1f, %.1f), caret was (%d, %d)\n",
                    typedOrigin.x(), typedOrigin.y(), newCaret.x(), newCaret.y());
        check(ed->toPlainText() == QStringLiteral("Margins scuffed") &&
                  std::fabs(typedOrigin.x() - 48.0) < 0.01 && std::fabs(typedOrigin.y() - 48.0) < 0.01,
              "Typing after File > New lands at the 0.5 in margin origin (48, 48)", passed, failed);

        // Offscreen visual proof: ruler, crop marks and typed text after File > New.
        {
            ed->document()->setModified(false);
            QApplication::processEvents();
            const QImage shot = mw.grab().toImage();
            const bool saved = shot.save(QStringLiteral("/tmp/katsuji-newdoc-check.png"));
            check(saved && shot.width() > 400 && shot.height() > 300,
                  "Offscreen screenshot of the post-New window saved to /tmp/katsuji-newdoc-check.png", passed, failed);
        }

        // File > New a second time, straight after typing.
        ed->document()->setModified(false);
        if (newAct) newAct->trigger();
        check(marginsOk(ed, 48.0, 48.0, 48.0, 48.0) && caretOrigin(ed) == QPoint(48, 48),
              "Second File > New also keeps 0.5 in margins and caret at (48, 48)", passed, failed);

        // Custom page setup carries over to File > New, and ruler/caret follow it.
        {
            PageLayoutConfig custom;
            custom.marginLeftIn = 1.0;
            custom.marginRightIn = 1.25;
            custom.marginTopIn = 0.75;
            custom.marginBottomIn = 0.6;
            mw.documentView()->setPageLayoutConfig(custom);
            QApplication::processEvents();
            check(marginsOk(ed, 96.0, 120.0, 72.0, 57.6) && caretOrigin(ed) == QPoint(96, 72),
                  "Page Setup on an empty document immediately moves the caret to the new margins", passed, failed);
            ed->insertPlainText(QStringLiteral("custom"));
            ed->document()->setModified(false);
            if (newAct) newAct->trigger();
            check(marginsOk(ed, 96.0, 120.0, 72.0, 57.6) && caretOrigin(ed) == QPoint(96, 72) &&
                      std::fabs(mw.documentView()->pageLayoutConfig().marginLeftIn * 96.0 - 96.0) < 0.01,
                  "File > New keeps the current Page Setup margins, caret and ruler aligned", passed, failed);
            mw.documentView()->setPageLayoutConfig(PageLayoutConfig{});
            QApplication::processEvents();
            check(marginsOk(ed, 48.0, 48.0, 48.0, 48.0) && caretOrigin(ed) == QPoint(48, 48),
                  "Page Setup back to default restores 0.5 in margins and caret at (48, 48)", passed, failed);
        }

        // File > Open for every supported format.
        for (const char* ext : {".katsuji", ".html", ".md", ".docx", ".odt"}) {
            const QString p = QDir(docsDir).filePath(QStringLiteral("open-test") + QLatin1String(ext));
            ed->insertPlainText(QStringLiteral("Open path text"));
            const bool savedOk = saveDocument(p, ed->document(), mw.documentView()->pageLayoutConfig(), styles, &err);
            ed->document()->setModified(false);
            if (newAct) newAct->trigger();
            const bool opened = mw.openFilePath(p);
            char label[160];
            std::snprintf(label, sizeof(label), "Open %s keeps 0.5 in margins and text origin at (48, 48)", ext);
            const QPointF o = blockOrigin(ed);
            check(savedOk && opened && marginsOk(ed, 48.0, 48.0, 48.0, 48.0) &&
                      std::fabs(o.x() - 48.0) < 0.01 && std::fabs(o.y() - 48.0) < 0.01,
                  label, passed, failed);
        }

        // Crash-recovery snapshot load (same loadDocument path the restore prompt uses).
        {
            AutosaveManager am(docsDir);
            ed->insertPlainText(QStringLiteral("unsaved draft"));
            QString statusMsg;
            const bool snap = am.performSave(QString(), ed->document(), mw.documentView()->pageLayoutConfig(),
                                             styles, &statusMsg, &err) && am.hasRecoverySnapshot();
            ed->document()->setModified(false);
            if (newAct) newAct->trigger();
            const bool loaded = snap && loadDocument(am.recoveryFilePath(), ed->document(), styles, &err);
            ed->restorePageGeometry();
            const QPointF o = blockOrigin(ed);
            check(loaded && ed->toPlainText().contains(QStringLiteral("unsaved draft")) &&
                      marginsOk(ed, 48.0, 48.0, 48.0, 48.0) &&
                      std::fabs(o.x() - 48.0) < 0.01 && std::fabs(o.y() - 48.0) < 0.01,
                  "Crash-recovery snapshot restore keeps 0.5 in margins and text origin at (48, 48)", passed, failed);
            am.clearRecoverySnapshot();
        }

        // Safety net: raw content replacement that bypasses MainWindow still keeps margins.
        ed->clear();
        const bool rawClear = marginsOk(ed, 48.0, 48.0, 48.0, 48.0);
        ed->document()->setHtml(QStringLiteral("<p>html</p>"));
        const bool rawHtml = marginsOk(ed, 48.0, 48.0, 48.0, 48.0);
        ed->setMarkdown(QStringLiteral("# md"));
        const bool rawMd = marginsOk(ed, 48.0, 48.0, 48.0, 48.0);
        check(rawClear && rawHtml && rawMd,
              "Raw clear()/setHtml()/setMarkdown() cannot drop the page margins", passed, failed);
        mw.close();
    }


    // 10. Checklist & Semantic HTML core tests
    {
        KatsujiEditorWidget ked;
        ked.setLedgerSyncEnabled(true);

        const QString sampleHtml = QStringLiteral(
            "<h1>Weekend Plan</h1>"
            "<ul class=\"checklist\">"
            "<li class=\"task\"><input type=\"checkbox\" contenteditable=\"false\" data-ledger-id=\"led-1\" data-ledger-kind=\"todo\"><span>Call Mom</span></li>"
            "<li class=\"task done\"><input type=\"checkbox\" contenteditable=\"false\" checked=\"\" data-ledger-id=\"led-2\" data-ledger-kind=\"todo\"><span>Buy milk</span>"
            "<ul class=\"checklist\"><li class=\"task\"><input type=\"checkbox\" contenteditable=\"false\"><span>2% organic</span></li></ul></li>"
            "<li class=\"task\"><input type=\"checkbox\" contenteditable=\"false\" data-ledger-id=\"led-1\" data-ledger-kind=\"todo\"><span>Call Mom (mirror)</span></li>"
            "</ul>");
        ked.setSemanticHtml(sampleHtml);

        QTextBlock b0 = ked.document()->findBlockByNumber(0);
        QTextBlock b1 = ked.document()->findBlockByNumber(1);
        QTextBlock b2 = ked.document()->findBlockByNumber(2);
        QTextBlock b3 = ked.document()->findBlockByNumber(3);

        check(b0.blockFormat().headingLevel() == 1 && b0.text() == QStringLiteral("Weekend Plan"),
              "Semantic HTML loads H1 cleanly", passed, failed);
        check(isChecklistBlock(b1) && !isChecklistDone(b1) && checklistLedgerId(b1) == QStringLiteral("led-1") &&
                  checklistLedgerKind(b1) == QStringLiteral("todo"),
              "Checklist block preserves unchecked state, data-ledger-id, and data-ledger-kind", passed, failed);
        check(isChecklistBlock(b2) && isChecklistDone(b2) && checklistDepth(b2) == 0 &&
                  isChecklistBlock(b3) && !isChecklistDone(b3) && checklistDepth(b3) == 1,
              "Nested checklist block loads at depth 1 with checked parent", passed, failed);

        QString emittedLedger;
        QObject::connect(&ked, &KatsujiEditorWidget::ledgerCheckRequested, [&](const QString& lid) {
            emittedLedger = lid;
        });
        ked.toggleChecklistBlock(1, true);
        check(isChecklistDone(ked.document()->findBlockByNumber(1)) &&
                  isChecklistDone(ked.document()->findBlockByNumber(4)) &&
                  emittedLedger == QStringLiteral("led-1"),
              "Toggle checklist item syncs duplicate data-ledger-id and emits ledgerCheckRequested", passed, failed);

        ked.undo();
        check(!isChecklistDone(ked.document()->findBlockByNumber(1)) &&
                  !isChecklistDone(ked.document()->findBlockByNumber(4)),
              "Undo reverts checklist toggle and ledger sync atomically", passed, failed);

        const QString outHtml = ked.semanticHtml();
        check(outHtml.contains(QStringLiteral("<ul class=\"checklist\">")) &&
                  outHtml.contains(QStringLiteral("data-ledger-id=\"led-1\"")) &&
                  outHtml.contains(QStringLiteral("data-ledger-kind=\"todo\"")) &&
                  !outHtml.contains(QStringLiteral("-qt-paragraph-type")),
              "Semantic HTML writer emits canonical checklist HTML with zero Qt inline-style soup", passed, failed);

        KatsujiEditorWidget kbd;
        kbd.setSemanticHtml(QStringLiteral("<p></p>"));
        kbd.moveCursor(QTextCursor::End);
        kbd.insertPlainText(QStringLiteral("- [ ]"));
        QKeyEvent spaceEv(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
        QApplication::sendEvent(&kbd, &spaceEv);
        kbd.insertPlainText(QStringLiteral("First task"));
        QKeyEvent enterEv(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\n"));
        QApplication::sendEvent(&kbd, &enterEv);
        kbd.insertPlainText(QStringLiteral("Child task"));
        QKeyEvent tabEv(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier, QStringLiteral("\t"));
        QApplication::sendEvent(&kbd, &tabEv);
        QKeyEvent ctrlEnterEv(QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier);
        QApplication::sendEvent(&kbd, &ctrlEnterEv);
        QApplication::sendEvent(&kbd, &enterEv); // new empty item at depth 1
        QApplication::sendEvent(&kbd, &enterEv); // outdent to depth 0
        QApplication::sendEvent(&kbd, &enterEv); // exit to paragraph
        kbd.insertPlainText(QStringLiteral("After list"));

        check(isChecklistBlock(kbd.document()->findBlockByNumber(0)) &&
                  kbd.document()->findBlockByNumber(0).text() == QStringLiteral("First task") &&
                  isChecklistBlock(kbd.document()->findBlockByNumber(1)) &&
                  checklistDepth(kbd.document()->findBlockByNumber(1)) == 1 &&
                  isChecklistDone(kbd.document()->findBlockByNumber(1)) &&
                  !isChecklistBlock(kbd.document()->findBlockByNumber(2)) &&
                  kbd.document()->findBlockByNumber(2).text() == QStringLiteral("After list"),
              "Keyboard checklist flow (- [ ] autoformat, Enter, Tab, Ctrl+Enter, Enter-on-empty exit) works", passed, failed);

        for (const char* ext : {"html", "md", "docx", "odt"}) {
            const QString fp = tmpDir.filePath(QStringLiteral("cl_rt.%1").arg(QLatin1String(ext)));
            const bool saved = saveDocument(fp, kbd.document(), layout, styles, &err);
            QTextDocument reloaded;
            const bool loaded = saved && loadDocument(fp, &reloaded, styles, &err);
            bool foundFirst = false, foundChildDone = false;
            for (QTextBlock b = reloaded.begin(); b.isValid(); b = b.next()) {
                if (isChecklistBlock(b) && b.text().contains(QStringLiteral("First task")) && !isChecklistDone(b))
                    foundFirst = true;
                if (isChecklistBlock(b) && b.text().contains(QStringLiteral("Child task")) && isChecklistDone(b))
                    foundChildDone = true;
            }
            char lbl[128];
            std::snprintf(lbl, sizeof(lbl), "Checklist round-trips through .%s", ext);
            check(loaded && foundFirst && foundChildDone, lbl, passed, failed);
        }
    }


        // Round-2 review fixes: h4-h6, title, th, linked img, and paste (browser / Keep / Markdown)
        {
            QTextDocument d;
            const QString rich = QStringLiteral(
                "<html><head><title>Doc Title</title></head><body>"
                "<h4>H4</h4><h5>H5</h5><h6>H6</h6>"
                "<table><tr><th>ColA</th><td>ValB</td></tr></table>"
                "<p><a href=\"https://example.com\"><img src=\"pic.png\" width=\"64\"></a></p>"
                "</body></html>");
            loadSemanticHtml(&d, rich);
            const QString rt = toSemanticHtml(&d);
            check(d.metaInformation(QTextDocument::DocumentTitle) == QStringLiteral("Doc Title") &&
                      rt.contains(QStringLiteral("<h4>H4</h4>")) &&
                      rt.contains(QStringLiteral("<h5>H5</h5>")) &&
                      rt.contains(QStringLiteral("<h6>H6</h6>")) &&
                      rt.contains(QStringLiteral("<th>")) &&
                      rt.contains(QStringLiteral("<a href=\"https://example.com\"><img src=\"pic.png\" width=\"64\"></a>")),
                  "Round-2 fixes preserve h4-h6, <title> metadata, <th>, and linked <img>", passed, failed);

            // Paste tests: Google Keep/foreign HTML + Markdown plain text
            KatsujiEditorWidget pasteEd;
            pasteEd.setSemanticHtml(QStringLiteral("<p></p>"));
            pasteEd.insertNormalizedHtml(QStringLiteral(
                "<div><ul><li><input type=\"checkbox\" checked>Keep done item</li>"
                "<li><input type=\"checkbox\">Keep open item</li></ul></div>"));
            const QString keepOut = pasteEd.semanticHtml();
            check(keepOut.contains(QStringLiteral("Keep done item")) &&
                      keepOut.contains(QStringLiteral("checked=\"\"")) &&
                      keepOut.contains(QStringLiteral("Keep open item")),
                  "Paste from browser/Keep normalizes foreign checkboxes to canonical checklist", passed, failed);

            KatsujiEditorWidget mdPaste;
            mdPaste.setSemanticHtml(QStringLiteral("<p></p>"));
            const QString mdHtml = plainTextChecklistToHtml(QStringLiteral("- [ ] Alpha\n- [x] Beta\n  - [ ] Nested"));
            mdPaste.insertNormalizedHtml(mdHtml);
            const QString mdOut = mdPaste.semanticHtml();
            check(mdOut.contains(QStringLiteral("<ul class=\"checklist\">")) &&
                      mdOut.contains(QStringLiteral("Alpha")) &&
                      mdOut.contains(QStringLiteral("Beta")) &&
                      mdOut.contains(QStringLiteral("Nested")),
                  "Paste from Markdown checklist converts to canonical nested checklist", passed, failed);
        }


        // --- Full product review regressions (2026-12-31) ---
        {
            // Property ids must be distinct: styles vs checklist, page break vs table header.
            QTextDocument d;
            QTextCursor c(&d);
            StyleManager st;
            c.insertText(QStringLiteral("Chapter"));
            bool allHeadingsClean = true;
            for (StyleId id : {StyleId::Title, StyleId::Heading1, StyleId::Heading2, StyleId::Heading3,
                               StyleId::Blockquote, StyleId::Code}) {
                st.applyStyle(c, id);
                const QTextBlock b = d.begin();
                if (isChecklistBlock(b) || st.styleFromBlock(b) != id) allHeadingsClean = false;
            }
            check(allHeadingsClean,
                  "Applying Title/Heading/Blockquote/Code styles never turns the paragraph into a checklist", passed, failed);
            st.applyStyle(c, StyleId::Heading2);
            const QString h = toSemanticHtml(&d);
            check(h.contains(QStringLiteral("<h2")) && !h.contains(QStringLiteral("checklist")),
                  "Heading 2 serializes as <h2>, not as a checklist", passed, failed);
        }
        {
            QTextDocument d;
            loadSemanticHtml(&d, QStringLiteral("<table><tr><th>Head</th><th>Two</th></tr><tr><td>a</td><td>b</td></tr></table><div class=\"page-break\"></div><p>After</p>"));
            const QString out = toSemanticHtml(&d);
            check(out.contains(QStringLiteral("<th")) && out.contains(QStringLiteral("page-break")) &&
                      out.contains(QStringLiteral("Head")) && out.contains(QStringLiteral("After")),
                  "Table header cells and page breaks keep separate properties through HTML round-trip", passed, failed);
        }
        {
            // Insert Table through the real menu action, accept the dialog, then Tab must move cells.
            MainWindow mw(tmpDir.path());
            mw.show();
            QApplication::processEvents();
            PageTextEdit* ed = mw.documentView()->editor();
            QAction* ins = nullptr;
            for (QAction* a : mw.findChildren<QAction*>()) {
                QString t = a->text(); t.remove(QLatin1Char('&'));
                if (t.startsWith(QStringLiteral("Insert Table"))) ins = a;
            }
            QTimer::singleShot(100, []() {
                if (auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget())) dlg->accept();
            });
            if (ins) ins->trigger();
            QApplication::processEvents();
            const bool inCell = ed->textCursor().currentTable() != nullptr;
            const int col0 = inCell ? ed->textCursor().currentTable()->cellAt(ed->textCursor()).column() : -1;
            QKeyEvent tabEv(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier, QStringLiteral("\t"));
            
            QApplication::sendEvent(ed, &tabEv);
            QTextTable* t = ed->textCursor().currentTable();
            const int col1 = t ? t->cellAt(ed->textCursor()).column() : -1;
            check(ins && inCell && col0 == 0 && col1 == 1 && !ed->toPlainText().contains(QLatin1Char('\t')),
                  "Insert Table places the cursor in cell (0,0) and Tab moves to the next cell", passed, failed);
        }
        {
            QTextDocument d;
            loadSemanticHtml(&d, QStringLiteral("<ul class=\"checklist\"><li class=\"task\"><input type=\"checkbox\" contenteditable=\"false\"><span>Box one</span></li><li class=\"task done\"><input type=\"checkbox\" contenteditable=\"false\" checked=\"\"><span>Box two</span></li></ul><p>Body</p>"));
            const QString pdf = tmpDir.filePath(QStringLiteral("checklist.pdf"));
            PageLayoutConfig lay;
            QString e;
            const bool ok = exportPdf(pdf, &d, lay, &e);
            QFile f(pdf);
            QByteArray raw;
            if (f.open(QIODevice::ReadOnly)) raw = f.readAll();
            // Checklist boxes are vector curves drawn left of the text, inside the left page
            // margin. They only show if the page clip starts at the physical page edge (x = 0)
            // instead of the text area (x = 150 in PDF units for 0.5 in margins).
            int curves = 0;
            double clipLeft = 1e9;
            int pos = 0;
            while ((pos = raw.indexOf("stream", pos)) >= 0) {
                int b = pos + 6;
                if (raw.mid(b, 2) == "\r\n") b += 2; else if (raw.at(b) == '\n') b += 1;
                const int end = raw.indexOf("endstream", b);
                if (end < 0) break;
                QByteArray dec;
                {
                    const QByteArray src = raw.mid(b, end - b);
                    z_stream zs{};
                    if (inflateInit(&zs) == Z_OK) {
                        zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(src.constData()));
                        zs.avail_in = static_cast<uInt>(src.size());
                        QByteArray buf(65536, char(0));
                        int rc = Z_OK;
                        do {
                            zs.next_out = reinterpret_cast<Bytef*>(buf.data());
                            zs.avail_out = static_cast<uInt>(buf.size());
                            rc = inflate(&zs, Z_NO_FLUSH);
                            dec.append(buf.constData(), buf.size() - static_cast<int>(zs.avail_out));
                        } while (rc == Z_OK);
                        inflateEnd(&zs);
                    }
                }
                const QList<QByteArray> lines = dec.split('\n');
                for (int li = 0; li < lines.size(); ++li) {
                    const QByteArray line = lines[li].trimmed();
                    if (line.endsWith(" c")) ++curves;
                    // Clip rectangle: "x y m / x y l / x y l / x y l / h / W* n"; take its left edge.
                    if ((line == "W* n" || line == "W n") && li >= 5 && clipLeft > 1e8) {
                        for (int k = li - 5; k < li; ++k) {
                            const QList<QByteArray> n = lines[k].trimmed().split(' ');
                            if (n.size() == 3) clipLeft = qMin(clipLeft, n[0].toDouble());
                        }
                    }
                }
                pos = end + 9;
            }
            check(ok && curves >= 8 && clipLeft < 1.0,
                  "PDF export draws checklist boxes and clips from the physical page edge", passed, failed);
        }
        {
            QTextDocument d;
            QTextCursor c(&d);
            c.insertText(QStringLiteral("plain "));
            QTextCharFormat bf; bf.setFontWeight(QFont::Bold); c.insertText(QStringLiteral("bold"), bf);
            QTextCharFormat it; it.setFontItalic(true); c.insertText(QStringLiteral(" ital"), it);
            QTextCharFormat un; un.setFontUnderline(true); c.insertText(QStringLiteral(" under"), un);
            const QString odt = tmpDir.filePath(QStringLiteral("fmt.odt"));
            PageLayoutConfig lay; StyleManager st; QString e;
            QTextDocument back;
            const bool ok = saveDocument(odt, &d, lay, st, &e) && loadDocument(odt, &back, st, &e);
            bool bold = false, ital = false, under = false;
            for (QTextBlock b = back.begin(); b.isValid(); b = b.next()) {
                for (auto it2 = b.begin(); !it2.atEnd(); ++it2) {
                    const QTextFragment fr = it2.fragment();
                    if (!fr.isValid()) continue;
                    const QTextCharFormat f = fr.charFormat();
                    if (fr.text().contains(QStringLiteral("bold")) && f.fontWeight() >= QFont::Bold) bold = true;
                    if (fr.text().contains(QStringLiteral("ital")) && f.fontItalic()) ital = true;
                    if (fr.text().contains(QStringLiteral("under")) && f.fontUnderline()) under = true;
                }
            }
            check(ok && bold && ital && under,
                  "ODT save and load preserves bold, italic and underline", passed, failed);
        }

        {
            KatsujiEditorWidget lw;
            lw.setSemanticHtml(QStringLiteral("<p>Milk</p><p>Eggs</p>"));
            QTextCursor lc = lw.textCursor();
            lc.setPosition(lw.document()->findBlockByNumber(0).position());
            lc.setPosition(lw.document()->findBlockByNumber(1).position() + 1, QTextCursor::KeepAnchor);
            lw.setTextCursor(lc);
            lw.toggleList(false);
            const QString bullets = toSemanticHtml(lw.document());
            lw.toggleList(true);
            const QString numbers = toSemanticHtml(lw.document());
            lw.toggleList(true);
            const QString plain = toSemanticHtml(lw.document());
            lw.undo();
            const QString undone = toSemanticHtml(lw.document());
            check(bullets.contains(QStringLiteral("<ul><li>Milk</li><li>Eggs</li></ul>")) &&
                      numbers.contains(QStringLiteral("<ol><li>Milk</li><li>Eggs</li></ol>")) &&
                      !plain.contains(QStringLiteral("<li>")) && plain.contains(QStringLiteral("Milk")) &&
                      undone == numbers,
                  "Bulleted/Numbered list toggles serialize as <ul>/<ol>, toggle off, and undo restores", passed, failed);
        }

        {
            KatsujiEditorWidget bw;
            bw.setSemanticHtml(QStringLiteral("<p>Milk</p><p>Eggs</p>"));
            QTextCursor bc = bw.textCursor();
            bc.setPosition(bw.document()->findBlockByNumber(0).position());
            bc.setPosition(bw.document()->findBlockByNumber(1).position(), QTextCursor::KeepAnchor);
            bw.setTextCursor(bc);
            bw.toggleList(false);
            const QTextBlock b0 = bw.document()->findBlockByNumber(0);
            const QTextBlock b1 = bw.document()->findBlockByNumber(1);
            const bool onlyFirst = b0.textList() && !b1.textList();
            bw.setTextCursor(bc);
            bw.toggleList(false);
            check(onlyFirst && !bw.document()->findBlockByNumber(0).textList() &&
                      !bw.document()->findBlockByNumber(1).textList(),
                  "List toggle excludes the next block when a selection ends at its start", passed, failed);
        }

        {
            QTemporaryDir sdir;
            MainWindow mw(sdir.path());
            mw.show();
            mw.activateWindow();
            QApplication::processEvents();
            PageTextEdit* ed = mw.documentView()->editor();
            ed->setSemanticHtml(QStringLiteral("<p>Milk</p>"));
            ed->setFocus();
            QApplication::processEvents();
            int owners = 0;
            for (QAction* a : mw.findChildren<QAction*>()) {
                if (a->shortcuts().contains(QKeySequence(QStringLiteral("Ctrl+Shift+C")))) ++owners;
            }
            int menus = 0;
            for (QAction* top : mw.menuBar()->actions()) {
                if (!top->menu()) continue;
                for (QAction* a : top->menu()->actions()) {
                    if (a->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+C"))) ++menus;
                }
            }
            bool activated = false;
            if (QWindow* w = mw.windowHandle()) {
                QKeyEvent press(QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
                QCoreApplication::sendEvent(w, &press);
                QKeyEvent release(QEvent::KeyRelease, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
                QCoreApplication::sendEvent(w, &release);
                QApplication::processEvents();
                activated = isChecklistBlock(ed->document()->begin());
            }
            check(owners == 1 && menus == 2 && activated,
                  "Ctrl+Shift+C is one shared action in two menus and activates the checklist", passed, failed);
            ed->document()->setModified(false);
            mw.close();
        }

        {
            QTextDocument cd;
            loadSemanticHtml(&cd, QStringLiteral("<table><caption>Caption <b>text</b></caption><tr><td>A</td><td>B</td></tr></table>"));
            const QString co1 = toSemanticHtml(&cd);
            QTextDocument cd2;
            loadSemanticHtml(&cd2, co1);
            check(cd.toPlainText().contains(QStringLiteral("Caption text")) &&
                      cd.toPlainText().indexOf(QStringLiteral("Caption text")) < cd.toPlainText().indexOf(QStringLiteral("A")) &&
                      co1.contains(QStringLiteral("<table")) && toSemanticHtml(&cd2) == co1,
                  "HTML table caption is kept as text before the table", passed, failed);
        }

        {
            // Selecting list items and releasing the mouse builds clipboard HTML; copying a list
            // block format across documents used to crash.
            KatsujiEditorWidget sw;
            sw.setSemanticHtml(QStringLiteral("<ol><li>Milk</li><li>Eggs</li></ol><ul class=\"checklist\"><li class=\"task done\"><input type=\"checkbox\" contenteditable=\"false\" checked=\"\"><span>Done task</span></li></ul>"));
            QTextCursor sc(sw.document());
            sc.setPosition(0);
            sc.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
            sw.setTextCursor(sc);
            const QString sel = selectionToSemanticHtml(sw.textCursor());
            check(sel.contains(QStringLiteral("<ol>")) && sel.contains(QStringLiteral("Milk")) &&
                      sel.contains(QStringLiteral("Eggs")) && sel.contains(QStringLiteral("checklist")) &&
                      sel.contains(QStringLiteral("Done task")),
                  "Copying a selection of numbered-list and checklist items keeps both and does not crash", passed, failed);
        }

        {
            QTextDocument md;
            loadSemanticHtml(&md, QStringLiteral("<html><body><main><h2>Head two</h2><ul><li>one</li></ul><p>para</p></main></body></html>"));
            const QString mo = toSemanticHtml(&md);
            check(mo.contains(QStringLiteral("<h2>Head two</h2>")) && mo.contains(QStringLiteral("<li>one</li>")) &&
                      mo.contains(QStringLiteral("<p>para</p>")),
                  "Content wrapped in <main> keeps headings, lists and paragraphs", passed, failed);
        }

        {
            QTextDocument nb;
            loadSemanticHtml(&nb, QStringLiteral("<p>Title<br>&nbsp;</p>"));
            const QString nbOut = toSemanticHtml(&nb);
            check(nbOut.contains(QStringLiteral("<br>")) && nbOut.contains(QChar(0x00A0)),
                  "stripTrailingLineBreak preserves intentional <br>&nbsp;", passed, failed);
        }

    std::printf("=== Result: %d passed, %d failed (odt=%lld B, docx=%lld B, md=%lld B, pdf=%lld B) ===\n",
                passed, failed,
                static_cast<long long>(QFileInfo(odtPath).size()),
                static_cast<long long>(QFileInfo(docxPath).size()),
                static_cast<long long>(QFileInfo(mdPath).size()),
                static_cast<long long>(QFileInfo(pdfPath).size()));

    return failed == 0 ? 0 : 1;
}

} // namespace katsuji
