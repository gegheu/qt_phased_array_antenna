#include "CommunicationBar.h"
#include "NaviUI.h"
#include "ui_NaviReceiver.h"

NaviUI::NaviUI(QWidget* parent)
    : QWidget(parent), ui(new Ui::NaviReceiver)
{
    ui->setupUi(this);
    new CommunicationBar(this, 4);
}

NaviUI::~NaviUI()
{
    delete ui;
}
