#include "font_picker.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QWidgetAction>

namespace katsuji {

namespace {

constexpr int kRoleFamilyName = Qt::UserRole + 1;
constexpr int kRoleIsSeparatorHeader = Qt::UserRole + 2;

// Draws every font family in its own live typeface inside the combo popup.
class LiveFontDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        if (index.data(kRoleIsSeparatorHeader).toBool()) {
            painter->save();
            painter->fillRect(option.rect, option.palette.alternateBase());
            QFont f = option.font;
            f.setBold(true);
            f.setPointSizeF(qMax(8.0, f.pointSizeF() - 1.5));
            painter->setFont(f);
            painter->setPen(option.palette.mid().color());
            painter->drawText(option.rect.adjusted(8, 0, -8, 0),
                              Qt::AlignVCenter | Qt::AlignLeft,
                              index.data(Qt::DisplayRole).toString());
            painter->restore();
            return;
        }

        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const QString family = index.data(kRoleFamilyName).toString();
        if (!family.isEmpty()) {
            QFont liveFont(family);
            liveFont.setPointSizeF(qMax(11.0, option.font.pointSizeF() + 1.0));
            opt.font = liveFont;
        }
        QStyledItemDelegate::paint(painter, opt, index);
    }

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override {
        QSize sz = QStyledItemDelegate::sizeHint(option, index);
        if (index.data(kRoleIsSeparatorHeader).toBool()) {
            return QSize(sz.width(), 22);
        }
        return QSize(qMax(sz.width(), 220), qMax(sz.height(), 28));
    }
};

} // namespace

FontPicker::FontPicker(QWidget* parent) : QWidget(parent) {
    loadFavoritesFromSettings();

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);

    familyCombo_ = new QComboBox(this);
    familyCombo_->setMinimumWidth(190);
    familyCombo_->setMaximumWidth(250);
    familyCombo_->setMaxVisibleItems(18);
    familyCombo_->setItemDelegate(new LiveFontDelegate(familyCombo_));
    familyCombo_->setToolTip(QStringLiteral("Font family (rendered in live typeface)"));
    row->addWidget(familyCombo_);

    pinButton_ = new QToolButton(this);
    pinButton_->setText(QStringLiteral("★"));
    pinButton_->setCheckable(true);
    pinButton_->setToolTip(QStringLiteral("Pin / unpin current font family to favorites"));
    row->addWidget(pinButton_);

    styleCombo_ = new QComboBox(this);
    styleCombo_->setMinimumWidth(105);
    styleCombo_->setToolTip(QStringLiteral("Font weight & italic variant"));
    row->addWidget(styleCombo_);

    sizeSpin_ = new QDoubleSpinBox(this);
    sizeSpin_->setRange(6.0, 144.0);
    sizeSpin_->setDecimals(1);
    sizeSpin_->setSingleStep(0.5);
    sizeSpin_->setValue(12.0);
    sizeSpin_->setSuffix(QStringLiteral(" pt"));
    sizeSpin_->setToolTip(QStringLiteral("Exact font size in points"));
    row->addWidget(sizeSpin_);

    // Typography popover button (leading, paragraph spacing, letter spacing, kerning/ligatures)
    typoButton_ = new QToolButton(this);
    typoButton_->setText(QStringLiteral("Aa ▾"));
    typoButton_->setToolTip(QStringLiteral("Leading, paragraph spacing, letter spacing, kerning & ligatures"));
    typoButton_->setPopupMode(QToolButton::InstantPopup);

    auto* typoMenu = new QMenu(typoButton_);
    auto* popWidget = new QWidget(typoMenu);
    auto* form = new QFormLayout(popWidget);
    form->setContentsMargins(10, 10, 10, 10);

    lineHeightSpin_ = new QDoubleSpinBox(popWidget);
    lineHeightSpin_->setRange(100.0, 250.0);
    lineHeightSpin_->setSingleStep(5.0);
    lineHeightSpin_->setDecimals(0);
    lineHeightSpin_->setSuffix(QStringLiteral(" %"));
    lineHeightSpin_->setValue(125.0);
    form->addRow(QStringLiteral("Line Leading:"), lineHeightSpin_);

    spaceBeforeSpin_ = new QDoubleSpinBox(popWidget);
    spaceBeforeSpin_->setRange(0.0, 72.0);
    spaceBeforeSpin_->setSingleStep(2.0);
    spaceBeforeSpin_->setDecimals(1);
    spaceBeforeSpin_->setSuffix(QStringLiteral(" pt"));
    spaceBeforeSpin_->setValue(0.0);
    form->addRow(QStringLiteral("Space Before:"), spaceBeforeSpin_);

    spaceAfterSpin_ = new QDoubleSpinBox(popWidget);
    spaceAfterSpin_->setRange(0.0, 72.0);
    spaceAfterSpin_->setSingleStep(2.0);
    spaceAfterSpin_->setDecimals(1);
    spaceAfterSpin_->setSuffix(QStringLiteral(" pt"));
    spaceAfterSpin_->setValue(6.0);
    form->addRow(QStringLiteral("Space After:"), spaceAfterSpin_);

    letterSpacingSpin_ = new QDoubleSpinBox(popWidget);
    letterSpacingSpin_->setRange(-2.0, 10.0);
    letterSpacingSpin_->setSingleStep(0.2);
    letterSpacingSpin_->setDecimals(1);
    letterSpacingSpin_->setSuffix(QStringLiteral(" pt"));
    letterSpacingSpin_->setValue(0.0);
    form->addRow(QStringLiteral("Letter Spacing:"), letterSpacingSpin_);

    kerningCheck_ = new QCheckBox(QStringLiteral("Enable Kerning"), popWidget);
    kerningCheck_->setChecked(true);
    form->addRow(kerningCheck_);

    ligaturesCheck_ = new QCheckBox(QStringLiteral("Enable Standard Ligatures"), popWidget);
    ligaturesCheck_->setChecked(true);
    form->addRow(ligaturesCheck_);

    auto* menuAction = new QWidgetAction(typoMenu);
    menuAction->setDefaultWidget(popWidget);
    typoMenu->addAction(menuAction);
    typoButton_->setMenu(typoMenu);
    row->addWidget(typoButton_);

    populateFamilyCombo();

    connect(familyCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (syncing_ || idx < 0) return;
        if (familyCombo_->itemData(idx, kRoleIsSeparatorHeader).toBool()) return;
        const QString fam = familyCombo_->itemData(idx, kRoleFamilyName).toString();
        if (fam.isEmpty()) return;
        recordRecentFamily(fam);
        pinButton_->setChecked(pinnedFamilies_.contains(fam));
        populateStyleCombo(fam, styleCombo_->currentText());
        emitTypography();
    });

    connect(pinButton_, &QToolButton::clicked, this, [this]() {
        togglePinCurrentFamily();
    });

    connect(styleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!syncing_) emitTypography();
    });
    connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!syncing_) emitTypography();
    });
    connect(lineHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!syncing_) emitTypography();
    });
    connect(spaceBeforeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!syncing_) emitTypography();
    });
    connect(spaceAfterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!syncing_) emitTypography();
    });
    connect(letterSpacingSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!syncing_) emitTypography();
    });
    connect(kerningCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (!syncing_) emitTypography();
    });
    connect(ligaturesCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (!syncing_) emitTypography();
    });
}

void FontPicker::loadFavoritesFromSettings() {
    QSettings settings(QStringLiteral("noblebrown-69"), QStringLiteral("Katsuji"));
    pinnedFamilies_ = settings.value(QStringLiteral("fonts/pinned")).toStringList();
    recentFamilies_ = settings.value(QStringLiteral("fonts/recent")).toStringList();
    if (pinnedFamilies_.isEmpty()) {
        const QStringList all = QFontDatabase::families();
        for (const QString& candidate : {QStringLiteral("Liberation Serif"),
                                         QStringLiteral("DejaVu Serif"),
                                         QStringLiteral("Noto Serif"),
                                         QStringLiteral("Liberation Sans"),
                                         QStringLiteral("DejaVu Sans")}) {
            if (all.contains(candidate)) {
                pinnedFamilies_.append(candidate);
            }
        }
    }
}

void FontPicker::saveFavoritesToSettings() const {
    QSettings settings(QStringLiteral("noblebrown-69"), QStringLiteral("Katsuji"));
    settings.setValue(QStringLiteral("fonts/pinned"), pinnedFamilies_);
    settings.setValue(QStringLiteral("fonts/recent"), recentFamilies_);
}

void FontPicker::populateFamilyCombo(const QString& selectFamily) {
    syncing_ = true;
    const QString keepFamily = selectFamily.isEmpty()
        ? familyCombo_->currentData(kRoleFamilyName).toString()
        : selectFamily;

    familyCombo_->clear();
    const QStringList allFamilies = QFontDatabase::families();

    auto addHeader = [this](const QString& label) {
        familyCombo_->addItem(label);
        const int idx = familyCombo_->count() - 1;
        familyCombo_->setItemData(idx, true, kRoleIsSeparatorHeader);
        if (auto* model = familyCombo_->model()) {
            model->setData(model->index(idx, 0), QVariant(0), Qt::UserRole - 1);
        }
    };

    auto addFamily = [this](const QString& fam, bool pinned) {
        const QString display = pinned ? (QStringLiteral("★ ") + fam) : fam;
        familyCombo_->addItem(display);
        const int idx = familyCombo_->count() - 1;
        familyCombo_->setItemData(idx, fam, kRoleFamilyName);
        familyCombo_->setItemData(idx, false, kRoleIsSeparatorHeader);
    };

    QStringList validPinned;
    for (const QString& f : pinnedFamilies_) {
        if (allFamilies.contains(f)) validPinned.append(f);
    }
    if (!validPinned.isEmpty()) {
        addHeader(QStringLiteral("— Pinned Favorites —"));
        for (const QString& f : validPinned) addFamily(f, true);
    }

    QStringList validRecent;
    for (const QString& f : recentFamilies_) {
        if (allFamilies.contains(f) && !validPinned.contains(f)) validRecent.append(f);
    }
    if (!validRecent.isEmpty()) {
        addHeader(QStringLiteral("— Recent —"));
        for (const QString& f : validRecent) addFamily(f, false);
    }

    addHeader(QStringLiteral("— All System Fonts —"));
    for (const QString& f : allFamilies) {
        addFamily(f, pinnedFamilies_.contains(f));
    }

    int targetIdx = -1;
    if (!keepFamily.isEmpty()) {
        for (int i = 0; i < familyCombo_->count(); ++i) {
            if (!familyCombo_->itemData(i, kRoleIsSeparatorHeader).toBool() &&
                familyCombo_->itemData(i, kRoleFamilyName).toString() == keepFamily) {
                targetIdx = i;
                break;
            }
        }
    }
    if (targetIdx < 0) {
        for (int i = 0; i < familyCombo_->count(); ++i) {
            if (!familyCombo_->itemData(i, kRoleIsSeparatorHeader).toBool()) {
                targetIdx = i;
                break;
            }
        }
    }
    if (targetIdx >= 0) {
        familyCombo_->setCurrentIndex(targetIdx);
        const QString activeFam = familyCombo_->itemData(targetIdx, kRoleFamilyName).toString();
        pinButton_->setChecked(pinnedFamilies_.contains(activeFam));
        populateStyleCombo(activeFam);
    }
    syncing_ = false;
}

void FontPicker::populateStyleCombo(const QString& family, const QString& preferStyle) {
    const bool prevSync = syncing_;
    syncing_ = true;
    styleCombo_->clear();
    QStringList styles = QFontDatabase::styles(family);
    if (styles.isEmpty()) {
        styles << QStringLiteral("Regular") << QStringLiteral("Bold")
               << QStringLiteral("Italic") << QStringLiteral("Bold Italic");
    }
    styleCombo_->addItems(styles);
    int idx = styles.indexOf(preferStyle);
    if (idx < 0) idx = styles.indexOf(QStringLiteral("Regular"));
    if (idx < 0) idx = styles.indexOf(QStringLiteral("Normal"));
    if (idx < 0) idx = 0;
    styleCombo_->setCurrentIndex(idx);
    syncing_ = prevSync;
}

void FontPicker::togglePinCurrentFamily() {
    const QString fam = familyCombo_->currentData(kRoleFamilyName).toString();
    if (fam.isEmpty()) return;
    if (pinnedFamilies_.contains(fam)) {
        pinnedFamilies_.removeAll(fam);
    } else {
        pinnedFamilies_.prepend(fam);
    }
    saveFavoritesToSettings();
    populateFamilyCombo(fam);
}

void FontPicker::recordRecentFamily(const QString& family) {
    if (family.isEmpty()) return;
    recentFamilies_.removeAll(family);
    recentFamilies_.prepend(family);
    while (recentFamilies_.size() > 6) recentFamilies_.removeLast();
    saveFavoritesToSettings();
}

TypographySettings FontPicker::currentTypography() const {
    TypographySettings t;
    t.family = familyCombo_->currentData(kRoleFamilyName).toString();
    t.styleName = styleCombo_->currentText();
    t.pointSize = sizeSpin_->value();
    t.lineHeightPercent = lineHeightSpin_->value();
    t.spaceBeforePt = spaceBeforeSpin_->value();
    t.spaceAfterPt = spaceAfterSpin_->value();
    t.letterSpacingPt = letterSpacingSpin_->value();
    t.kerning = kerningCheck_->isChecked();
    t.ligatures = ligaturesCheck_->isChecked();
    return t;
}

void FontPicker::syncFromFormat(const QFont& font,
                                double lineHeightPercent,
                                double spaceBeforePt,
                                double spaceAfterPt,
                                double letterSpacingPt,
                                bool kerning,
                                bool ligatures) {
    syncing_ = true;
    const QString fam = font.family();
    for (int i = 0; i < familyCombo_->count(); ++i) {
        if (!familyCombo_->itemData(i, kRoleIsSeparatorHeader).toBool() &&
            familyCombo_->itemData(i, kRoleFamilyName).toString() == fam) {
            familyCombo_->setCurrentIndex(i);
            break;
        }
    }
    pinButton_->setChecked(pinnedFamilies_.contains(fam));
    populateStyleCombo(fam, font.styleName());
    if (font.pointSizeF() > 0.0) {
        sizeSpin_->setValue(font.pointSizeF());
    }
    lineHeightSpin_->setValue(lineHeightPercent >= 100.0 ? lineHeightPercent : 125.0);
    spaceBeforeSpin_->setValue(qMax(0.0, spaceBeforePt));
    spaceAfterSpin_->setValue(qMax(0.0, spaceAfterPt));
    letterSpacingSpin_->setValue(letterSpacingPt);
    kerningCheck_->setChecked(kerning);
    ligaturesCheck_->setChecked(ligatures);
    syncing_ = false;
}

void FontPicker::emitTypography() {
    emit typographyChanged(currentTypography());
}

} // namespace katsuji
