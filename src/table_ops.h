#pragma once

#include <QColor>
#include <QDialog>

class QCheckBox;
class QDoubleSpinBox;
class QSpinBox;
class QTextCursor;
class QTextTable;

namespace katsuji {

struct TableSpec {
    int rows = 3;
    int cols = 3;
    double borderWidth = 0.8;
    bool headerShading = true;
    QColor borderColor = QColor(QStringLiteral("#8a8175"));
    QColor headerBg = QColor(QStringLiteral("#eee8dc"));
};

class InsertTableDialog : public QDialog {
    Q_OBJECT
public:
    explicit InsertTableDialog(QWidget* parent = nullptr);
    TableSpec resultSpec() const;

private:
    QSpinBox* rowsSpin_ = nullptr;
    QSpinBox* colsSpin_ = nullptr;
    QDoubleSpinBox* borderSpin_ = nullptr;
    QCheckBox* headerCheck_ = nullptr;
};

namespace table_ops {

QTextTable* insertTable(QTextCursor& cursor, const TableSpec& spec);
bool addRowBelow(QTextCursor& cursor);
bool addColumnRight(QTextCursor& cursor);
bool deleteCurrentRow(QTextCursor& cursor);
bool deleteCurrentColumn(QTextCursor& cursor);
bool mergeSelectedCells(QTextCursor& cursor);
bool setCellShading(QTextCursor& cursor, const QColor& color);
bool setTableBorder(QTextCursor& cursor, double widthPt, const QColor& color);

} // namespace table_ops

} // namespace katsuji
