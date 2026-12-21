#include "find_replace.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShortcut>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>

namespace katsuji {

int replaceAllSinglePass(QTextDocument* doc,
                         const QString& needle,
                         const QString& replacement,
                         bool caseSensitive,
                         bool wholeWords) {
    if (!doc || needle.isEmpty()) return 0;

    QTextDocument::FindFlags flags;
    if (caseSensitive) flags |= QTextDocument::FindCaseSensitively;
    if (wholeWords) flags |= QTextDocument::FindWholeWords;

    int count = 0;
    QTextCursor editCursor(doc);
    editCursor.beginEditBlock();

    int searchPos = 0;
    while (true) {
        QTextCursor match = doc->find(needle, searchPos, flags);
        if (match.isNull()) break;
        const int matchStart = match.selectionStart();
        match.insertText(replacement);
        searchPos = matchStart + replacement.size();
        ++count;
    }

    editCursor.endEditBlock();
    return count;
}

FindReplaceBar::FindReplaceBar(QTextEdit* editor, QWidget* parent)
    : QWidget(parent), editor_(editor) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(8, 4, 8, 4);
    row->setSpacing(6);

    findEdit_ = new QLineEdit(this);
    findEdit_->setPlaceholderText(QStringLiteral("Find..."));
    findEdit_->setMinimumWidth(180);
    row->addWidget(findEdit_);

    replaceEdit_ = new QLineEdit(this);
    replaceEdit_->setPlaceholderText(QStringLiteral("Replace with..."));
    replaceEdit_->setMinimumWidth(160);
    row->addWidget(replaceEdit_);

    auto* prevBtn = new QPushButton(QStringLiteral("Prev"), this);
    auto* nextBtn = new QPushButton(QStringLiteral("Next"), this);
    auto* replaceBtn = new QPushButton(QStringLiteral("Replace"), this);
    auto* replaceAllBtn = new QPushButton(QStringLiteral("Replace All"), this);

    row->addWidget(prevBtn);
    row->addWidget(nextBtn);
    row->addWidget(replaceBtn);
    row->addWidget(replaceAllBtn);

    caseCheck_ = new QCheckBox(QStringLiteral("Case"), this);
    wholeWordCheck_ = new QCheckBox(QStringLiteral("Whole word"), this);
    row->addWidget(caseCheck_);
    row->addWidget(wholeWordCheck_);

    statusLabel_ = new QLabel(this);
    row->addWidget(statusLabel_, 1);

    auto* closeBtn = new QPushButton(QStringLiteral("×"), this);
    closeBtn->setFixedWidth(28);
    row->addWidget(closeBtn);

    connect(findEdit_, &QLineEdit::returnPressed, this, [this]() { findNext(false); });
    connect(prevBtn, &QPushButton::clicked, this, [this]() { findNext(true); });
    connect(nextBtn, &QPushButton::clicked, this, [this]() { findNext(false); });
    connect(replaceBtn, &QPushButton::clicked, this, &FindReplaceBar::replaceCurrent);
    connect(replaceAllBtn, &QPushButton::clicked, this, &FindReplaceBar::replaceAll);
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::hide);

    auto* esc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(esc, &QShortcut::activated, this, &QWidget::hide);
}

void FindReplaceBar::focusFind(const QString& initialQuery) {
    if (!initialQuery.isEmpty()) {
        findEdit_->setText(initialQuery);
    }
    show();
    findEdit_->setFocus();
    findEdit_->selectAll();
}

void FindReplaceBar::findNext(bool backwards) {
    if (!editor_) return;
    const QString query = findEdit_->text();
    if (query.isEmpty()) {
        statusLabel_->clear();
        return;
    }

    QTextDocument::FindFlags flags;
    if (backwards) flags |= QTextDocument::FindBackward;
    if (caseCheck_->isChecked()) flags |= QTextDocument::FindCaseSensitively;
    if (wholeWordCheck_->isChecked()) flags |= QTextDocument::FindWholeWords;

    if (!editor_->find(query, flags)) {
        // Wrap around
        QTextCursor c = editor_->textCursor();
        c.movePosition(backwards ? QTextCursor::End : QTextCursor::Start);
        editor_->setTextCursor(c);
        if (!editor_->find(query, flags)) {
            statusLabel_->setText(QStringLiteral("No matches"));
            return;
        }
        statusLabel_->setText(QStringLiteral("Wrapped"));
    } else {
        statusLabel_->clear();
    }
}

void FindReplaceBar::replaceCurrent() {
    if (!editor_) return;
    const QString query = findEdit_->text();
    if (query.isEmpty()) return;

    QTextCursor c = editor_->textCursor();
    const Qt::CaseSensitivity cs = caseCheck_->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (c.hasSelection() && c.selectedText().compare(query, cs) == 0) {
        c.insertText(replaceEdit_->text());
        editor_->setTextCursor(c);
    }
    findNext(false);
}

void FindReplaceBar::replaceAll() {
    if (!editor_) return;
    const int n = replaceAllSinglePass(editor_->document(),
                                       findEdit_->text(),
                                       replaceEdit_->text(),
                                       caseCheck_->isChecked(),
                                       wholeWordCheck_->isChecked());
    statusLabel_->setText(QStringLiteral("Replaced %1").arg(n));
}

} // namespace katsuji
