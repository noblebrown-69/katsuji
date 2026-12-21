#pragma once

#include <QDialog>
#include <QPageLayout>
#include <QPageSize>
#include <QSizeF>
#include <QString>

class QComboBox;
class QDoubleSpinBox;
class QLineEdit;

namespace katsuji {

enum class PaperPreset {
    UsLetter,   // 8.5 x 11 in
    A4,         // 210 x 297 mm
    Trade6x9,   // 6 x 9 in
    Digest5x8   // 5 x 8 in
};

struct PageLayoutConfig {
    PaperPreset preset = PaperPreset::UsLetter;
    double marginTopIn = 1.0;
    double marginBottomIn = 1.0;
    double marginLeftIn = 1.0;
    double marginRightIn = 1.0;
    QString headerTemplate;                 // supports {page}, {pages}, {title}
    QString footerTemplate = QStringLiteral("{page} / {pages}");
    QString documentTitle;

    QSizeF pageSizePoints() const;          // 72 pt/in
    QSizeF pageSizePixels(double dpi = 96.0) const;
    QPageSize qtPageSize() const;
    QPageLayout qtPageLayout() const;
    QString expandTemplate(const QString& tpl, int pageNumber, int totalPages) const;
};

QString paperPresetName(PaperPreset preset);

class PageSetupDialog : public QDialog {
    Q_OBJECT
public:
    explicit PageSetupDialog(const PageLayoutConfig& current, QWidget* parent = nullptr);
    PageLayoutConfig resultConfig() const;

private:
    QComboBox* presetCombo_ = nullptr;
    QDoubleSpinBox* topSpin_ = nullptr;
    QDoubleSpinBox* bottomSpin_ = nullptr;
    QDoubleSpinBox* leftSpin_ = nullptr;
    QDoubleSpinBox* rightSpin_ = nullptr;
    QLineEdit* headerEdit_ = nullptr;
    QLineEdit* footerEdit_ = nullptr;
    QLineEdit* titleEdit_ = nullptr;
};

} // namespace katsuji
