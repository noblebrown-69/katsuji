#include "doc_io.h"
#include "checklist.h"
#include "semantic_html.h"
#include "zip_min.h"

#include <QAbstractTextDocumentLayout>
#include <QHash>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QTextFragment>
#include <QTextList>
#include <QTextList>
#include <QTextTable>
#include <QVector>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <cmath>

namespace katsuji {

DocFormat detectFormatFromPath(const QString& filePath) {
    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == QStringLiteral("md") || ext == QStringLiteral("markdown")) return DocFormat::Markdown;
    if (ext == QStringLiteral("odt")) return DocFormat::Odt;
    if (ext == QStringLiteral("docx")) return DocFormat::Docx;
    if (ext == QStringLiteral("pdf")) return DocFormat::Pdf;
    return DocFormat::KatsujiHtml;
}

namespace {

// ---------------------------------------------------------------------------
// Native OOXML (.docx) Writer
// ---------------------------------------------------------------------------

void writeDocxRun(QXmlStreamWriter& w, const QString& text, const QTextCharFormat& cf) {
    w.writeStartElement(QStringLiteral("w:r"));
    w.writeStartElement(QStringLiteral("w:rPr"));

    const QFont f = cf.font();
    if (!f.family().isEmpty()) {
        w.writeEmptyElement(QStringLiteral("w:rFonts"));
        w.writeAttribute(QStringLiteral("w:ascii"), f.family());
        w.writeAttribute(QStringLiteral("w:hAnsi"), f.family());
        w.writeAttribute(QStringLiteral("w:cs"), f.family());
    }
    if (f.bold() || cf.fontWeight() >= QFont::Bold) {
        w.writeEmptyElement(QStringLiteral("w:b"));
    }
    if (f.italic() || cf.fontItalic()) {
        w.writeEmptyElement(QStringLiteral("w:i"));
    }
    if (f.underline() || cf.fontUnderline()) {
        w.writeEmptyElement(QStringLiteral("w:u"));
        w.writeAttribute(QStringLiteral("w:val"), QStringLiteral("single"));
    }
    const double pt = f.pointSizeF() > 0.0 ? f.pointSizeF() : 12.0;
    const int halfPts = qMax(8, static_cast<int>(std::round(pt * 2.0)));
    w.writeEmptyElement(QStringLiteral("w:sz"));
    w.writeAttribute(QStringLiteral("w:val"), QString::number(halfPts));

    w.writeEndElement(); // w:rPr

    w.writeStartElement(QStringLiteral("w:t"));
    w.writeAttribute(QStringLiteral("xml:space"), QStringLiteral("preserve"));
    w.writeCharacters(text);
    w.writeEndElement(); // w:t
    w.writeEndElement(); // w:r
}

void writeDocxParagraph(QXmlStreamWriter& w, const QTextBlock& block) {
    w.writeStartElement(QStringLiteral("w:p"));

    const QTextBlockFormat bf = block.blockFormat();
    const int hLevel = bf.headingLevel();
    const bool isChecklist = isChecklistBlock(block);
    const bool isList = (block.textList() != nullptr) || isChecklist;
    const bool pageBreakBefore = (bf.pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore) != 0;

    if (hLevel >= 1 && hLevel <= 3) {
        w.writeStartElement(QStringLiteral("w:pPr"));
        w.writeEmptyElement(QStringLiteral("w:pStyle"));
        w.writeAttribute(QStringLiteral("w:val"), QStringLiteral("Heading%1").arg(hLevel));
        if (pageBreakBefore) w.writeEmptyElement(QStringLiteral("w:pageBreakBefore"));
        w.writeEndElement();
    } else if (isList || pageBreakBefore) {
        w.writeStartElement(QStringLiteral("w:pPr"));
        if (isList) {
            w.writeEmptyElement(QStringLiteral("w:pStyle"));
            w.writeAttribute(QStringLiteral("w:val"), QStringLiteral("ListParagraph"));
        }
        if (isChecklist && checklistDepth(block) > 0) {
            w.writeEmptyElement(QStringLiteral("w:ind"));
            w.writeAttribute(QStringLiteral("w:left"), QString::number(checklistDepth(block) * 360));
        }
        if (pageBreakBefore) w.writeEmptyElement(QStringLiteral("w:pageBreakBefore"));
        w.writeEndElement();
    }

    if (isChecklist) {
        QTextCharFormat boxCf = block.charFormat();
        boxCf.setFontStrikeOut(false);
        const QString glyph = isChecklistDone(block) ? QStringLiteral("☑ ") : QStringLiteral("☐ ");
        writeDocxRun(w, glyph, boxCf);
    }

    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment frag = it.fragment();
        if (!frag.isValid()) continue;
        const QString txt = frag.text();
        if (txt.isEmpty()) continue;
        writeDocxRun(w, txt, frag.charFormat());
    }

    w.writeEndElement(); // w:p
}

void writeDocxTable(QXmlStreamWriter& w, QTextTable* table) {
    w.writeStartElement(QStringLiteral("w:tbl"));
    w.writeStartElement(QStringLiteral("w:tblPr"));
    w.writeEmptyElement(QStringLiteral("w:tblBorders"));
    w.writeEndElement(); // w:tblPr

    for (int r = 0; r < table->rows(); ++r) {
        w.writeStartElement(QStringLiteral("w:tr"));
        for (int c = 0; c < table->columns(); ++c) {
            QTextTableCell cell = table->cellAt(r, c);
            if (cell.row() != r || cell.column() != c) continue; // spanned cell
            w.writeStartElement(QStringLiteral("w:tc"));
            for (auto it = cell.begin(); !it.atEnd(); ++it) {
                QTextBlock b = it.currentBlock();
                if (b.isValid()) {
                    writeDocxParagraph(w, b);
                }
            }
            w.writeEndElement(); // w:tc
        }
        w.writeEndElement(); // w:tr
    }

    w.writeEndElement(); // w:tbl
}

bool saveDocx(const QString& filePath, const QTextDocument* doc, QString* errorOut) {
    QByteArray docXml;
    {
        QXmlStreamWriter w(&docXml);
        w.setAutoFormatting(false);
        w.writeStartDocument(QStringLiteral("1.0"), true);
        w.writeStartElement(QStringLiteral("w:document"));
        w.writeAttribute(QStringLiteral("xmlns:w"),
                         QStringLiteral("http://schemas.openxmlformats.org/wordprocessingml/2006/main"));
        w.writeStartElement(QStringLiteral("w:body"));

        QTextFrame* root = doc->rootFrame();
        for (auto it = root->begin(); !it.atEnd(); ++it) {
            if (QTextFrame* childFrame = it.currentFrame()) {
                if (auto* tbl = qobject_cast<QTextTable*>(childFrame)) {
                    writeDocxTable(w, tbl);
                }
            } else {
                QTextBlock block = it.currentBlock();
                if (block.isValid()) {
                    writeDocxParagraph(w, block);
                }
            }
        }

        w.writeEndElement(); // w:body
        w.writeEndElement(); // w:document
        w.writeEndDocument();
    }

    const QByteArray contentTypes(
        R"xml(<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="xml" ContentType="application/xml"/>
<Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>
<Override PartName="/word/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml"/>
</Types>)xml");

    const QByteArray rels(
        R"xml(<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/>
</Relationships>)xml");

    const QByteArray docRels(
        R"xml(<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/>
</Relationships>)xml");

    const QByteArray stylesXml(
        R"xml(<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<w:styles xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main">
<w:style w:type="paragraph" w:default="1" w:styleId="Normal"><w:name w:val="Normal"/></w:style>
<w:style w:type="paragraph" w:styleId="Heading1"><w:name w:val="heading 1"/><w:rPr><w:b/><w:sz w:val="36"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="Heading2"><w:name w:val="heading 2"/><w:rPr><w:b/><w:sz w:val="29"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="Heading3"><w:name w:val="heading 3"/><w:rPr><w:b/><w:sz w:val="25"/></w:rPr></w:style>
<w:style w:type="paragraph" w:styleId="ListParagraph"><w:name w:val="List Paragraph"/></w:style>
</w:styles>)xml");

    ZipArchive zip;
    zip.addEntry(QStringLiteral("[Content_Types].xml"), contentTypes);
    zip.addEntry(QStringLiteral("_rels/.rels"), rels);
    zip.addEntry(QStringLiteral("word/_rels/document.xml.rels"), docRels);
    zip.addEntry(QStringLiteral("word/styles.xml"), stylesXml);
    zip.addEntry(QStringLiteral("word/document.xml"), docXml);

    return zip.writeToFile(filePath, errorOut);
}

// ---------------------------------------------------------------------------
// Native OOXML (.docx) Reader
// ---------------------------------------------------------------------------

bool loadDocx(const QString& filePath, QTextDocument* doc, const StyleManager& styles, QString* errorOut) {
    ZipArchive zip;
    if (!zip.readFromFile(filePath, errorOut)) return false;

    const QByteArray xmlBytes = zip.entry(QStringLiteral("word/document.xml"));
    if (xmlBytes.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("DOCX archive missing word/document.xml");
        return false;
    }

    doc->clear();
    QTextCursor cursor(doc);
    QXmlStreamReader xr(xmlBytes);

    bool firstPara = true;
    int currentHeading = 0;
    bool inTable = false;
    QVector<QVector<QString>> tableRows;
    QVector<QString> currentRow;
    QString currentCellText;

    while (!xr.atEnd()) {
        xr.readNext();
        if (xr.isStartElement()) {
            const QString name = xr.name().toString();
            if (name == QStringLiteral("tbl")) {
                inTable = true;
                tableRows.clear();
            } else if (name == QStringLiteral("tr") && inTable) {
                currentRow.clear();
            } else if (name == QStringLiteral("tc") && inTable) {
                currentCellText.clear();
            } else if (name == QStringLiteral("p") && !inTable) {
                if (!firstPara) cursor.insertBlock();
                firstPara = false;
                currentHeading = 0;
                styles.applyStyle(cursor, StyleId::Body);
            } else if (name == QStringLiteral("pStyle") && !inTable) {
                const QString val = xr.attributes().value(QStringLiteral("val")).toString();
                if (val == QStringLiteral("Heading1") || val == QStringLiteral("1")) currentHeading = 1;
                else if (val == QStringLiteral("Heading2") || val == QStringLiteral("2")) currentHeading = 2;
                else if (val == QStringLiteral("Heading3") || val == QStringLiteral("3")) currentHeading = 3;
                if (currentHeading == 1) styles.applyStyle(cursor, StyleId::Heading1);
                else if (currentHeading == 2) styles.applyStyle(cursor, StyleId::Heading2);
                else if (currentHeading == 3) styles.applyStyle(cursor, StyleId::Heading3);
            } else if (name == QStringLiteral("r")) {
                QTextCharFormat cf = cursor.charFormat();
                QFont f = cf.font();
                QString runText;
                while (!(xr.isEndElement() && xr.name() == QStringLiteral("r")) && !xr.atEnd()) {
                    xr.readNext();
                    if (xr.isStartElement()) {
                        const QString rn = xr.name().toString();
                        if (rn == QStringLiteral("b")) f.setBold(true);
                        else if (rn == QStringLiteral("i")) f.setItalic(true);
                        else if (rn == QStringLiteral("u")) f.setUnderline(true);
                        else if (rn == QStringLiteral("rFonts")) {
                            const QString fam = xr.attributes().value(QStringLiteral("ascii")).toString();
                            if (!fam.isEmpty()) f.setFamily(fam);
                        } else if (rn == QStringLiteral("sz")) {
                            const int half = xr.attributes().value(QStringLiteral("val")).toInt();
                            if (half > 0) f.setPointSizeF(half / 2.0);
                        } else if (rn == QStringLiteral("t")) {
                            runText += xr.readElementText();
                        }
                    }
                }
                if (inTable) {
                    currentCellText += runText;
                } else if (!runText.isEmpty()) {
                    cf.setFont(f);
                    cursor.insertText(runText, cf);
                }
            }
        } else if (xr.isEndElement()) {
            const QString name = xr.name().toString();
            if (name == QStringLiteral("tc") && inTable) {
                currentRow.push_back(currentCellText.trimmed());
            } else if (name == QStringLiteral("tr") && inTable) {
                if (!currentRow.isEmpty()) tableRows.push_back(currentRow);
            } else if (name == QStringLiteral("tbl") && inTable) {
                inTable = false;
                if (!tableRows.isEmpty()) {
                    int maxCols = 1;
                    for (const auto& row : tableRows) maxCols = qMax(maxCols, static_cast<int>(row.size()));
                    if (!firstPara) cursor.insertBlock();
                    firstPara = false;
                    QTextTableFormat tf;
                    tf.setBorder(0.8);
                    tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
                    tf.setCellPadding(5.0);
                    QTextTable* tbl = cursor.insertTable(tableRows.size(), maxCols, tf);
                    for (int r = 0; r < tableRows.size(); ++r) {
                        for (int c = 0; c < tableRows[r].size(); ++c) {
                            QTextCursor cc = tbl->cellAt(r, c).firstCursorPosition();
                            cc.insertText(tableRows[r][c]);
                        }
                    }
                    cursor.movePosition(QTextCursor::End);
                }
            }
        }
    }

    if (xr.hasError()) {
        if (errorOut) *errorOut = xr.errorString();
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// ODT Reader (content.xml inside ZIP)
// ---------------------------------------------------------------------------

namespace {

// ODT attributes are namespace-qualified (style:name, text:style-name); match by local name.
QString odtAttr(const QXmlStreamAttributes& a, QLatin1String local) {
    for (const QXmlStreamAttribute& at : a) {
        if (at.name() == local) return at.value().toString();
    }
    return QString();
}

struct OdtTextStyle {
    bool bold = false;
    bool italic = false;
    bool underline = false;
};

// Collects style:style text properties (bold / italic / underline), resolving parent styles.
void readOdtStyles(const QByteArray& xml, QHash<QString, OdtTextStyle>& out, QHash<QString, QString>& parents) {
    if (xml.isEmpty()) return;
    QXmlStreamReader xr(xml);
    QString current;
    while (!xr.atEnd()) {
        xr.readNext();
        if (xr.isStartElement()) {
            const auto name = xr.name();
            if (name == QLatin1String("style")) {
                current = odtAttr(xr.attributes(), QLatin1String("name"));
                const QString parent = odtAttr(xr.attributes(), QLatin1String("parent-style-name"));
                if (!current.isEmpty() && !parent.isEmpty()) parents.insert(current, parent);
            } else if (name == QLatin1String("text-properties") && !current.isEmpty()) {
                OdtTextStyle st = out.value(current);
                const auto a = xr.attributes();
                const QString w = odtAttr(a, QLatin1String("font-weight"));
                if (!w.isEmpty()) st.bold = (w == QLatin1String("bold") || w.toInt() >= 600);
                const QString i = odtAttr(a, QLatin1String("font-style"));
                if (!i.isEmpty()) st.italic = (i == QLatin1String("italic") || i == QLatin1String("oblique"));
                const QString u = odtAttr(a, QLatin1String("text-underline-style"));
                if (!u.isEmpty()) st.underline = (u != QLatin1String("none"));
                out.insert(current, st);
            }
        } else if (xr.isEndElement() && xr.name() == QLatin1String("style")) {
            current.clear();
        }
    }
}

OdtTextStyle resolveOdtStyle(const QString& name, const QHash<QString, OdtTextStyle>& styles,
                             const QHash<QString, QString>& parents) {
    OdtTextStyle result;
    QString n = name;
    // Walk parents outermost-first so the child overrides.
    QStringList chain;
    for (int guard = 0; !n.isEmpty() && guard < 16; ++guard) {
        chain.prepend(n);
        n = parents.value(n);
    }
    for (const QString& c : chain) {
        if (!styles.contains(c)) continue;
        const OdtTextStyle st = styles.value(c);
        // Properties not specified by a style are indistinguishable from false here; bold/italic/
        // underline only ever turn on through ODT styles in practice, so OR is faithful enough.
        result.bold = result.bold || st.bold;
        result.italic = result.italic || st.italic;
        result.underline = result.underline || st.underline;
    }
    return result;
}

} // namespace

bool loadOdt(const QString& filePath, QTextDocument* doc, const StyleManager& styles, QString* errorOut) {
    ZipArchive zip;
    if (!zip.readFromFile(filePath, errorOut)) return false;

    const QByteArray xmlBytes = zip.entry(QStringLiteral("content.xml"));
    if (xmlBytes.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("ODT archive missing content.xml");
        return false;
    }

    QHash<QString, OdtTextStyle> textStyles;
    QHash<QString, QString> styleParents;
    readOdtStyles(zip.entry(QStringLiteral("styles.xml")), textStyles, styleParents);
    readOdtStyles(xmlBytes, textStyles, styleParents);

    doc->clear();
    QTextCursor cursor(doc);
    QXmlStreamReader xr(xmlBytes);
    bool firstPara = true;
    bool inPara = false;
    QVector<OdtTextStyle> spanStack;

    auto insertRun = [&](const QString& text) {
        if (text.isEmpty()) return;
        OdtTextStyle st;
        for (const OdtTextStyle& s : spanStack) {
            st.bold = st.bold || s.bold;
            st.italic = st.italic || s.italic;
            st.underline = st.underline || s.underline;
        }
        QTextCharFormat cf = cursor.blockCharFormat();
        if (!spanStack.isEmpty()) {
            cf.setFontWeight(st.bold ? QFont::Bold : QFont::Normal);
            cf.setFontItalic(st.italic);
            cf.setFontUnderline(st.underline);
        }
        cursor.insertText(text, cf);
    };

    while (!xr.atEnd()) {
        xr.readNext();
        if (xr.isStartElement()) {
            const QString name = xr.name().toString();
            if (name == QStringLiteral("h") || name == QStringLiteral("p")) {
                if (!firstPara) cursor.insertBlock();
                firstPara = false;
                inPara = true;
                spanStack.clear();
                if (name == QStringLiteral("h")) {
                    const int lvl = odtAttr(xr.attributes(), QLatin1String("outline-level")).toInt();
                    if (lvl == 1) styles.applyStyle(cursor, StyleId::Heading1);
                    else if (lvl == 2) styles.applyStyle(cursor, StyleId::Heading2);
                    else styles.applyStyle(cursor, StyleId::Heading3);
                } else {
                    styles.applyStyle(cursor, StyleId::Body);
                }
            } else if (inPara && name == QStringLiteral("span")) {
                const QString sn = odtAttr(xr.attributes(), QLatin1String("style-name"));
                spanStack.push_back(resolveOdtStyle(sn, textStyles, styleParents));
            } else if (inPara && name == QStringLiteral("s")) {
                const int n = qMax(1, odtAttr(xr.attributes(), QLatin1String("c")).toInt());
                insertRun(QString(n, QLatin1Char(' ')));
            } else if (inPara && name == QStringLiteral("tab")) {
                insertRun(QStringLiteral("\t"));
            } else if (inPara && name == QStringLiteral("line-break")) {
                insertRun(QString(QChar::LineSeparator));
            }
        } else if (xr.isEndElement()) {
            const auto name = xr.name();
            if (name == QLatin1String("h") || name == QLatin1String("p")) {
                inPara = false;
                spanStack.clear();
            } else if (inPara && name == QLatin1String("span") && !spanStack.isEmpty()) {
                spanStack.pop_back();
            }
        } else if (xr.isCharacters() && inPara) {
            insertRun(xr.text().toString());
        }
    }
    return !xr.hasError();
}


void convertGlyphChecklistBlocks(QTextDocument* doc) {
    if (!doc) return;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (isChecklistBlock(b)) continue;
        const QString t = b.text();
        int i = 0;
        while (i < t.size() && t[i] == QLatin1Char(' ')) ++i;
        if (i < t.size() && (t[i] == QChar(0x2610) || t[i] == QChar(0x2611) || t[i] == QChar(0x2612))) {
            const bool done = (t[i] != QChar(0x2610));
            int removeLen = i + 1;
            if (removeLen < t.size() && t[removeLen] == QLatin1Char(' ')) ++removeLen;
            const int depth = qBound(0, i / 2, 6);
            QTextCursor c(b);
            c.movePosition(QTextCursor::StartOfBlock);
            c.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, removeLen);
            c.removeSelectedText();
            c.setBlockFormat(makeChecklistBlockFormat(b.blockFormat(), done, depth));
            if (done) applyChecklistDoneVisuals(c, true, QColor(QStringLiteral("#1e1d1a")), QColor(QStringLiteral("#ffffff")));
        }
    }
}

void convertQtMarkerChecklists(QTextDocument* doc) {
    if (!doc) return;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const auto marker = b.blockFormat().marker();
        if (marker == QTextBlockFormat::MarkerType::Unchecked ||
            marker == QTextBlockFormat::MarkerType::Checked) {
            const bool done = (marker == QTextBlockFormat::MarkerType::Checked);
            int depth = 0;
            if (QTextList* list = b.textList()) {
                depth = qMax(0, list->format().indent() - 1);
                list->remove(b);
            }
            QTextBlockFormat bf = b.blockFormat();
            bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
            QTextCursor c(b);
            c.setBlockFormat(makeChecklistBlockFormat(bf, done, depth));
            if (done) applyChecklistDoneVisuals(c, true, QColor(QStringLiteral("#1e1d1a")), QColor(QStringLiteral("#ffffff")));
        }
    }
}

QString documentToMarkdownWithChecklists(const QTextDocument* doc) {
    bool hasChecklist = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (isChecklistBlock(b)) { hasChecklist = true; break; }
    }
    if (!hasChecklist) return doc->toMarkdown();

    std::unique_ptr<QTextDocument> clone(doc->clone());
    for (QTextBlock b = clone->begin(); b.isValid(); b = b.next()) {
        if (!isChecklistBlock(b)) continue;
        const bool done = isChecklistDone(b);
        const int depth = checklistDepth(b);
        QTextCursor c(b);
        QTextBlockFormat bf = clearChecklistBlockFormat(b.blockFormat());
        bf.setMarker(done ? QTextBlockFormat::MarkerType::Checked : QTextBlockFormat::MarkerType::Unchecked);
        c.setBlockFormat(bf);
        QTextListFormat lf;
        lf.setStyle(QTextListFormat::ListDisc);
        lf.setIndent(depth + 1);
        c.createList(lf);
    }
    return clone->toMarkdown(QTextDocument::MarkdownDialectGitHub);
}

std::unique_ptr<QTextDocument> cloneWithGlyphChecklists(const QTextDocument* doc) {
    std::unique_ptr<QTextDocument> clone(doc->clone());
    for (QTextBlock b = clone->begin(); b.isValid(); b = b.next()) {
        if (!isChecklistBlock(b)) continue;
        const bool done = isChecklistDone(b);
        const int depth = checklistDepth(b);
        QTextCursor c(b);
        c.movePosition(QTextCursor::StartOfBlock);
        QTextCharFormat cf = b.charFormat();
        cf.setFontStrikeOut(false);
        const QString prefix = QString(depth * 2, QLatin1Char(' ')) +
                               (done ? QStringLiteral("☑ ") : QStringLiteral("☐ "));
        c.insertText(prefix, cf);
    }
    return clone;
}

} // namespace

bool loadDocument(const QString& filePath,
                  QTextDocument* doc,
                  const StyleManager& styles,
                  QString* errorOut) {
    if (!doc) return false;
    const DocFormat fmt = detectFormatFromPath(filePath);

    if (fmt == DocFormat::Docx) {
        const bool ok = loadDocx(filePath, doc, styles, errorOut);
        if (ok) convertGlyphChecklistBlocks(doc);
        return ok;
    }
    if (fmt == DocFormat::Odt) {
        const bool ok = loadOdt(filePath, doc, styles, errorOut);
        if (ok) convertGlyphChecklistBlocks(doc);
        return ok;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    if (fmt == DocFormat::Markdown) {
        doc->setMarkdown(text);
        convertQtMarkerChecklists(doc);
    } else {
        loadSemanticHtml(doc, text);
    }
    return true;
}

bool saveDocument(const QString& filePath,
                  const QTextDocument* doc,
                  const PageLayoutConfig& layout,
                  const StyleManager& /*styles*/,
                  QString* errorOut) {
    if (!doc) return false;
    const DocFormat fmt = detectFormatFromPath(filePath);

    if (fmt == DocFormat::Pdf) {
        return exportPdf(filePath, doc, layout, errorOut);
    }
    if (fmt == DocFormat::Docx) {
        return saveDocx(filePath, doc, errorOut);
    }
    if (fmt == DocFormat::Odt) {
        auto odtDoc = cloneWithGlyphChecklists(doc);
        QTextDocumentWriter writer(filePath, QByteArrayLiteral("ODF"));
        if (!writer.write(odtDoc.get())) {
            if (errorOut) *errorOut = QStringLiteral("Failed to write ODT file.");
            return false;
        }
        return true;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    const QByteArray payload = (fmt == DocFormat::Markdown)
        ? documentToMarkdownWithChecklists(doc).toUtf8()
        : toSemanticHtml(doc).toUtf8();
    if (file.write(payload) != payload.size()) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    return true;
}

bool exportPdf(const QString& filePath,
               const QTextDocument* doc,
               const PageLayoutConfig& layout,
               QString* errorOut) {
    if (!doc) return false;

    QPdfWriter writer(filePath);
    writer.setResolution(300);
    writer.setPageLayout(layout.qtPageLayout());
    writer.setCreator(QStringLiteral("Katsuji v0.1"));
    if (!layout.documentTitle.isEmpty()) {
        writer.setTitle(layout.documentTitle);
    }

    // Clone the document so we paginate cleanly at printer DPI without mutating the editor.
    std::unique_ptr<QTextDocument> clone(doc->clone());
    clone->setDocumentMargin(0.0);

    // Strip the on-screen rootFrame margins because QPdfWriter applies the physical page margins.
    QTextFrameFormat rf = clone->rootFrame()->frameFormat();
    rf.setLeftMargin(0.0);
    rf.setRightMargin(0.0);
    rf.setTopMargin(0.0);
    rf.setBottomMargin(0.0);
    clone->rootFrame()->setFrameFormat(rf);

    const QRectF paintRect = writer.pageLayout().paintRectPixels(writer.resolution());
    const QRectF fullRect = writer.pageLayout().fullRectPixels(writer.resolution());

    // Scale document coordinate space from 96 DPI (Qt screen) to 300 DPI (PDF) for crisp 1:1 WYSIWYG.
    const double scale = static_cast<double>(writer.resolution()) / 96.0;
    const QSizeF docPageSize(paintRect.width() / scale, paintRect.height() / scale);
    clone->setPageSize(docPageSize);

    const int totalPages = qMax(1, clone->pageCount());

    QPainter painter(&writer);
    if (!painter.isActive()) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open QPdfWriter painter.");
        return false;
    }

    QFont hfFont = clone->defaultFont();
    hfFont.setPointSizeF(9.0);
    hfFont.setBold(false);
    hfFont.setItalic(false);

    for (int page = 1; page <= totalPages; ++page) {
        if (page > 1 && !writer.newPage()) {
            if (errorOut) *errorOut = QStringLiteral("Failed to start new PDF page.");
            return false;
        }

        // Paint document slice for this page
        painter.save();
        painter.translate(paintRect.left(), paintRect.top());
        painter.scale(scale, scale);

        const double sliceTop = (page - 1) * docPageSize.height();
        painter.translate(0.0, -sliceTop);
        // Checklist boxes are drawn left of their text, inside the left page margin, so the
        // horizontal clip must span the physical page; vertically it stays one page slice.
        const double leftPad = paintRect.left() / scale;
        const double rightPad = (fullRect.right() - paintRect.right()) / scale;
        QRectF clip(-leftPad, sliceTop, docPageSize.width() + leftPad + rightPad, docPageSize.height());
        painter.setClipRect(clip);

        QAbstractTextDocumentLayout::PaintContext ctx;
        ctx.clip = clip;
        clone->documentLayout()->draw(&painter, ctx);
        paintChecklistBoxes(painter, clone.get(), clip.toAlignedRect(), QPointF(0.0, 0.0),
                            QColor(QStringLiteral("#1e1d1a")),
                            QColor(QStringLiteral("#2a6f97")),
                            QColor(QStringLiteral("#ffffff")));
        painter.restore();

        // Paint running header & footer inside the physical margin band
        painter.save();
        painter.setFont(hfFont);
        painter.setPen(QColor(QStringLiteral("#55524c")));

        if (!layout.headerTemplate.trimmed().isEmpty()) {
            const QString hdr = layout.expandTemplate(layout.headerTemplate, page, totalPages);
            QRectF hdrRect(paintRect.left(), fullRect.top() + paintRect.top() * 0.35,
                           paintRect.width(), paintRect.top() * 0.45);
            painter.drawText(hdrRect, Qt::AlignRight | Qt::AlignVCenter, hdr);
        }
        if (!layout.footerTemplate.trimmed().isEmpty()) {
            const QString ftr = layout.expandTemplate(layout.footerTemplate, page, totalPages);
            const double bottomBand = fullRect.bottom() - paintRect.bottom();
            QRectF ftrRect(paintRect.left(), paintRect.bottom() + bottomBand * 0.25,
                           paintRect.width(), bottomBand * 0.45);
            painter.drawText(ftrRect, Qt::AlignCenter, ftr);
        }
        painter.restore();
    }

    painter.end();
    return true;
}

} // namespace katsuji
