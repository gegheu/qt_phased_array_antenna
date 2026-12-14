#include "HomePage.h"
#include "ui_HomePage.h"
#include "../data/DeviceData.h"
#include <QLineEdit>

HomePage::HomePage(QWidget* parent)
    : QWidget(parent), ui(new Ui::HomePage)
{
    ui->setupUi(this);
    const QStringList headers{QStringLiteral("通道"), QStringLiteral("上变频 (Hz)"), QStringLiteral("下变频 (Hz)")};
    for (int col = 0; col < headers.size(); ++col)
        ui->intermediateFreqGrid->addWidget(new QLabel(headers.at(col), this), 0, col);
    for (int channel = 1; channel <= int(DeviceData::Beams); ++channel) {
        ui->intermediateFreqGrid->addWidget(new QLabel(QString::number(channel), this), channel, 0, Qt::AlignCenter);
        for (int col : {1, 2}) {
            auto* edit = new QLineEdit(this);
            edit->setObjectName(QStringLiteral("homeIf%1_%2").arg(channel).arg(col));
            edit->setReadOnly(true);
            ui->intermediateFreqGrid->addWidget(edit, channel, col);
        }
    }
    auto* readings = new QHBoxLayout;
    for (const auto* name : {"summaryPower", "summaryAntenna", "summaryReceiver", "summaryLeo"}) {
        auto* label = new QLabel(this);
        label->setObjectName(name);
        label->setAlignment(Qt::AlignCenter);
        readings->addWidget(label, 1);
    }
    ui->deviceStatusMainLayout->addLayout(readings);
}

HomePage::~HomePage()
{
    delete ui;
}
