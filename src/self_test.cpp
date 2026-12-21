#include "self_test.h"
#include "doc_io.h"
#include "document_view.h"
#include "find_replace.h"
#include "font_picker.h"
#include "main_window.h"
#include "page_layout.h"
#include "style_manager.h"
#include "table_ops.h"
#include "zip_min.h"

#include <QApplication>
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
#include <cstdio>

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
    std::printf("=== Katsuji v0.1 Self-Test Suite ===\n");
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

    std::printf("=== Result: %d passed, %d failed (odt=%lld B, docx=%lld B, md=%lld B, pdf=%lld B) ===\n",
                passed, failed,
                static_cast<long long>(QFileInfo(odtPath).size()),
                static_cast<long long>(QFileInfo(docxPath).size()),
                static_cast<long long>(QFileInfo(mdPath).size()),
                static_cast<long long>(QFileInfo(pdfPath).size()));

    return failed == 0 ? 0 : 1;
}

} // namespace katsuji
