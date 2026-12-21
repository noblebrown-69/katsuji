#include "outline_panel.h"

#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace katsuji {

OutlinePanel::OutlinePanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    tree_ = new QTreeWidget(this);
    tree_->setHeaderHidden(true);
    tree_->setRootIsDecorated(true);
    tree_->setIndentation(14);
    layout->addWidget(tree_, 1);

    tocButton_ = new QPushButton(QStringLiteral("Insert Table of Contents"), this);
    layout->addWidget(tocButton_);

    connect(tree_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        emit headingActivated(item->data(0, Qt::UserRole).toInt());
    });
    connect(tree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) return;
        emit headingActivated(item->data(0, Qt::UserRole).toInt());
    });
    connect(tocButton_, &QPushButton::clicked, this, &OutlinePanel::insertTocRequested);
}

void OutlinePanel::setOutline(const QVector<OutlineEntry>& entries) {
    tree_->clear();
    QTreeWidgetItem* lastL1 = nullptr;
    QTreeWidgetItem* lastL2 = nullptr;

    for (const OutlineEntry& e : entries) {
        auto* item = new QTreeWidgetItem();
        item->setText(0, e.title);
        item->setData(0, Qt::UserRole, e.blockNumber);
        if (e.level <= 1 || !lastL1) {
            tree_->addTopLevelItem(item);
            lastL1 = item;
            lastL2 = nullptr;
        } else if (e.level == 2 || !lastL2) {
            lastL1->addChild(item);
            lastL2 = item;
        } else {
            lastL2->addChild(item);
        }
    }
    tree_->expandAll();
}

} // namespace katsuji
