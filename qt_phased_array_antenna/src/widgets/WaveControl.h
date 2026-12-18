#pragma once

#include <QWidget>

namespace Ui { class WaveControl; }

class WaveControl : public QWidget
{
    Q_OBJECT
public:
    explicit WaveControl(QWidget* parent = nullptr);
    ~WaveControl() override;

private slots:
    void on_btnSetWaveControl_clicked();
    void on_btnSetSubArray_clicked();

private:
    Ui::WaveControl* ui;
};
