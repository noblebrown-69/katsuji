#include "style_manager.h"

#include <QFontDatabase>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

namespace katsuji {

namespace {

QString pickInstalledFamily(const QStringList& preferred, const QString& fallback) {
    const QStringList avail = QFontDatabase::families();
    for (const QString& f : preferred) {
        if (avail.contains(f)) return f;
    }
    return fallback;
}

constexpr int kStyleIdProperty = QTextFormat::UserProperty + 201; // distinct from checklist.h 101..105 and semantic_html.h 106..110

} // namespace

StyleManager::StyleManager() {
    const QString serif = pickInstalledFamily(
        {QStringLiteral("Liberation Serif"), QStringLiteral("DejaVu Serif"),
         QStringLiteral("Noto Serif"), QStringLiteral("Georgia")},
        QStringLiteral("Serif"));
    const QString sans = pickInstalledFamily(
        {QStringLiteral("Liberation Sans"), QStringLiteral("DejaVu Sans"),
         QStringLiteral("Noto Sans")},
        QStringLiteral("Sans"));
    const QString mono = pickInstalledFamily(
        {QStringLiteral("Liberation Mono"), QStringLiteral("DejaVu Sans Mono"),
         QStringLiteral("Noto Sans Mono")},
        QStringLiteral("Monospace"));

    styles_ = {
        {StyleId::Body, QStringLiteral("Body"), 0, serif, 12.0, false, false,
         130.0, 0.0, 6.0, 0.0, QColor(QStringLiteral("#1a1a1a")), QColor()},
        {StyleId::Title, QStringLiteral("Title"), 0, serif, 24.0, true, false,
         115.0, 6.0, 14.0, 0.0, QColor(QStringLiteral("#121212")), QColor()},
        {StyleId::Heading1, QStringLiteral("Heading 1"), 1, sans, 18.0, true, false,
         120.0, 14.0, 6.0, 0.0, QColor(QStringLiteral("#1a1a1a")), QColor()},
        {StyleId::Heading2, QStringLiteral("Heading 2"), 2, sans, 14.5, true, false,
         120.0, 12.0, 4.0, 0.0, QColor(QStringLiteral("#2a2a2a")), QColor()},
        {StyleId::Heading3, QStringLiteral("Heading 3"), 3, sans, 12.5, true, false,
         120.0, 8.0, 4.0, 0.0, QColor(QStringLiteral("#3a3a3a")), QColor()},
        {StyleId::Blockquote, QStringLiteral("Blockquote"), 0, serif, 11.5, false, true,
         135.0, 6.0, 6.0, 24.0, QColor(QStringLiteral("#4a453e")), QColor()},
        {StyleId::Code, QStringLiteral("Code"), 0, mono, 10.0, false, false,
         120.0, 4.0, 6.0, 12.0, QColor(QStringLiteral("#1f2328")), QColor(QStringLiteral("#f3f1ec"))}
    };
}

const NamedStyle& StyleManager::style(StyleId id) const {
    for (const NamedStyle& s : styles_) {
        if (s.id == id) return s;
    }
    return styles_.first();
}

QString StyleManager::styleName(StyleId id) const {
    return style(id).name;
}

StyleId StyleManager::styleFromBlock(const QTextBlock& block) const {
    const QTextBlockFormat bf = block.blockFormat();
    if (bf.hasProperty(kStyleIdProperty)) {
        return static_cast<StyleId>(bf.intProperty(kStyleIdProperty));
    }
    const int lvl = bf.headingLevel();
    if (lvl == 1) return StyleId::Heading1;
    if (lvl == 2) return StyleId::Heading2;
    if (lvl == 3) return StyleId::Heading3;
    return StyleId::Body;
}

QFont StyleManager::bodyFont() const {
    const NamedStyle& s = style(StyleId::Body);
    QFont font(s.fontFamily);
    font.setPointSizeF(s.pointSize);
    font.setBold(s.bold);
    font.setItalic(s.italic);
    font.setKerning(true);
    return font;
}

QTextCharFormat StyleManager::charFormatForStyle(StyleId id) const {
    const NamedStyle& s = style(id);
    QTextCharFormat cf;
    QFont font(s.fontFamily);
    font.setPointSizeF(s.pointSize);
    font.setBold(s.bold);
    font.setItalic(s.italic);
    font.setKerning(true);
    cf.setFont(font);
    if (s.foreground.isValid()) {
        cf.setForeground(s.foreground);
    }
    return cf;
}

void StyleManager::applyStyle(QTextCursor& cursor, StyleId id) const {
    const NamedStyle& s = style(id);

    cursor.beginEditBlock();

    QTextBlockFormat bf = cursor.blockFormat();
    bf.setHeadingLevel(s.headingLevel);
    bf.setLineHeight(s.lineHeightPercent, QTextBlockFormat::ProportionalHeight);
    bf.setTopMargin(s.spaceBeforePt);
    bf.setBottomMargin(s.spaceAfterPt);
    bf.setLeftMargin(s.leftMarginPt);
    bf.setProperty(kStyleIdProperty, static_cast<int>(s.id));
    if (s.background.isValid()) {
        bf.setBackground(s.background);
    } else {
        bf.clearBackground();
    }

    QTextCharFormat cf;
    QFont font(s.fontFamily);
    font.setPointSizeF(s.pointSize);
    font.setBold(s.bold);
    font.setItalic(s.italic);
    font.setKerning(true);
    cf.setFont(font);
    if (s.foreground.isValid()) {
        cf.setForeground(s.foreground);
    }

    // Apply to entire selected blocks (or current block if no selection)
    QTextCursor blockCursor = cursor;
    if (!blockCursor.hasSelection()) {
        blockCursor.select(QTextCursor::BlockUnderCursor);
    }
    blockCursor.mergeBlockFormat(bf);
    blockCursor.mergeCharFormat(cf);
    cursor.setBlockCharFormat(cf);
    cursor.setCharFormat(cf);

    cursor.endEditBlock();
}

QVector<OutlineEntry> StyleManager::extractOutline(const QTextDocument* doc) const {
    QVector<OutlineEntry> out;
    if (!doc) return out;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const int lvl = b.blockFormat().headingLevel();
        if (lvl >= 1 && lvl <= 3) {
            const QString txt = b.text().trimmed();
            if (!txt.isEmpty()) {
                out.push_back(OutlineEntry{b.blockNumber(), b.position(), lvl, txt});
            }
        }
    }
    return out;
}

void StyleManager::insertTableOfContents(QTextCursor& cursor, const QTextDocument* doc) const {
    const QVector<OutlineEntry> entries = extractOutline(doc);
    cursor.beginEditBlock();

    applyStyle(cursor, StyleId::Heading2);
    cursor.insertText(QStringLiteral("Table of Contents"));
    cursor.insertBlock();
    applyStyle(cursor, StyleId::Body);

    if (entries.isEmpty()) {
        cursor.insertText(QStringLiteral("(No headings found in document yet.)"));
        cursor.insertBlock();
    } else {
        for (const OutlineEntry& e : entries) {
            QString indent(qMax(0, e.level - 1) * 4, QLatin1Char(' '));
            cursor.insertText(indent + QStringLiteral("• ") + e.title);
            cursor.insertBlock();
        }
    }

    cursor.endEditBlock();
}

} // namespace katsuji
