#pragma once

#include <QColor>
#include <QFont>
#include <QString>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QVector>

class QTextBlock;
class QTextCursor;
class QTextDocument;

namespace katsuji {

enum class StyleId {
    Body,
    Title,
    Heading1,
    Heading2,
    Heading3,
    Blockquote,
    Code
};

struct NamedStyle {
    StyleId id;
    QString name;
    int headingLevel = 0;       // 0 = body/other, 1..3 = H1..H3
    QString fontFamily;
    double pointSize = 12.0;
    bool bold = false;
    bool italic = false;
    double lineHeightPercent = 125.0;
    double spaceBeforePt = 0.0;
    double spaceAfterPt = 6.0;
    double leftMarginPt = 0.0;
    QColor foreground;
    QColor background;
};

struct OutlineEntry {
    int blockNumber = 0;
    int position = 0;
    int level = 1;
    QString title;
};

class StyleManager {
public:
    StyleManager();

    const QVector<NamedStyle>& styles() const { return styles_; }
    const NamedStyle& style(StyleId id) const;
    StyleId styleFromBlock(const QTextBlock& block) const;
    QString styleName(StyleId id) const;
    QFont bodyFont() const;
    QTextCharFormat charFormatForStyle(StyleId id) const;

    void applyStyle(QTextCursor& cursor, StyleId id) const;
    QVector<OutlineEntry> extractOutline(const QTextDocument* doc) const;
    void insertTableOfContents(QTextCursor& cursor, const QTextDocument* doc) const;

private:
    QVector<NamedStyle> styles_;
};

} // namespace katsuji
