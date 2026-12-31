#include "semantic_html.h"
#include <QTextDocumentFragment>
#include "checklist.h"

#include <QFont>
#include <QHash>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextFrame>
#include <QTextImageFormat>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <QTextTableCell>
#include <QTextTableFormat>
#include <QVector>
#include <memory>

namespace katsuji {

namespace {

// ============================================================================
// Lightweight tolerant HTML DOM parser (handles fragments, unclosed tags,
// void elements, entities, and preserves data-ledger-* attributes)
// ============================================================================

struct DomNode {
    enum Type { Element, Text };
    Type type = Element;
    QString tag; // lowercase for Element
    QString text;
    QVector<QPair<QString, QString>> attrs;
    QVector<std::shared_ptr<DomNode>> children;

    QString attr(const QString& name) const {
        const QString low = name.toLower();
        for (const auto& kv : attrs) {
            if (kv.first == low) return kv.second;
        }
        return QString();
    }
    bool hasAttr(const QString& name) const {
        const QString low = name.toLower();
        for (const auto& kv : attrs) {
            if (kv.first == low) return true;
        }
        return false;
    }
    bool hasClass(const QString& cls) const {
        const QString c = attr(QStringLiteral("class"));
        if (c.isEmpty()) return false;
        const QStringList parts = c.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        for (const QString& p : parts) {
            if (p.compare(cls, Qt::CaseInsensitive) == 0) return true;
        }
        return false;
    }
    QString plainText() const {
        if (type == Text) return text;
        if (tag == QLatin1String("br")) return QStringLiteral("\n");
        QString out;
        for (const auto& c : children) out += c->plainText();
        return out;
    }
};

using NodePtr = std::shared_ptr<DomNode>;

QString decodeHtmlEntities(const QString& s) {
    if (!s.contains(QLatin1Char('&'))) return s;
    QString out;
    out.reserve(s.size());
    int i = 0;
    const int n = s.size();
    while (i < n) {
        if (s[i] != QLatin1Char('&')) {
            out += s[i++];
            continue;
        }
        const int semi = s.indexOf(QLatin1Char(';'), i + 1);
        if (semi < 0 || semi - i > 12) {
            out += s[i++];
            continue;
        }
        const QString ent = s.mid(i + 1, semi - i - 1);
        bool ok = false;
        if (ent.startsWith(QLatin1Char('#'))) {
            uint cp = 0;
            if (ent.size() > 2 && (ent[1] == QLatin1Char('x') || ent[1] == QLatin1Char('X'))) {
                cp = ent.mid(2).toUInt(&ok, 16);
            } else {
                cp = ent.mid(1).toUInt(&ok, 10);
            }
            if (ok && cp > 0) {
                if (cp <= 0xFFFF) out += QChar(static_cast<ushort>(cp));
                else out += QString::fromUcs4(reinterpret_cast<const char32_t*>(&cp), 1);
                i = semi + 1;
                continue;
            }
        } else {
            static const QHash<QString, QString> kNamed = {
                {QStringLiteral("amp"), QStringLiteral("&")},
                {QStringLiteral("lt"), QStringLiteral("<")},
                {QStringLiteral("gt"), QStringLiteral(">")},
                {QStringLiteral("quot"), QStringLiteral("\"")},
                {QStringLiteral("apos"), QStringLiteral("'")},
                {QStringLiteral("nbsp"), QString(QChar(0x00A0))},
                {QStringLiteral("mdash"), QString(QChar(0x2014))},
                {QStringLiteral("ndash"), QString(QChar(0x2013))},
                {QStringLiteral("hellip"), QString(QChar(0x2026))},
                {QStringLiteral("middot"), QString(QChar(0x00B7))},
                {QStringLiteral("bull"), QString(QChar(0x2022))},
                {QStringLiteral("lsquo"), QString(QChar(0x2018))},
                {QStringLiteral("rsquo"), QString(QChar(0x2019))},
                {QStringLiteral("ldquo"), QString(QChar(0x201C))},
                {QStringLiteral("rdquo"), QString(QChar(0x201D))},
                {QStringLiteral("copy"), QString(QChar(0x00A9))},
                {QStringLiteral("reg"), QString(QChar(0x00AE))},
                {QStringLiteral("trade"), QString(QChar(0x2122))},
                {QStringLiteral("times"), QString(QChar(0x00D7))},
                {QStringLiteral("rarr"), QString(QChar(0x2192))},
                {QStringLiteral("larr"), QString(QChar(0x2190))},
                {QStringLiteral("deg"), QString(QChar(0x00B0))},
            };
            auto it = kNamed.find(ent);
            if (it != kNamed.end()) {
                out += it.value();
                i = semi + 1;
                continue;
            }
        }
        out += s[i++];
    }
    return out;
}

QString htmlEscape(const QString& s) {
    QString out;
    out.reserve(s.size() + 16);
    for (const QChar c : s) {
        switch (c.unicode()) {
        case '&':  out += QStringLiteral("&amp;"); break;
        case '<':  out += QStringLiteral("&lt;"); break;
        case '>':  out += QStringLiteral("&gt;"); break;
        case '"':  out += QStringLiteral("&quot;"); break;
        case 0x2028: out += QStringLiteral("<br>"); break;
        default:   out += c; break;
        }
    }
    return out;
}

QString attrEscape(const QString& s) {
    QString out;
    out.reserve(s.size() + 8);
    for (const QChar c : s) {
        switch (c.unicode()) {
        case '&': out += QStringLiteral("&amp;"); break;
        case '<': out += QStringLiteral("&lt;"); break;
        case '>': out += QStringLiteral("&gt;"); break;
        case '"': out += QStringLiteral("&quot;"); break;
        default:  out += c; break;
        }
    }
    return out;
}

bool isVoidTag(const QString& tag) {
    return tag == QLatin1String("br") || tag == QLatin1String("hr") ||
           tag == QLatin1String("img") || tag == QLatin1String("input") ||
           tag == QLatin1String("meta") || tag == QLatin1String("link") ||
           tag == QLatin1String("col") || tag == QLatin1String("area") ||
           tag == QLatin1String("base") || tag == QLatin1String("source") ||
           tag == QLatin1String("wbr");
}

bool isSkipSubtreeTag(const QString& tag) {
    return tag == QLatin1String("script") || tag == QLatin1String("style") ||
           tag == QLatin1String("head") || tag == QLatin1String("title") ||
           tag == QLatin1String("noscript") || tag == QLatin1String("template");
}

NodePtr parseHtmlDom(const QString& html) {
    auto root = std::make_shared<DomNode>();
    root->type = DomNode::Element;
    root->tag = QStringLiteral("#root");

    QVector<NodePtr> stack;
    stack.push_back(root);

    int i = 0;
    const int n = html.size();
    while (i < n) {
        if (html[i] != QLatin1Char('<')) {
            int j = html.indexOf(QLatin1Char('<'), i);
            if (j < 0) j = n;
            const QString txt = decodeHtmlEntities(html.mid(i, j - i));
            if (!txt.isEmpty()) {
                auto tn = std::make_shared<DomNode>();
                tn->type = DomNode::Text;
                tn->text = txt;
                stack.back()->children.push_back(tn);
            }
            i = j;
            continue;
        }

        // Comment
        if (html.mid(i, 4) == QLatin1String("<!--")) {
            int end = html.indexOf(QStringLiteral("-->"), i + 4);
            i = (end < 0) ? n : end + 3;
            continue;
        }
        // DOCTYPE or processing instruction
        if (i + 1 < n && (html[i + 1] == QLatin1Char('!') || html[i + 1] == QLatin1Char('?'))) {
            int end = html.indexOf(QLatin1Char('>'), i + 2);
            i = (end < 0) ? n : end + 1;
            continue;
        }

        // Find closing '>' respecting quoted attribute values
        int gt = i + 1;
        QChar quote;
        while (gt < n) {
            const QChar ch = html[gt];
            if (!quote.isNull()) {
                if (ch == quote) quote = QChar();
            } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                quote = ch;
            } else if (ch == QLatin1Char('>')) {
                break;
            }
            ++gt;
        }
        if (gt >= n) break;

        QString raw = html.mid(i + 1, gt - i - 1).trimmed();
        i = gt + 1;
        if (raw.isEmpty()) continue;

        bool closing = false;
        if (raw.startsWith(QLatin1Char('/'))) {
            closing = true;
            raw = raw.mid(1).trimmed();
        }
        bool selfClosing = false;
        if (!closing && raw.endsWith(QLatin1Char('/'))) {
            selfClosing = true;
            raw.chop(1);
            raw = raw.trimmed();
        }

        int sp = 0;
        while (sp < raw.size() && !raw[sp].isSpace()) ++sp;
        const QString tag = raw.left(sp).toLower();
        if (tag.isEmpty()) continue;

        if (closing) {
            // Pop back to matching tag if present on stack
            for (int k = stack.size() - 1; k >= 1; --k) {
                if (stack[k]->tag == tag) {
                    stack.resize(k);
                    break;
                }
            }
            continue;
        }

        if (isSkipSubtreeTag(tag)) {
            if (!selfClosing && !isVoidTag(tag)) {
                const QString closeNeedle = QStringLiteral("</") + tag;
                int pos = i;
                while (pos < n) {
                    int idx = html.indexOf(closeNeedle, pos, Qt::CaseInsensitive);
                    if (idx < 0) { i = n; break; }
                    int endGt = html.indexOf(QLatin1Char('>'), idx + closeNeedle.size());
                    i = (endGt < 0) ? n : endGt + 1;
                    break;
                }
            }
            continue;
        }

        // Implicit auto-close for common HTML elements
        if (tag == QLatin1String("p") && stack.back()->tag == QLatin1String("p")) {
            stack.pop_back();
        } else if (tag == QLatin1String("li") && stack.back()->tag == QLatin1String("li")) {
            stack.pop_back();
        } else if ((tag == QLatin1String("td") || tag == QLatin1String("th")) &&
                   (stack.back()->tag == QLatin1String("td") || stack.back()->tag == QLatin1String("th"))) {
            stack.pop_back();
        } else if (tag == QLatin1String("tr") && stack.back()->tag == QLatin1String("tr")) {
            stack.pop_back();
        }

        auto el = std::make_shared<DomNode>();
        el->type = DomNode::Element;
        el->tag = tag;

        // Parse attributes
        int p = sp;
        const int rn = raw.size();
        while (p < rn) {
            while (p < rn && raw[p].isSpace()) ++p;
            if (p >= rn) break;
            int aStart = p;
            while (p < rn && !raw[p].isSpace() && raw[p] != QLatin1Char('=')) ++p;
            const QString aName = raw.mid(aStart, p - aStart).toLower();
            while (p < rn && raw[p].isSpace()) ++p;
            QString aVal;
            if (p < rn && raw[p] == QLatin1Char('=')) {
                ++p;
                while (p < rn && raw[p].isSpace()) ++p;
                if (p < rn && (raw[p] == QLatin1Char('"') || raw[p] == QLatin1Char('\''))) {
                    const QChar q = raw[p++];
                    const int vStart = p;
                    while (p < rn && raw[p] != q) ++p;
                    aVal = decodeHtmlEntities(raw.mid(vStart, p - vStart));
                    if (p < rn) ++p;
                } else {
                    const int vStart = p;
                    while (p < rn && !raw[p].isSpace()) ++p;
                    aVal = decodeHtmlEntities(raw.mid(vStart, p - vStart));
                }
            }
            if (!aName.isEmpty()) {
                el->attrs.push_back({aName, aVal});
            }
        }

        stack.back()->children.push_back(el);
        if (!selfClosing && !isVoidTag(tag)) {
            stack.push_back(el);
        }
    }

    // If <body> exists, return <body> as root
    std::function<NodePtr(const NodePtr&)> findBody = [&](const NodePtr& node) -> NodePtr {
        if (node->type == DomNode::Element && node->tag == QLatin1String("body")) return node;
        for (const auto& c : node->children) {
            if (auto b = findBody(c)) return b;
        }
        return nullptr;
    };
    if (auto body = findBody(root)) return body;
    return root;
}

// ============================================================================
// Normalized intermediate block model
// ============================================================================

struct InlineState {
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strike = false;
    bool code = false;
    bool super = false;
    bool sub = false;
    QString href;
    QString color;
    QString fontFamily;
    double fontPt = 0.0;
};

struct InlineRun {
    QString text;
    InlineState state;
    bool isImage = false;
    QString imgSrc;
    double imgWidth = 0.0;
};

struct SemBlock;
struct TableCellData {
    bool header = false;
    int colSpan = 1;
    int rowSpan = 1;
    QVector<SemBlock> blocks;
};

struct SemBlock {
    enum Kind {
        Paragraph,
        Heading,
        ChecklistItem,
        ListItem,
        Blockquote,
        CodeBlock,
        HorizontalRule,
        PageBreak,
        Table
    };
    Kind kind = Paragraph;
    int level = 0;         // Heading 1..3, or ChecklistItem/ListItem depth 0+
    bool ordered = false;  // for ListItem
    bool checked = false;  // for ChecklistItem
    QString ledgerId;      // for ChecklistItem
    QString ledgerKind;    // for ChecklistItem
    Qt::Alignment align = Qt::AlignLeft;
    QVector<InlineRun> runs;
    QVector<QVector<TableCellData>> rows; // for Table
};

bool isListTag(const QString& t) {
    return t == QLatin1String("ul") || t == QLatin1String("ol");
}

bool isCheckboxInput(const NodePtr& n) {
    if (!n || n->type != DomNode::Element || n->tag != QLatin1String("input")) return false;
    const QString t = n->attr(QStringLiteral("type")).toLower();
    return t.isEmpty() || t == QLatin1String("checkbox");
}

NodePtr findOwnCheckbox(const NodePtr& li) {
    if (!li) return nullptr;
    for (const auto& c : li->children) {
        if (isCheckboxInput(c)) return c;
        if (c->type == DomNode::Element && !isListTag(c->tag) && c->tag != QLatin1String("li")) {
            if (auto sub = findOwnCheckbox(c)) return sub;
        }
    }
    return nullptr;
}

bool looksLikeChecklist(const NodePtr& ul) {
    if (!ul || ul->type != DomNode::Element || !isListTag(ul->tag)) return false;
    if (ul->hasClass(QStringLiteral("checklist"))) return true;
    for (const auto& c : ul->children) {
        if (c->type == DomNode::Element && c->tag == QLatin1String("li")) {
            if (findOwnCheckbox(c)) return true;
            if (c->attr(QStringLiteral("role")).contains(QStringLiteral("checkbox"), Qt::CaseInsensitive))
                return true;
        }
    }
    return false;
}

bool hasDescendantList(const NodePtr& n) {
    if (!n || n->type != DomNode::Element) return false;
    for (const auto& c : n->children) {
        if (c->type == DomNode::Element) {
            if (isListTag(c->tag) || hasDescendantList(c)) return true;
        }
    }
    return false;
}

void parseCssIntoInline(const QString& style, InlineState& st) {
    const QStringList decls = style.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& d : decls) {
        const int col = d.indexOf(QLatin1Char(':'));
        if (col <= 0) continue;
        const QString prop = d.left(col).trimmed().toLower();
        const QString val = d.mid(col + 1).trimmed();
        const QString vlow = val.toLower();
        if (prop == QLatin1String("font-weight")) {
            if (vlow == QLatin1String("bold") || vlow.toInt() >= 600) st.bold = true;
        } else if (prop == QLatin1String("font-style")) {
            if (vlow == QLatin1String("italic") || vlow == QLatin1String("oblique")) st.italic = true;
        } else if (prop == QLatin1String("text-decoration") || prop == QLatin1String("text-decoration-line")) {
            if (vlow.contains(QLatin1String("underline"))) st.underline = true;
            if (vlow.contains(QLatin1String("line-through"))) st.strike = true;
        } else if (prop == QLatin1String("color")) {
            if (!vlow.startsWith(QLatin1String("var(")) && vlow != QLatin1String("inherit")) {
                // Keep deliberate custom colors (skip black/white default boilerplate only when writing)
                st.color = val;
            }
        }
    }
}

Qt::Alignment parseTextAlign(const QString& style) {
    static const QRegularExpression re(QStringLiteral("text-align\\s*:\\s*(left|center|right|justify)"),
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(style);
    if (!m.hasMatch()) return Qt::AlignLeft;
    const QString a = m.captured(1).toLower();
    if (a == QLatin1String("center")) return Qt::AlignHCenter;
    if (a == QLatin1String("right")) return Qt::AlignRight;
    if (a == QLatin1String("justify")) return Qt::AlignJustify;
    return Qt::AlignLeft;
}

void collectInlineRuns(const NodePtr& node, InlineState st, QVector<InlineRun>& runs, const NodePtr& skipBox = nullptr) {
    if (!node || node == skipBox) return;
    if (node->type == DomNode::Text) {
        QString t = node->text;
        t.remove(QChar(0x200B)); // strip zero-width placeholder
        if (!t.isEmpty()) {
            runs.push_back({t, st, false, QString(), 0.0});
        }
        return;
    }
    const QString& tag = node->tag;
    if (isListTag(tag) || isCheckboxInput(node)) return;
    if (tag == QLatin1String("br")) {
        runs.push_back({QString(QChar(0x2028)), st, false, QString(), 0.0});
        return;
    }
    if (tag == QLatin1String("img")) {
        InlineRun r;
        r.isImage = true;
        r.state = st;
        r.imgSrc = node->attr(QStringLiteral("src"));
        r.imgWidth = node->attr(QStringLiteral("width")).toDouble();
        runs.push_back(r);
        return;
    }

    InlineState next = st;
    if (tag == QLatin1String("b") || tag == QLatin1String("strong")) next.bold = true;
    else if (tag == QLatin1String("i") || tag == QLatin1String("em")) next.italic = true;
    else if (tag == QLatin1String("u")) next.underline = true;
    else if (tag == QLatin1String("s") || tag == QLatin1String("strike") || tag == QLatin1String("del")) next.strike = true;
    else if (tag == QLatin1String("code")) next.code = true;
    else if (tag == QLatin1String("sup")) next.super = true;
    else if (tag == QLatin1String("sub")) next.sub = true;
    else if (tag == QLatin1String("a")) {
        const QString href = node->attr(QStringLiteral("href"));
        if (!href.isEmpty()) next.href = href;
    }
    const QString style = node->attr(QStringLiteral("style"));
    if (!style.isEmpty()) parseCssIntoInline(style, next);

    for (const auto& c : node->children) {
        collectInlineRuns(c, next, runs, skipBox);
    }
}

QString runsPlainText(const QVector<InlineRun>& runs) {
    QString s;
    for (const auto& r : runs) s += r.text;
    return s;
}

bool matchMarkdownChecklistLine(const QString& line, bool& doneOut, int& prefixLenOut) {
    static const QRegularExpression re(
        QStringLiteral("^\\s*(?:[-*\\x{2022}+]\\s*)?(?:\\[([ xX\\x{2713}\\x{2714}]?)\\]|([\\x{2610}\\x{2611}\\x{2612}\\x{25a2}\\x{25fb}\\x{2713}\\x{2714}\\x{2717}]))\\s+"));
    const auto m = re.match(line);
    if (!m.hasMatch()) return false;
    const QString b1 = m.captured(1);
    const QString b2 = m.captured(2);
    if (!b1.isEmpty()) {
        doneOut = (b1 != QLatin1String(" "));
    } else if (!b2.isEmpty()) {
        const QChar c = b2[0];
        doneOut = (c != QChar(0x2610) && c != QChar(0x25A2) && c != QChar(0x25FB));
    } else {
        doneOut = false;
    }
    prefixLenOut = m.capturedLength();
    return true;
}

QVector<InlineRun> stripLeadingChars(const QVector<InlineRun>& runs, int count) {
    QVector<InlineRun> out;
    int skip = count;
    for (const auto& r : runs) {
        if (r.isImage) {
            out.push_back(r);
            continue;
        }
        if (skip <= 0) {
            out.push_back(r);
        } else if (skip >= r.text.size()) {
            skip -= r.text.size();
        } else {
            InlineRun cut = r;
            cut.text = r.text.mid(skip);
            skip = 0;
            out.push_back(cut);
        }
    }
    return out;
}

void stripTrailingLineBreak(QVector<InlineRun>& runs) {
    while (!runs.isEmpty()) {
        auto& last = runs.back();
        if (last.isImage) break;
        // Strip trailing whitespace only if a U+2028 precedes it, or strip trailing U+2028 directly
        int end = last.text.size();
        int k = end;
        while (k > 0 && (last.text[k - 1] == QLatin1Char(' ') || last.text[k - 1] == QLatin1Char('\t') || last.text[k - 1] == QLatin1Char('\n') || last.text[k - 1] == QLatin1Char('\r'))) --k;
        if (k > 0 && last.text[k - 1] == QChar(0x2028)) {
            last.text.truncate(k - 1);
            if (last.text.isEmpty()) runs.pop_back();
            continue;
        }
        // If this whole run is whitespace and the previous run ends with U+2028, drop the whitespace run too
        if (k == 0 && runs.size() >= 2 && !runs[runs.size() - 2].isImage &&
            runs[runs.size() - 2].text.endsWith(QChar(0x2028))) {
            runs.pop_back();
            continue;
        }
        break;
    }
}

void extractBlocks(const NodePtr& node, QVector<SemBlock>& out, bool isRootLevel);

void extractChecklist(const NodePtr& ul, QVector<SemBlock>& out, int depth) {
    for (const auto& c : ul->children) {
        if (c->type == DomNode::Text) {
            if (!c->text.trimmed().isEmpty()) {
                SemBlock h;
                h.kind = SemBlock::Paragraph;
                InlineState bold; bold.bold = true;
                h.runs.push_back({c->text.trimmed(), bold, false, QString(), 0.0});
                out.push_back(h);
            }
            continue;
        }
        if (isListTag(c->tag)) {
            extractChecklist(c, out, depth);
            continue;
        }
        if (c->tag != QLatin1String("li")) {
            extractBlocks(c, out, false);
            continue;
        }

        const NodePtr box = findOwnCheckbox(c);
        QVector<NodePtr> subLists;
        QVector<NodePtr> labelBlocks;
        QVector<InlineRun> inlineRuns;

        std::function<void(const NodePtr&)> gather = [&](const NodePtr& parent) {
            for (const auto& ch : parent->children) {
                if (ch == box) continue;
                if (ch->type == DomNode::Element && isListTag(ch->tag)) {
                    subLists.push_back(ch);
                    continue;
                }
                if (ch->type == DomNode::Element && (ch->tag == QLatin1String("p") || ch->tag == QLatin1String("div"))) {
                    if (hasDescendantList(ch)) {
                        gather(ch);
                    } else {
                        labelBlocks.push_back(ch);
                    }
                    continue;
                }
                if (ch->type == DomNode::Element && hasDescendantList(ch) && ch->tag != QLatin1String("li")) {
                    gather(ch);
                    continue;
                }
                collectInlineRuns(ch, InlineState{}, inlineRuns, box);
            }
        };
        gather(c);

        QString labelText;
        for (const auto& lb : labelBlocks) {
            const QString t = lb->plainText().trimmed();
            if (!t.isEmpty()) {
                if (!labelText.isEmpty()) labelText += QLatin1Char(' ');
                labelText += t;
            }
        }
        QString ownTrimmed = runsPlainText(inlineRuns);
        ownTrimmed.remove(QRegularExpression(QStringLiteral("[\\s\\x{00a0}\\x{200b}\\x{2028}]")));

        // Stray completely empty wrapper item (no checkbox, no text, no sub-lists, no <br>/<img>)
        const bool hasBrOrImg = std::any_of(inlineRuns.begin(), inlineRuns.end(), [](const InlineRun& r) {
            return r.isImage || r.text.contains(QChar(0x2028));
        });
        if (!box && subLists.isEmpty() && ownTrimmed.isEmpty() && labelText.isEmpty() && !hasBrOrImg) {
            continue;
        }

        // Wrapper item: no checkbox of its own, holds nested list(s) (F.R.I.D.A.Y. weekend journal format)
        if (!box && !subLists.isEmpty() && ownTrimmed.isEmpty()) {
            if (!labelText.isEmpty()) {
                SemBlock h;
                h.kind = (depth == 0) ? SemBlock::Heading : SemBlock::Paragraph;
                h.level = (depth == 0) ? 3 : 0;
                InlineState bold; bold.bold = true;
                h.runs.push_back({labelText, bold, false, QString(), 0.0});
                out.push_back(h);
            }
            for (const auto& sub : subLists) {
                extractChecklist(sub, out, depth);
            }
            continue;
        }

        // Regular checklist item
        SemBlock item;
        item.kind = SemBlock::ChecklistItem;
        item.level = depth;
        item.checked = c->hasClass(QStringLiteral("done")) ||
                       c->attr(QStringLiteral("aria-checked")).compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
        if (box) {
            if (box->hasAttr(QStringLiteral("checked"))) item.checked = true;
            item.ledgerId = box->attr(QStringLiteral("data-ledger-id"));
            item.ledgerKind = box->attr(QStringLiteral("data-ledger-kind"));
        }

        for (const auto& lb : labelBlocks) {
            if (!inlineRuns.isEmpty()) {
                inlineRuns.push_back({QString(QChar(0x2028)), InlineState{}, false, QString(), 0.0});
            }
            collectInlineRuns(lb, InlineState{}, inlineRuns, box);
        }

        // Strip trailing placeholder <br> inside empty item
        stripTrailingLineBreak(inlineRuns);

        // Strip leading "[ ] " / "[x] " if typed directly inside an item
        {
            const QString pt = runsPlainText(inlineRuns);
            static const QRegularExpression leadRe(QStringLiteral("^\\s*\\[([ xX]?)\\]\\s+"));
            const auto m = leadRe.match(pt);
            if (m.hasMatch()) {
                if (!m.captured(1).isEmpty() && m.captured(1) != QLatin1String(" ")) {
                    item.checked = true;
                }
                inlineRuns = stripLeadingChars(inlineRuns, m.capturedLength());
            }
        }

        // Clear strikeout from inline runs on done items so it isn't double-stored
        if (item.checked) {
            for (auto& r : inlineRuns) r.state.strike = false;
        }

        item.runs = std::move(inlineRuns);
        out.push_back(std::move(item));

        for (const auto& sub : subLists) {
            extractChecklist(sub, out, depth + 1);
        }
    }
}

void extractRegularList(const NodePtr& ul, QVector<SemBlock>& out, int depth) {
    const bool ordered = (ul->tag == QLatin1String("ol"));
    for (const auto& c : ul->children) {
        if (c->type != DomNode::Element) continue;
        if (isListTag(c->tag)) {
            if (looksLikeChecklist(c)) extractChecklist(c, out, depth);
            else extractRegularList(c, out, depth + 1);
            continue;
        }
        if (c->tag != QLatin1String("li")) { extractBlocks(c, out, false); continue; }

        SemBlock item;
        item.kind = SemBlock::ListItem;
        item.level = depth;
        item.ordered = ordered;
        QVector<NodePtr> subLists;
        for (const auto& ch : c->children) {
            if (ch->type == DomNode::Element && isListTag(ch->tag)) {
                subLists.push_back(ch);
            } else {
                collectInlineRuns(ch, InlineState{}, item.runs);
            }
        }
        stripTrailingLineBreak(item.runs);
        out.push_back(std::move(item));
        for (const auto& sub : subLists) {
            if (looksLikeChecklist(sub)) extractChecklist(sub, out, depth + 1);
            else extractRegularList(sub, out, depth + 1);
        }
    }
}

void emitParagraphOrMarkdownChecklist(const QVector<InlineRun>& runs, Qt::Alignment align, QVector<SemBlock>& out) {
    // Split runs into lines on U+2028 (<br>) to check for markdown checklist lines
    QVector<QVector<InlineRun>> lines;
    lines.push_back({});
    for (const auto& r : runs) {
        if (r.isImage) {
            lines.back().push_back(r);
            continue;
        }
        int start = 0;
        while (start <= r.text.size()) {
            const int br = r.text.indexOf(QChar(0x2028), start);
            if (br < 0) {
                const QString part = r.text.mid(start);
                if (!part.isEmpty()) {
                    InlineRun nr = r;
                    nr.text = part;
                    lines.back().push_back(nr);
                }
                break;
            }
            const QString part = r.text.mid(start, br - start);
            if (!part.isEmpty()) {
                InlineRun nr = r;
                nr.text = part;
                lines.back().push_back(nr);
            }
            lines.push_back({});
            start = br + 1;
        }
    }

    bool anyMdCheck = false;
    for (const auto& line : lines) {
        bool done = false;
        int plen = 0;
        if (matchMarkdownChecklistLine(runsPlainText(line), done, plen)) {
            anyMdCheck = true;
            break;
        }
    }

    if (!anyMdCheck) {
        SemBlock b;
        b.kind = SemBlock::Paragraph;
        b.align = align;
        b.runs = runs;
        stripTrailingLineBreak(b.runs);
        out.push_back(std::move(b));
        return;
    }

    SemBlock curPara;
    curPara.kind = SemBlock::Paragraph;
    curPara.align = align;
    bool hasCurPara = false;

    auto flushPara = [&]() {
        if (hasCurPara) {
            out.push_back(std::move(curPara));
            curPara = SemBlock{};
            curPara.kind = SemBlock::Paragraph;
            curPara.align = align;
            hasCurPara = false;
        }
    };

    for (const auto& line : lines) {
        const QString lt = runsPlainText(line);
        bool done = false;
        int plen = 0;
        if (matchMarkdownChecklistLine(lt, done, plen)) {
            flushPara();
            SemBlock item;
            item.kind = SemBlock::ChecklistItem;
            item.level = 0;
            item.checked = done;
            item.runs = stripLeadingChars(line, plen);
            out.push_back(std::move(item));
        } else {
            if (lt.trimmed().isEmpty() && line.isEmpty()) continue;
            if (hasCurPara) {
                curPara.runs.push_back({QString(QChar(0x2028)), InlineState{}, false, QString(), 0.0});
            }
            for (const auto& r : line) curPara.runs.push_back(r);
            hasCurPara = true;
        }
    }
    flushPara();
}

SemBlock extractTable(const NodePtr& tbl) {
    SemBlock tb;
    tb.kind = SemBlock::Table;

    std::function<void(const NodePtr&)> walkRows = [&](const NodePtr& n) {
        for (const auto& c : n->children) {
            if (c->type != DomNode::Element) continue;
            if (c->tag == QLatin1String("thead") || c->tag == QLatin1String("tbody") || c->tag == QLatin1String("tfoot")) {
                walkRows(c);
            } else if (c->tag == QLatin1String("tr")) {
                QVector<TableCellData> row;
                for (const auto& cell : c->children) {
                    if (cell->type != DomNode::Element) continue;
                    if (cell->tag != QLatin1String("td") && cell->tag != QLatin1String("th")) continue;
                    TableCellData cd;
                    cd.header = (cell->tag == QLatin1String("th"));
                    cd.colSpan = qMax(1, cell->attr(QStringLiteral("colspan")).toInt());
                    cd.rowSpan = qMax(1, cell->attr(QStringLiteral("rowspan")).toInt());
                    extractBlocks(cell, cd.blocks, false);
                    if (cd.blocks.isEmpty()) {
                        SemBlock emptyP;
                        emptyP.kind = SemBlock::Paragraph;
                        cd.blocks.push_back(emptyP);
                    }
                    row.push_back(std::move(cd));
                }
                if (!row.isEmpty()) tb.rows.push_back(std::move(row));
            }
        }
    };
    walkRows(tbl);
    return tb;
}

bool isBlockElement(const NodePtr& n) {
    if (!n || n->type != DomNode::Element) return false;
    const QString& t = n->tag;
    return t == QLatin1String("p") || t == QLatin1String("div") || t == QLatin1String("h1") ||
           t == QLatin1String("h2") || t == QLatin1String("h3") || t == QLatin1String("h4") ||
           t == QLatin1String("h5") || t == QLatin1String("h6") || t == QLatin1String("ul") ||
           t == QLatin1String("ol") || t == QLatin1String("table") || t == QLatin1String("blockquote") ||
           t == QLatin1String("pre") || t == QLatin1String("hr") || t == QLatin1String("section") ||
           t == QLatin1String("article") || t == QLatin1String("header") || t == QLatin1String("footer") ||
           t == QLatin1String("main") || t == QLatin1String("nav");
}

void extractBlocks(const NodePtr& container, QVector<SemBlock>& out, bool isRootLevel) {
    QVector<InlineRun> pendingInline;
    auto flushPending = [&]() {
        if (pendingInline.isEmpty()) return;
        const QString txt = runsPlainText(pendingInline).trimmed();
        if (!txt.isEmpty()) {
            // Bare short first line at root level (e.g. "1/2 Weekend<p></p>...") becomes <h1>
            if (isRootLevel && out.isEmpty() && txt.size() <= 80 && !txt.contains(QChar(0x2028))) {
                SemBlock h;
                h.kind = SemBlock::Heading;
                h.level = 1;
                h.runs = std::move(pendingInline);
                out.push_back(std::move(h));
            } else {
                emitParagraphOrMarkdownChecklist(pendingInline, Qt::AlignLeft, out);
            }
        }
        pendingInline.clear();
    };

    for (const auto& c : container->children) {
        if (c->type == DomNode::Text) {
            if (!c->text.trimmed().isEmpty() || !pendingInline.isEmpty()) {
                collectInlineRuns(c, InlineState{}, pendingInline);
            }
            continue;
        }
        if (!isBlockElement(c)) {
            collectInlineRuns(c, InlineState{}, pendingInline);
            continue;
        }
        flushPending();

        const QString& tag = c->tag;
        if (tag == QLatin1String("hr")) {
            SemBlock b;
            b.kind = SemBlock::HorizontalRule;
            out.push_back(b);
            continue;
        }
        if (tag == QLatin1String("div") && c->hasClass(QStringLiteral("page-break"))) {
            SemBlock b;
            b.kind = SemBlock::PageBreak;
            out.push_back(b);
            continue;
        }
        if (isListTag(tag)) {
            if (looksLikeChecklist(c)) extractChecklist(c, out, 0);
            else extractRegularList(c, out, 0);
            continue;
        }
        if (tag == QLatin1String("table")) {
            // Katsuji has no table-caption model; keep the caption's text as a block before the table.
            for (const auto& part : c->children) {
                if (part->type == DomNode::Element && part->tag == QLatin1String("caption")) {
                    extractBlocks(part, out, false);
                }
            }
            SemBlock tb = extractTable(c);
            if (!tb.rows.isEmpty()) out.push_back(std::move(tb));
            continue;
        }
        if (tag == QLatin1String("h1") || tag == QLatin1String("h2") || tag == QLatin1String("h3") ||
            tag == QLatin1String("h4") || tag == QLatin1String("h5") || tag == QLatin1String("h6")) {
            SemBlock b;
            b.kind = SemBlock::Heading;
            b.level = qBound(1, tag[1].digitValue(), 6);
            b.align = parseTextAlign(c->attr(QStringLiteral("style")));
            collectInlineRuns(c, InlineState{}, b.runs);
            stripTrailingLineBreak(b.runs);
            out.push_back(std::move(b));
            continue;
        }
        if (tag == QLatin1String("blockquote")) {
            QVector<SemBlock> inner;
            extractBlocks(c, inner, false);
            if (inner.isEmpty()) {
                SemBlock b;
                b.kind = SemBlock::Blockquote;
                out.push_back(b);
            } else {
                for (auto& ib : inner) {
                    if (ib.kind == SemBlock::Paragraph) ib.kind = SemBlock::Blockquote;
                    out.push_back(std::move(ib));
                }
            }
            continue;
        }
        if (tag == QLatin1String("pre")) {
            SemBlock b;
            b.kind = SemBlock::CodeBlock;
            InlineState cs; cs.code = true;
            QString t = c->plainText();
            t.replace(QLatin1Char('\n'), QChar(0x2028));
            b.runs.push_back({t, cs, false, QString(), 0.0});
            out.push_back(std::move(b));
            continue;
        }
        if (tag != QLatin1String("p")) {
            const bool hasChildBlocks = std::any_of(c->children.begin(), c->children.end(), isBlockElement);
            if (hasChildBlocks) {
                extractBlocks(c, out, false);
                continue;
            }
        }
        // <p>
        QVector<InlineRun> runs;
        collectInlineRuns(c, InlineState{}, runs);
        emitParagraphOrMarkdownChecklist(runs, parseTextAlign(c->attr(QStringLiteral("style"))), out);
    }
    flushPending();
}

// ============================================================================
// Apply SemBlock list into QTextDocument / QTextCursor
// ============================================================================

QTextCharFormat charFormatForRun(const InlineState& st, const SemanticHtmlLoadOptions& opts, int headingLevel, bool doneChecklist) {
    QTextCharFormat cf;
    if (!opts.defaultFontFamily.isEmpty()) cf.setFontFamilies({opts.defaultFontFamily});
    double pt = (opts.defaultFontPt > 0.0) ? opts.defaultFontPt : 12.0;
    if (headingLevel == 1) {
        pt = pt * 1.6;
        cf.setFontWeight(QFont::Bold);
    } else if (headingLevel == 2) {
        pt = pt * 1.35;
        cf.setFontWeight(QFont::Bold);
    } else if (headingLevel == 3) {
        pt = pt * 1.15;
        cf.setFontWeight(QFont::Bold);
    } else if (headingLevel == 4) {
        pt = pt * 1.08;
        cf.setFontWeight(QFont::Bold);
    } else if (headingLevel == 5) {
        pt = pt * 1.02;
        cf.setFontWeight(QFont::Bold);
    } else if (headingLevel >= 6) {
        pt = pt * 0.96;
        cf.setFontWeight(QFont::Bold);
    }
    cf.setFontPointSize(pt);
    if (st.bold) cf.setFontWeight(QFont::Bold);
    if (st.italic) cf.setFontItalic(true);
    if (st.underline) cf.setFontUnderline(true);
    if (st.strike || doneChecklist) cf.setFontStrikeOut(true);
    if (st.code) {
        cf.setFontFamilies({QStringLiteral("DejaVu Sans Mono"), QStringLiteral("Liberation Mono"), QStringLiteral("monospace")});
    }
    if (st.super) cf.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
    else if (st.sub) cf.setVerticalAlignment(QTextCharFormat::AlignSubScript);
    if (!st.href.isEmpty()) {
        cf.setAnchor(true);
        cf.setAnchorHref(st.href);
        cf.setFontUnderline(true);
    }
    if (doneChecklist) {
        cf.setForeground(dimmedChecklistColor(opts.textColor, opts.pageBg));
    } else if (!st.color.isEmpty()) {
        QColor col(st.color);
        if (col.isValid()) cf.setForeground(col);
    }
    return cf;
}

void writeBlocksIntoCursor(QTextCursor& cursor,
                           const QVector<SemBlock>& blocks,
                           const SemanticHtmlLoadOptions& opts,
                           bool replaceFirstBlock) {
    QVector<QTextList*> listStack; // depth -> QTextList* for regular lists
    QVector<bool> listOrderedStack;

    auto resetLists = [&]() {
        listStack.clear();
        listOrderedStack.clear();
    };

    bool first = replaceFirstBlock;
    for (const SemBlock& b : blocks) {
        if (b.kind == SemBlock::Table) {
            resetLists();
            int maxCols = 0;
            for (const auto& row : b.rows) {
                int cols = 0;
                for (const auto& cell : row) cols += cell.colSpan;
                maxCols = qMax(maxCols, cols);
            }
            if (b.rows.isEmpty() || maxCols <= 0) continue;
            QTextTableFormat tf;
            tf.setBorder(1.0);
            tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
            tf.setCellPadding(4.0);
            tf.setCellSpacing(0.0);
            tf.setWidth(QTextLength(QTextLength::PercentageLength, 100.0));
            QTextTable* tbl = cursor.insertTable(b.rows.size(), maxCols, tf);
            for (int r = 0; r < b.rows.size(); ++r) {
                int cIdx = 0;
                for (const auto& cell : b.rows[r]) {
                    if (cIdx >= maxCols) break;
                    if (cell.rowSpan > 1 || cell.colSpan > 1) {
                        tbl->mergeCells(r, cIdx, qMin(cell.rowSpan, b.rows.size() - r),
                                        qMin(cell.colSpan, maxCols - cIdx));
                    }
                    QTextTableCell tc = tbl->cellAt(r, cIdx);
                    QTextCursor cc = tc.firstCursorPosition();
                    writeBlocksIntoCursor(cc, cell.blocks, opts, true);
                    if (cell.header) {
                        QTextTableCellFormat tcf = tc.format().toTableCellFormat();
                        tcf.setProperty(PropTableHeader, true);
                        tc.setFormat(tcf);
                        QTextCursor hc = tc.firstCursorPosition();
                        hc.setPosition(tc.lastPosition(), QTextCursor::KeepAnchor);
                        QTextCharFormat hcf;
                        hcf.setFontWeight(QFont::Bold);
                        hc.mergeCharFormat(hcf);
                    }
                    cIdx += cell.colSpan;
                }
            }
            cursor.setPosition(tbl->lastPosition() + 1);
            first = true;
            continue;
        }

        if (!first) {
            cursor.insertBlock();
        }
        first = false;

        if (b.kind != SemBlock::ListItem) {
            resetLists();
        }

        QTextBlockFormat bf;
        bf.setAlignment(b.align);
        QTextCharFormat bcf = charFormatForRun(InlineState{}, opts,
                                               (b.kind == SemBlock::Heading) ? b.level : 0,
                                               (b.kind == SemBlock::ChecklistItem) ? b.checked : false);

        if (b.kind == SemBlock::Heading) {
            bf.setHeadingLevel(b.level);
            bf.setTopMargin(b.level == 1 ? 6.0 : 12.0);
            bf.setBottomMargin(b.level == 1 ? 8.0 : 4.0);
            cursor.setBlockFormat(bf);
            cursor.setBlockCharFormat(bcf);
        } else if (b.kind == SemBlock::ChecklistItem) {
            bf = makeChecklistBlockFormat(bf, b.checked, b.level, b.ledgerId, b.ledgerKind);
            cursor.setBlockFormat(bf);
            cursor.setBlockCharFormat(bcf);
        } else if (b.kind == SemBlock::ListItem) {
            const int d = qMax(0, b.level);
            if (d < listStack.size() && listOrderedStack[d] != b.ordered) {
                listStack.resize(d);
                listOrderedStack.resize(d);
            }
            if (d >= listStack.size()) {
                QTextListFormat lf;
                lf.setStyle(b.ordered ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc);
                lf.setIndent(d + 1);
                QTextList* list = cursor.createList(lf);
                while (listStack.size() <= d) {
                    listStack.push_back(list);
                    listOrderedStack.push_back(b.ordered);
                }
            } else {
                listStack.resize(d + 1);
                listOrderedStack.resize(d + 1);
                listStack[d]->add(cursor.block());
            }
            cursor.setBlockCharFormat(bcf);
        } else if (b.kind == SemBlock::Blockquote) {
            bf.setProperty(PropBlockquote, true);
            bf.setLeftMargin(24.0);
            bf.setTopMargin(4.0);
            bf.setBottomMargin(4.0);
            cursor.setBlockFormat(bf);
            cursor.setBlockCharFormat(bcf);
        } else if (b.kind == SemBlock::CodeBlock) {
            bf.setProperty(PropCodeBlock, true);
            bf.setLeftMargin(12.0);
            bf.setTopMargin(6.0);
            bf.setBottomMargin(6.0);
            bcf.setFontFamilies({QStringLiteral("DejaVu Sans Mono"), QStringLiteral("Liberation Mono"), QStringLiteral("monospace")});
            cursor.setBlockFormat(bf);
            cursor.setBlockCharFormat(bcf);
        } else if (b.kind == SemBlock::HorizontalRule) {
            bf.setProperty(PropHr, true);
            bf.setTopMargin(8.0);
            bf.setBottomMargin(8.0);
            cursor.setBlockFormat(bf);
            cursor.setBlockCharFormat(bcf);
        } else if (b.kind == SemBlock::PageBreak) {
            bf.setProperty(PropPageBreak, true);
            bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
            cursor.setBlockFormat(bf);
            cursor.setBlockCharFormat(bcf);
        } else {
            bf.setTopMargin(3.0);
            bf.setBottomMargin(4.0);
            cursor.setBlockFormat(bf);
            cursor.setBlockCharFormat(bcf);
        }

        const int hLevel = (b.kind == SemBlock::Heading) ? b.level : 0;
        const bool doneCl = (b.kind == SemBlock::ChecklistItem && b.checked);
        for (const auto& run : b.runs) {
            if (run.isImage) {
                QTextImageFormat imf;
                imf.setName(run.imgSrc);
                if (run.imgWidth > 0.0) imf.setWidth(run.imgWidth);
                if (!run.state.href.isEmpty()) {
                    imf.setAnchor(true);
                    imf.setAnchorHref(run.state.href);
                }
                cursor.insertImage(imf);
            } else if (!run.text.isEmpty()) {
                cursor.insertText(run.text, charFormatForRun(run.state, opts, hLevel, doneCl));
            }
        }
    }
}

// ============================================================================
// Clean Semantic HTML Writer
// ============================================================================

QString serializeInlineRuns(const QTextBlock& block, bool isHeading, bool isDoneChecklist) {
    QString out;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment frag = it.fragment();
        if (!frag.isValid()) continue;
        const QTextCharFormat cf = frag.charFormat();

        if (cf.isImageFormat()) {
            const QTextImageFormat imf = cf.toImageFormat();
            QString imgTag = QStringLiteral("<img src=\"") + attrEscape(imf.name()) + QLatin1Char('"');
            if (imf.width() > 0.0) {
                imgTag += QStringLiteral(" width=\"") + QString::number(static_cast<int>(imf.width())) + QLatin1Char('"');
            }
            imgTag += QLatin1Char('>');
            if (imf.isAnchor() && !imf.anchorHref().isEmpty()) {
                imgTag = QStringLiteral("<a href=\"") + attrEscape(imf.anchorHref()) + QStringLiteral("\">") + imgTag + QStringLiteral("</a>");
            }
            out += imgTag;
            continue;
        }

        QString txt = frag.text();
        txt.remove(QChar(0x200B));
        txt.remove(QChar::ObjectReplacementCharacter);
        if (txt.isEmpty()) continue;

        QString escaped = htmlEscape(txt);

        const bool bold = !isHeading && (cf.fontWeight() >= QFont::Bold || cf.font().bold());
        const bool italic = cf.fontItalic();
        const bool underline = cf.fontUnderline() && !cf.isAnchor();
        const bool strike = cf.fontStrikeOut() && !isDoneChecklist;
        const bool isCode = cf.fontFixedPitch() ||
                            cf.fontFamilies().toStringList().join(QLatin1Char(',')).contains(QStringLiteral("Mono"), Qt::CaseInsensitive);
        const bool isSup = cf.verticalAlignment() == QTextCharFormat::AlignSuperScript;
        const bool isSub = cf.verticalAlignment() == QTextCharFormat::AlignSubScript;
        const QString href = cf.isAnchor() ? cf.anchorHref() : QString();

        if (isCode) escaped = QStringLiteral("<code>") + escaped + QStringLiteral("</code>");
        if (strike) escaped = QStringLiteral("<s>") + escaped + QStringLiteral("</s>");
        if (underline) escaped = QStringLiteral("<u>") + escaped + QStringLiteral("</u>");
        if (italic) escaped = QStringLiteral("<em>") + escaped + QStringLiteral("</em>");
        if (bold) escaped = QStringLiteral("<strong>") + escaped + QStringLiteral("</strong>");
        if (isSup) escaped = QStringLiteral("<sup>") + escaped + QStringLiteral("</sup>");
        if (isSub) escaped = QStringLiteral("<sub>") + escaped + QStringLiteral("</sub>");
        if (!href.isEmpty()) {
            escaped = QStringLiteral("<a href=\"") + attrEscape(href) + QStringLiteral("\">") + escaped + QStringLiteral("</a>");
        }
        out += escaped;
    }
    while (out.endsWith(QStringLiteral("<br>"))) {
        out.chop(4);
    }
    out.replace(QStringLiteral("</strong><strong>"), QString());
    out.replace(QStringLiteral("</em><em>"), QString());
    out.replace(QStringLiteral("</u><u>"), QString());
    out.replace(QStringLiteral("</s><s>"), QString());
    out.replace(QStringLiteral("</code><code>"), QString());
    return out;
}

QString serializeFrame(const QTextFrame* frame);

QString serializeTable(const QTextTable* tbl) {
    QString out = QStringLiteral("<table><tbody>");
    for (int r = 0; r < tbl->rows(); ++r) {
        out += QStringLiteral("<tr>");
        for (int c = 0; c < tbl->columns(); ++c) {
            const QTextTableCell cell = tbl->cellAt(r, c);
            if (cell.row() != r || cell.column() != c) continue;
            const bool isHdr = cell.format().property(PropTableHeader).toBool();
            out += isHdr ? QStringLiteral("<th") : QStringLiteral("<td");
            if (cell.columnSpan() > 1) out += QStringLiteral(" colspan=\"") + QString::number(cell.columnSpan()) + QLatin1Char('"');
            if (cell.rowSpan() > 1) out += QStringLiteral(" rowspan=\"") + QString::number(cell.rowSpan()) + QLatin1Char('"');
            out += QLatin1Char('>');

            QString cellHtml;
            int blockCount = 0;
            for (auto it = cell.begin(); !it.atEnd(); ++it) {
                const QTextBlock b = it.currentBlock();
                if (!b.isValid()) continue;
                ++blockCount;
            }
            bool handledSingle = false;
            if (blockCount == 1) {
                const QTextBlock b = cell.begin().currentBlock();
                if (b.isValid() && !isChecklistBlock(b) && !b.textList()) {
                    cellHtml = serializeInlineRuns(b, false, false);
                    handledSingle = true;
                }
            }
            if (!handledSingle && blockCount > 0) {
                for (auto it = cell.begin(); !it.atEnd(); ++it) {
                    const QTextBlock b = it.currentBlock();
                    if (!b.isValid()) continue;
                    cellHtml += QStringLiteral("<p>") + serializeInlineRuns(b, false, false) + QStringLiteral("</p>");
                }
            }
            out += cellHtml + (isHdr ? QStringLiteral("</th>") : QStringLiteral("</td>"));
        }
        out += QStringLiteral("</tr>");
    }
    out += QStringLiteral("</tbody></table>");
    return out;
}

QString serializeFrame(const QTextFrame* frame) {
    if (!frame) return QString();
    QString out;

    int clDepth = -1; // -1 = not in checklist; 0+ = open nested <ul class="checklist"> depth
    bool clLiOpen = false;

    auto closeChecklistTo = [&](int targetDepth) {
        // targetDepth = -1 closes everything
        while (clDepth > targetDepth) {
            if (clLiOpen) {
                out += QStringLiteral("</li>");
                clLiOpen = false;
            }
            out += QStringLiteral("</ul>");
            --clDepth;
            // After closing a nested <ul>, its parent <li> is still open
            if (clDepth >= 0) clLiOpen = true;
        }
    };

    bool activeListOpen = false;
    bool activeListOrdered = false;

    auto closeRegularList = [&]() {
        if (activeListOpen) {
            out += activeListOrdered ? QStringLiteral("</ol>") : QStringLiteral("</ul>");
            activeListOpen = false;
        }
    };

    for (auto it = frame->begin(); !it.atEnd(); ++it) {
        if (QTextFrame* childFrame = it.currentFrame()) {
            closeChecklistTo(-1);
            closeRegularList();
            if (auto* tbl = qobject_cast<QTextTable*>(childFrame)) {
                out += serializeTable(tbl);
            } else {
                out += serializeFrame(childFrame);
            }
            continue;
        }

        const QTextBlock b = it.currentBlock();
        if (!b.isValid()) continue;

        if (isChecklistBlock(b)) {
            closeRegularList();
            const int d = checklistDepth(b);
            if (clDepth < 0) {
                out += QStringLiteral("<ul class=\"checklist\">");
                clDepth = 0;
                clLiOpen = false;
            }
            if (d > clDepth) {
                // Open nested checklist(s) inside the currently open <li>
                const int capped = qMin(d, clDepth + 1);
                while (clDepth < capped) {
                    if (!clLiOpen) {
                        out += QStringLiteral("<li class=\"task\"><input type=\"checkbox\" contenteditable=\"false\"><span><br></span>");
                        clLiOpen = true;
                    }
                    out += QStringLiteral("<ul class=\"checklist\">");
                    ++clDepth;
                    clLiOpen = false;
                }
            } else if (d < clDepth) {
                closeChecklistTo(d);
                if (clLiOpen) {
                    out += QStringLiteral("</li>");
                    clLiOpen = false;
                }
            } else if (clLiOpen) {
                out += QStringLiteral("</li>");
                clLiOpen = false;
            }

            const bool done = isChecklistDone(b);
            const QString lid = checklistLedgerId(b);
            const QString lkind = checklistLedgerKind(b);
            QString inner = serializeInlineRuns(b, false, done);
            if (inner.isEmpty()) inner = QStringLiteral("<br>");

            out += QStringLiteral("<li class=\"task");
            if (done) out += QStringLiteral(" done");
            out += QStringLiteral("\"><input type=\"checkbox\" contenteditable=\"false\"");
            if (done) out += QStringLiteral(" checked=\"\"");
            if (!lid.isEmpty()) out += QStringLiteral(" data-ledger-id=\"") + attrEscape(lid) + QLatin1Char('"');
            if (!lkind.isEmpty()) out += QStringLiteral(" data-ledger-kind=\"") + attrEscape(lkind) + QLatin1Char('"');
            out += QStringLiteral("><span>") + inner + QStringLiteral("</span>");
            clLiOpen = true;
            continue;
        }

        closeChecklistTo(-1);

        if (QTextList* list = b.textList()) {
            const auto style = list->format().style();
            const bool ordered = (style == QTextListFormat::ListDecimal ||
                                  style == QTextListFormat::ListLowerAlpha ||
                                  style == QTextListFormat::ListUpperAlpha ||
                                  style == QTextListFormat::ListLowerRoman ||
                                  style == QTextListFormat::ListUpperRoman);
            if (!activeListOpen || ordered != activeListOrdered) {
                closeRegularList();
                out += ordered ? QStringLiteral("<ol>") : QStringLiteral("<ul>");
                activeListOpen = true;
                activeListOrdered = ordered;
            }
            out += QStringLiteral("<li>") + serializeInlineRuns(b, false, false) + QStringLiteral("</li>");
            continue;
        }

        closeRegularList();

        const QTextBlockFormat bf = b.blockFormat();
        if (bf.property(PropHr).toBool()) {
            out += QStringLiteral("<hr>");
            continue;
        }
        if (bf.property(PropPageBreak).toBool()) {
            out += QStringLiteral("<div class=\"page-break\"></div>");
            continue;
        }
        if (bf.property(PropCodeBlock).toBool()) {
            out += QStringLiteral("<pre><code>") + htmlEscape(b.text()).replace(QStringLiteral("<br>"), QStringLiteral("\n")) + QStringLiteral("</code></pre>");
            continue;
        }

        const int hLevel = bf.headingLevel();
        if (hLevel >= 1 && hLevel <= 6) {
            const QString inner = serializeInlineRuns(b, true, false);
            out += QStringLiteral("<h%1>").arg(hLevel) + inner + QStringLiteral("</h%1>").arg(hLevel);
            continue;
        }
        if (bf.property(PropBlockquote).toBool()) {
            out += QStringLiteral("<blockquote><p>") + serializeInlineRuns(b, false, false) + QStringLiteral("</p></blockquote>");
            continue;
        }

        const QString inner = serializeInlineRuns(b, false, false);
        out += QStringLiteral("<p>") + inner + QStringLiteral("</p>");
    }

    closeChecklistTo(-1);
    closeRegularList();
    return out;
}

} // namespace

void loadSemanticHtml(QTextDocument* doc,
                      const QString& html,
                      const SemanticHtmlLoadOptions& opts) {
    if (!doc) return;
    const NodePtr root = parseHtmlDom(html);
    QVector<SemBlock> blocks;
    extractBlocks(root, blocks, true);

    const bool prevUndo = doc->isUndoRedoEnabled();
    doc->setUndoRedoEnabled(false);
    doc->clear();
    static const QRegularExpression titleRe(QStringLiteral("<title[^>]*>([\\s\\S]*?)</title>"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto tm = titleRe.match(html);
    if (tm.hasMatch()) {
        doc->setMetaInformation(QTextDocument::DocumentTitle, decodeHtmlEntities(tm.captured(1)).trimmed());
    }

    if (!blocks.isEmpty()) {
        QTextCursor c(doc);
        writeBlocksIntoCursor(c, blocks, opts, true);
    }

    doc->setUndoRedoEnabled(prevUndo);
    doc->setModified(false);
}

void insertSemanticHtml(QTextCursor& cursor,
                        const QString& html,
                        const SemanticHtmlLoadOptions& opts) {
    const NodePtr root = parseHtmlDom(html);
    QVector<SemBlock> blocks;
    extractBlocks(root, blocks, false);
    if (blocks.isEmpty()) return;

    cursor.beginEditBlock();
    if (cursor.hasSelection()) cursor.removeSelectedText();

    const bool inChecklist = isChecklistBlock(cursor.block());
    const bool allChecklist = std::all_of(blocks.begin(), blocks.end(), [](const SemBlock& b) {
        return b.kind == SemBlock::ChecklistItem;
    });

    if (inChecklist && allChecklist) {
        // Insert pasted checklist items as sibling items after the current item
        const int baseDepth = checklistDepth(cursor.block());
        cursor.movePosition(QTextCursor::EndOfBlock);
        QVector<SemBlock> shifted = blocks;
        for (auto& b : shifted) b.level += baseDepth;
        writeBlocksIntoCursor(cursor, shifted, opts, false);
    } else if (blocks.size() == 1 && blocks[0].kind == SemBlock::Paragraph && !inChecklist) {
        // Inline paste into current paragraph
        for (const auto& run : blocks[0].runs) {
            if (run.isImage) {
                QTextImageFormat imf;
                imf.setName(run.imgSrc);
                if (run.imgWidth > 0.0) imf.setWidth(run.imgWidth);
                if (!run.state.href.isEmpty()) {
                    imf.setAnchor(true);
                    imf.setAnchorHref(run.state.href);
                }
                cursor.insertImage(imf);
            } else if (!run.text.isEmpty()) {
                cursor.insertText(run.text, charFormatForRun(run.state, opts, 0, false));
            }
        }
    } else {
        const bool curEmpty = cursor.block().text().isEmpty() && !inChecklist;
        writeBlocksIntoCursor(cursor, blocks, opts, curEmpty);
    }

    cursor.endEditBlock();
}

QString plainTextChecklistToHtml(const QString& plainText) {
    const QStringList lines = plainText.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    bool any = false;
    for (const QString& l : lines) {
        bool done = false;
        int plen = 0;
        if (matchMarkdownChecklistLine(l, done, plen)) {
            any = true;
            break;
        }
    }
    if (!any) return QString();

    QString out;
    bool inUl = false;
    for (const QString& l : lines) {
        bool done = false;
        int plen = 0;
        if (matchMarkdownChecklistLine(l, done, plen)) {
            if (!inUl) {
                out += QStringLiteral("<ul class=\"checklist\">");
                inUl = true;
            }
            const QString body = htmlEscape(l.mid(plen));
            out += QStringLiteral("<li class=\"task");
            if (done) out += QStringLiteral(" done");
            out += QStringLiteral("\"><input type=\"checkbox\" contenteditable=\"false\"");
            if (done) out += QStringLiteral(" checked=\"\"");
            out += QStringLiteral("><span>") + (body.isEmpty() ? QStringLiteral("<br>") : body) + QStringLiteral("</span></li>");
        } else {
            if (inUl) {
                out += QStringLiteral("</ul>");
                inUl = false;
            }
            if (!l.trimmed().isEmpty()) {
                out += QStringLiteral("<p>") + htmlEscape(l) + QStringLiteral("</p>");
            }
        }
    }
    if (inUl) out += QStringLiteral("</ul>");
    return out;
}

QString toSemanticHtml(const QTextDocument* doc) {
    if (!doc) return QString();
    return serializeFrame(doc->rootFrame());
}

QString selectionToSemanticHtml(const QTextCursor& cursor) {
    if (!cursor.hasSelection()) return QString();
    QTextDocument temp;
    QTextCursor tc(&temp);
    // Copy through a document fragment: it carries lists and custom block properties
    // (checklists, ledger ids) and maps list objects into the new document. Copying a
    // list block's QTextBlockFormat directly crashes, because its list object index
    // points into the source document.
    tc.insertFragment(QTextDocumentFragment(cursor));
    // Drop the empty block insertFragment leaves after a selection that ends at a block boundary.
    if (cursor.selectionEnd() > cursor.selectionStart()) {
        QTextBlock last = temp.lastBlock();
        if (last.blockNumber() > 0 && last.text().isEmpty() && !last.textList() &&
            cursor.document()->findBlock(cursor.selectionEnd()).position() == cursor.selectionEnd()) {
            // keep the previous block's content; remove only the trailing empty block
            QTextCursor d2(&temp);
            d2.setPosition(last.position() - 1);
            d2.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
            d2.removeSelectedText();
        }
    }
    return toSemanticHtml(&temp);
}

} // namespace katsuji
