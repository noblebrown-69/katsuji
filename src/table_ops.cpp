#include "table_ops.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QTextCursor>
#include <QTextTable>
#include <QTextTableCell>
#include <QTextTableFormat>
#include <QVBoxLayout>

namespace katsuji {

InsertTableDialog::InsertTableDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Insert Table — Katsuji"));
    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    rowsSpin_ = new QSpinBox(this);
    rowsSpin_->setRange(1, 50);
    rowsSpin_->setValue(3);
    form->addRow(QStringLiteral("Rows:"), rowsSpin_);

    colsSpin_ = new QSpinBox(this);
    colsSpin_->setRange(1, 16);
    colsSpin_->setValue(3);
    form->addRow(QStringLiteral("Columns:"), colsSpin_);

    borderSpin_ = new QDoubleSpinBox(this);
    borderSpin_->setRange(0.0, 4.0);
    borderSpin_->setSingleStep(0.2);
    borderSpin_->setDecimals(1);
    borderSpin_->setSuffix(QStringLiteral(" pt"));
    borderSpin_->setValue(0.8);
    form->addRow(QStringLiteral("Border Width:"), borderSpin_);

    headerCheck_ = new QCheckBox(QStringLiteral("Shade header row"), this);
    headerCheck_->setChecked(true);
    form->addRow(headerCheck_);

    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

TableSpec InsertTableDialog::resultSpec() const {
    TableSpec s;
    s.rows = rowsSpin_->value();
    s.cols = colsSpin_->value();
    s.borderWidth = borderSpin_->value();
    s.headerShading = headerCheck_->isChecked();
    return s;
}

namespace table_ops {

QTextTable* insertTable(QTextCursor& cursor, const TableSpec& spec) {
    QTextTableFormat fmt;
    fmt.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    fmt.setBorder(spec.borderWidth);
    fmt.setBorderBrush(spec.borderColor);
    fmt.setCellPadding(6.0);
    fmt.setCellSpacing(0.0);
    fmt.setWidth(QTextLength(QTextLength::PercentageLength, 100.0));
    fmt.setHeaderRowCount(spec.headerShading ? 1 : 0);

    cursor.beginEditBlock();
    QTextTable* table = cursor.insertTable(qMax(1, spec.rows), qMax(1, spec.cols), fmt);
    if (table && spec.headerShading && table->rows() > 0) {
        QTextTableCellFormat cellFmt;
        cellFmt.setBackground(spec.headerBg);
        for (int c = 0; c < table->columns(); ++c) {
            QTextTableCell cell = table->cellAt(0, c);
            cell.setFormat(cellFmt);
        }
    }
    cursor.endEditBlock();
    return table;
}

bool addRowBelow(QTextCursor& cursor) {
    QTextTable* table = cursor.currentTable();
    if (!table) return false;
    const QTextTableCell cell = table->cellAt(cursor);
    if (!cell.isValid()) return false;
    table->insertRows(cell.row() + 1, 1);
    return true;
}

bool addColumnRight(QTextCursor& cursor) {
    QTextTable* table = cursor.currentTable();
    if (!table) return false;
    const QTextTableCell cell = table->cellAt(cursor);
    if (!cell.isValid()) return false;
    table->insertColumns(cell.column() + 1, 1);
    return true;
}

bool deleteCurrentRow(QTextCursor& cursor) {
    QTextTable* table = cursor.currentTable();
    if (!table || table->rows() <= 1) return false;
    const QTextTableCell cell = table->cellAt(cursor);
    if (!cell.isValid()) return false;
    table->removeRows(cell.row(), 1);
    return true;
}

bool deleteCurrentColumn(QTextCursor& cursor) {
    QTextTable* table = cursor.currentTable();
    if (!table || table->columns() <= 1) return false;
    const QTextTableCell cell = table->cellAt(cursor);
    if (!cell.isValid()) return false;
    table->removeColumns(cell.column(), 1);
    return true;
}

bool mergeSelectedCells(QTextCursor& cursor) {
    QTextTable* table = cursor.currentTable();
    if (!table) return false;
    int firstRow = -1, numRows = 0, firstCol = -1, numCols = 0;
    cursor.selectedTableCells(&firstRow, &numRows, &firstCol, &numCols);
    if (numRows <= 0 || numCols <= 0) return false;
    table->mergeCells(firstRow, firstCol, numRows, numCols);
    return true;
}

bool setCellShading(QTextCursor& cursor, const QColor& color) {
    QTextTable* table = cursor.currentTable();
    if (!table) return false;
    QTextTableCell cell = table->cellAt(cursor);
    if (!cell.isValid()) return false;
    QTextCharFormat fmt = cell.format();
    fmt.setBackground(color);
    cell.setFormat(fmt);
    return true;
}

bool setTableBorder(QTextCursor& cursor, double widthPt, const QColor& color) {
    QTextTable* table = cursor.currentTable();
    if (!table) return false;
    QTextTableFormat fmt = table->format();
    fmt.setBorder(widthPt);
    fmt.setBorderBrush(color);
    table->setFormat(fmt);
    return true;
}

} // namespace table_ops

} // namespace katsuji
