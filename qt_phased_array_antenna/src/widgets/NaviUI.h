#pragma once

#include <QWidget>

namespace Ui { class NaviReceiver; }

class NaviUI : public QWidget
{
    Q_OBJECT
public:
    explicit NaviUI(QWidget* parent = nullptr);
    ~NaviUI() override;

private:
    Ui::NaviReceiver* ui;
};
