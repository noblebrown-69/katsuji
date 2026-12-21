#pragma once

#include <QComboBox>
#include <QFont>
#include <QStringList>
#include <QWidget>

class QCheckBox;
class QDoubleSpinBox;
class QToolButton;

namespace katsuji {

struct TypographySettings {
    QString family;
    QString styleName;
    double pointSize = 12.0;
    double lineHeightPercent = 125.0;   // 100..250%
    double spaceBeforePt = 0.0;
    double spaceAfterPt = 6.0;
    double letterSpacingPt = 0.0;
    bool kerning = true;
    bool ligatures = true;
};

// Live-rendered WYSIWYG font toolbar widget with pinned favorites, recents,
// variant/weight selector, exact point size, and typography popover.
class FontPicker : public QWidget {
    Q_OBJECT
public:
    explicit FontPicker(QWidget* parent = nullptr);

    TypographySettings currentTypography() const;
    void syncFromFormat(const QFont& font,
                        double lineHeightPercent,
                        double spaceBeforePt,
                        double spaceAfterPt,
                        double letterSpacingPt,
                        bool kerning,
                        bool ligatures);

    QStringList pinnedFamilies() const { return pinnedFamilies_; }
    QStringList recentFamilies() const { return recentFamilies_; }
    void togglePinCurrentFamily();
    void recordRecentFamily(const QString& family);

signals:
    void typographyChanged(const TypographySettings& settings);

private:
    void populateFamilyCombo(const QString& selectFamily = QString());
    void populateStyleCombo(const QString& family, const QString& preferStyle = QString());
    void emitTypography();
    void loadFavoritesFromSettings();
    void saveFavoritesToSettings() const;

    QComboBox* familyCombo_ = nullptr;
    QToolButton* pinButton_ = nullptr;
    QComboBox* styleCombo_ = nullptr;
    QDoubleSpinBox* sizeSpin_ = nullptr;
    QToolButton* typoButton_ = nullptr;

    // Popover controls
    QDoubleSpinBox* lineHeightSpin_ = nullptr;
    QDoubleSpinBox* spaceBeforeSpin_ = nullptr;
    QDoubleSpinBox* spaceAfterSpin_ = nullptr;
    QDoubleSpinBox* letterSpacingSpin_ = nullptr;
    QCheckBox* kerningCheck_ = nullptr;
    QCheckBox* ligaturesCheck_ = nullptr;

    QStringList pinnedFamilies_;
    QStringList recentFamilies_;
    bool syncing_ = false;
};

} // namespace katsuji
