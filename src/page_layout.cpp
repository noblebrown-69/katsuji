#include "page_layout.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMarginsF>
#include <QVBoxLayout>

namespace katsuji {

QString paperPresetName(PaperPreset preset) {
    switch (preset) {
    case PaperPreset::UsLetter: return QStringLiteral("US Letter (8.5 × 11 in)");
    case PaperPreset::A4:       return QStringLiteral("A4 (210 × 297 mm)");
    case PaperPreset::Trade6x9: return QStringLiteral("Trade Book (6 × 9 in)");
    case PaperPreset::Digest5x8:return QStringLiteral("Digest (5 × 8 in)");
    }
    return QStringLiteral("US Letter (8.5 × 11 in)");
}

QSizeF PageLayoutConfig::pageSizePoints() const {
    switch (preset) {
    case PaperPreset::UsLetter: return QSizeF(8.5 * 72.0, 11.0 * 72.0);
    case PaperPreset::A4:       return QSizeF(210.0 / 25.4 * 72.0, 297.0 / 25.4 * 72.0);
    case PaperPreset::Trade6x9: return QSizeF(6.0 * 72.0, 9.0 * 72.0);
    case PaperPreset::Digest5x8:return QSizeF(5.0 * 72.0, 8.0 * 72.0);
    }
    return QSizeF(8.5 * 72.0, 11.0 * 72.0);
}

QSizeF PageLayoutConfig::pageSizePixels(double dpi) const {
    const QSizeF pts = pageSizePoints();
    const double scale = dpi / 72.0;
    return QSizeF(pts.width() * scale, pts.height() * scale);
}

QPageSize PageLayoutConfig::qtPageSize() const {
    switch (preset) {
    case PaperPreset::UsLetter: return QPageSize(QPageSize::Letter);
    case PaperPreset::A4:       return QPageSize(QPageSize::A4);
    case PaperPreset::Trade6x9: return QPageSize(QSizeF(6.0, 9.0), QPageSize::Inch, QStringLiteral("6x9"));
    case PaperPreset::Digest5x8:return QPageSize(QSizeF(5.0, 8.0), QPageSize::Inch, QStringLiteral("5x8"));
    }
    return QPageSize(QPageSize::Letter);
}

QPageLayout PageLayoutConfig::qtPageLayout() const {
    QMarginsF margins(marginLeftIn, marginTopIn, marginRightIn, marginBottomIn);
    return QPageLayout(qtPageSize(), QPageLayout::Portrait, margins, QPageLayout::Inch);
}

QString PageLayoutConfig::expandTemplate(const QString& tpl, int pageNumber, int totalPages) const {
    QString out = tpl;
    out.replace(QStringLiteral("{page}"), QString::number(pageNumber));
    out.replace(QStringLiteral("{pages}"), QString::number(qMax(1, totalPages)));
    out.replace(QStringLiteral("{title}"), documentTitle);
    return out;
}

PageSetupDialog::PageSetupDialog(const PageLayoutConfig& current, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Page Setup — Katsuji"));
    resize(380, 320);

    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    presetCombo_ = new QComboBox(this);
    presetCombo_->addItem(paperPresetName(PaperPreset::UsLetter), static_cast<int>(PaperPreset::UsLetter));
    presetCombo_->addItem(paperPresetName(PaperPreset::A4), static_cast<int>(PaperPreset::A4));
    presetCombo_->addItem(paperPresetName(PaperPreset::Trade6x9), static_cast<int>(PaperPreset::Trade6x9));
    presetCombo_->addItem(paperPresetName(PaperPreset::Digest5x8), static_cast<int>(PaperPreset::Digest5x8));
    presetCombo_->setCurrentIndex(presetCombo_->findData(static_cast<int>(current.preset)));
    form->addRow(QStringLiteral("Paper Size:"), presetCombo_);

    auto makeMarginSpin = [this](double val) {
        auto* s = new QDoubleSpinBox(this);
        s->setRange(0.25, 3.0);
        s->setSingleStep(0.125);
        s->setDecimals(2);
        s->setSuffix(QStringLiteral(" in"));
        s->setValue(val);
        return s;
    };

    topSpin_ = makeMarginSpin(current.marginTopIn);
    bottomSpin_ = makeMarginSpin(current.marginBottomIn);
    leftSpin_ = makeMarginSpin(current.marginLeftIn);
    rightSpin_ = makeMarginSpin(current.marginRightIn);

    form->addRow(QStringLiteral("Top Margin:"), topSpin_);
    form->addRow(QStringLiteral("Bottom Margin:"), bottomSpin_);
    form->addRow(QStringLiteral("Left Margin:"), leftSpin_);
    form->addRow(QStringLiteral("Right Margin:"), rightSpin_);

    titleEdit_ = new QLineEdit(current.documentTitle, this);
    headerEdit_ = new QLineEdit(current.headerTemplate, this);
    headerEdit_->setPlaceholderText(QStringLiteral("e.g. {title}"));
    footerEdit_ = new QLineEdit(current.footerTemplate, this);
    footerEdit_->setPlaceholderText(QStringLiteral("e.g. Page {page} of {pages}"));

    form->addRow(QStringLiteral("Document Title:"), titleEdit_);
    form->addRow(QStringLiteral("Running Header:"), headerEdit_);
    form->addRow(QStringLiteral("Running Footer:"), footerEdit_);

    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

PageLayoutConfig PageSetupDialog::resultConfig() const {
    PageLayoutConfig cfg;
    cfg.preset = static_cast<PaperPreset>(presetCombo_->currentData().toInt());
    cfg.marginTopIn = topSpin_->value();
    cfg.marginBottomIn = bottomSpin_->value();
    cfg.marginLeftIn = leftSpin_->value();
    cfg.marginRightIn = rightSpin_->value();
    cfg.documentTitle = titleEdit_->text();
    cfg.headerTemplate = headerEdit_->text();
    cfg.footerTemplate = footerEdit_->text();
    return cfg;
}

} // namespace katsuji
