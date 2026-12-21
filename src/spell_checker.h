#pragma once

#include "style_manager.h"

#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

class QTextDocument;
struct Hunhandle;

namespace katsuji {

struct MisspelledSpan {
    int start = 0;
    int length = 0;
    QString word;
};

class SpellChecker {
public:
    SpellChecker() = default;
    ~SpellChecker();

    SpellChecker(const SpellChecker&) = delete;
    SpellChecker& operator=(const SpellChecker&) = delete;

    // Locate en_US.{aff,dic} (checking KATSUJI_DICT_DIR, bundled AppImage share,
    // portable dicts/, and system hunspell dirs) and load userDictPath if present.
    bool initialize(const QString& userDictPath, const QString& preferredDictDir = QString());

    bool isReady() const { return handle_ != nullptr; }
    QString loadedDictDir() const { return loadedDictDir_; }

    bool checkWord(const QString& word) const;
    QStringList suggest(const QString& word, int maxSuggestions = 6) const;
    bool addWord(const QString& word);
    void ignoreWord(const QString& word);

    // Non-destructively locate misspelled word spans across doc.
    // Skips Code-styled blocks, URLs, numbers, and the word currently under caretPos.
    QVector<MisspelledSpan> findMisspellings(const QTextDocument* doc,
                                             const StyleManager& styles,
                                             int caretPos = -1) const;

private:
    void loadUserDictionary();
    static QString normalizeWord(const QString& raw);

    Hunhandle* handle_ = nullptr;
    QString loadedDictDir_;
    QString userDictPath_;
    QSet<QString> ignoredWords_;
    QSet<QString> userWords_;
};

} // namespace katsuji
