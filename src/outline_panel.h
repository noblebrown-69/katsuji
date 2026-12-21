#pragma once

#include "style_manager.h"
#include <QWidget>

class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace katsuji {

class OutlinePanel : public QWidget {
    Q_OBJECT
public:
    explicit OutlinePanel(QWidget* parent = nullptr);
    void setOutline(const QVector<OutlineEntry>& entries);

signals:
    void headingActivated(int blockNumber);
    void insertTocRequested();

private:
    QTreeWidget* tree_ = nullptr;
    QPushButton* tocButton_ = nullptr;
};

} // namespace katsuji
