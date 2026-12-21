#include "spell_checker.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextStream>

#include <hunspell/hunspell.h>

namespace katsuji {

SpellChecker::~SpellChecker() {
    if (handle_) {
        Hunspell_destroy(handle_);
        handle_ = nullptr;
    }
}

QString SpellChecker::normalizeWord(const QString& raw) {
    QString w = raw.trimmed();
    w.replace(QChar(0x2019), QLatin1Char('\'')); // curly right apostrophe -> ASCII
    w.replace(QChar(0x2018), QLatin1Char('\''));
    while (w.startsWith(QLatin1Char('\''))) w.remove(0, 1);
    while (w.endsWith(QLatin1Char('\''))) w.chop(1);
    return w;
}

bool SpellChecker::initialize(const QString& userDictPath, const QString& preferredDictDir) {
    if (handle_) {
        Hunspell_destroy(handle_);
        handle_ = nullptr;
    }
    userDictPath_ = userDictPath;
    loadedDictDir_.clear();

    QStringList candidates;
    if (!preferredDictDir.isEmpty()) candidates.append(preferredDictDir);
    const QByteArray envDir = qgetenv("KATSUJI_DICT_DIR");
    if (!envDir.isEmpty()) candidates.append(QString::fromLocal8Bit(envDir));

    const QString appDir = QCoreApplication::applicationDirPath();
    candidates.append(QDir(appDir).filePath(QStringLiteral("../share/katsuji/dicts")));
    candidates.append(QDir(appDir).filePath(QStringLiteral("../share/hunspell")));
    candidates.append(QDir(appDir).filePath(QStringLiteral("dicts")));
    candidates.append(QStringLiteral("/usr/share/hunspell"));
    candidates.append(QStringLiteral("/usr/share/myspell/dicts"));

    for (const QString& dirPath : candidates) {
        const QDir d(dirPath);
        const QString aff = d.filePath(QStringLiteral("en_US.aff"));
        const QString dic = d.filePath(QStringLiteral("en_US.dic"));
        if (QFileInfo::exists(aff) && QFileInfo::exists(dic)) {
            const QByteArray affBytes = QFile::encodeName(aff);
            const QByteArray dicBytes = QFile::encodeName(dic);
            handle_ = Hunspell_create(affBytes.constData(), dicBytes.constData());
            if (handle_) {
                loadedDictDir_ = d.absolutePath();
                loadUserDictionary();
                return true;
            }
        }
    }
    return false;
}

void SpellChecker::loadUserDictionary() {
    userWords_.clear();
    if (userDictPath_.isEmpty() || !handle_) return;
    QFile f(userDictPath_);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString w = normalizeWord(in.readLine());
        if (!w.isEmpty()) {
            userWords_.insert(w);
            const QByteArray utf8 = w.toUtf8();
            Hunspell_add(handle_, utf8.constData());
        }
    }
}

bool SpellChecker::checkWord(const QString& word) const {
    if (!handle_) return true;
    const QString w = normalizeWord(word);
    if (w.size() <= 1) return true;
    if (ignoredWords_.contains(w) || ignoredWords_.contains(w.toLower())) return true;
    if (userWords_.contains(w)) return true;

    // Skip numbers, hex tokens, and short all-caps acronyms (<= 3 chars)
    bool hasLetter = false;
    bool allUpper = true;
    for (QChar ch : w) {
        if (ch.isDigit()) return true;
        if (ch.isLetter()) {
            hasLetter = true;
            if (!ch.isUpper()) allUpper = false;
        }
    }
    if (!hasLetter) return true;
    if (allUpper && w.size() <= 3) return true;

    const QByteArray utf8 = w.toUtf8();
    return Hunspell_spell(handle_, utf8.constData()) != 0;
}

QStringList SpellChecker::suggest(const QString& word, int maxSuggestions) const {
    QStringList out;
    if (!handle_) return out;
    const QString w = normalizeWord(word);
    if (w.isEmpty()) return out;

    char** slist = nullptr;
    const QByteArray utf8 = w.toUtf8();
    const int n = Hunspell_suggest(handle_, &slist, utf8.constData());
    if (n > 0 && slist) {
        const int limit = qMin(n, maxSuggestions);
        for (int i = 0; i < limit; ++i) {
            if (slist[i]) {
                out.append(QString::fromUtf8(slist[i]));
            }
        }
        Hunspell_free_list(handle_, &slist, n);
    }
    return out;
}

bool SpellChecker::addWord(const QString& word) {
    const QString w = normalizeWord(word);
    if (w.isEmpty()) return false;

    userWords_.insert(w);
    if (handle_) {
        const QByteArray utf8 = w.toUtf8();
        Hunspell_add(handle_, utf8.constData());
    }

    if (!userDictPath_.isEmpty()) {
        QFileInfo fi(userDictPath_);
        QDir dir = fi.dir();
        if (!dir.exists()) dir.mkpath(QStringLiteral("."));
        QFile f(userDictPath_);
        if (f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            QTextStream out(&f);
            out << w << QLatin1Char('\n');
            f.flush();
            return true;
        }
        return false;
    }
    return true;
}

void SpellChecker::ignoreWord(const QString& word) {
    const QString w = normalizeWord(word);
    if (!w.isEmpty()) {
        ignoredWords_.insert(w);
    }
}

QVector<MisspelledSpan> SpellChecker::findMisspellings(const QTextDocument* doc,
                                                       const StyleManager& styles,
                                                       int caretPos) const {
    QVector<MisspelledSpan> spans;
    if (!doc || !handle_) return spans;

    static const QRegularExpression urlRe(QStringLiteral(R"((?:https?://|www\.)\S+|\S+@\S+\.\S+)"));
    static const QRegularExpression wordRe(QStringLiteral(R"(\b[\p{L}]+(?:['’][\p{L}]+)*\b)"));

    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        if (styles.styleFromBlock(block) == StyleId::Code) continue;

        const QString text = block.text();
        if (text.isEmpty()) continue;

        // Collect URL / email ranges in this block to skip
        QVector<QPair<int, int>> skipRanges;
        auto urlIt = urlRe.globalMatch(text);
        while (urlIt.hasNext()) {
            const auto m = urlIt.next();
            skipRanges.push_back({static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedEnd())});
        }

        const int blockStart = block.position();
        auto it = wordRe.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            const int localStart = static_cast<int>(m.capturedStart());
            const int localEnd = static_cast<int>(m.capturedEnd());
            const int len = localEnd - localStart;
            if (len <= 1) continue;

            bool insideUrl = false;
            for (const auto& r : skipRanges) {
                if (localStart >= r.first && localEnd <= r.second) {
                    insideUrl = true;
                    break;
                }
            }
            if (insideUrl) continue;

            const int absStart = blockStart + localStart;
            const int absEnd = absStart + len;
            // Don't underline the word currently being typed under the caret
            if (caretPos >= absStart && caretPos <= absEnd) continue;

            const QString w = m.captured();
            if (!checkWord(w)) {
                spans.push_back(MisspelledSpan{absStart, len, w});
            }
        }
    }
    return spans;
}

} // namespace katsuji
