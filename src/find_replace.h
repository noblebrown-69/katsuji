#pragma once

#include <QString>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTextDocument;
class QTextEdit;

namespace katsuji {

// Single-pass Replace All operating directly on QTextDocument inside a single
// undo edit block, returning the exact replacement count.
int replaceAllSinglePass(QTextDocument* doc,
                         const QString& needle,
                         const QString& replacement,
                         bool caseSensitive = false,
                         bool wholeWords = false);

class FindReplaceBar : public QWidget {
    Q_OBJECT
public:
    explicit FindReplaceBar(QTextEdit* editor, QWidget* parent = nullptr);
    void focusFind(const QString& initialQuery = QString());

private:
    void findNext(bool backwards = false);
    void replaceCurrent();
    void replaceAll();

    QTextEdit* editor_ = nullptr;
    QLineEdit* findEdit_ = nullptr;
    QLineEdit* replaceEdit_ = nullptr;
    QCheckBox* caseCheck_ = nullptr;
    QCheckBox* wholeWordCheck_ = nullptr;
    QLabel* statusLabel_ = nullptr;
};

} // namespace katsuji
