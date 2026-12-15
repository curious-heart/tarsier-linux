#include "systemsetting.h"
#include "ui_systemsetting.h"
#include "settingcfg.h"
#include "version_def.h"
#include "fpdmodels.h"


#include <QtSerialPort/QSerialPortInfo>

SystemSetting::SystemSetting(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::SystemSetting)
{
    ui->setupUi(this);
    this->setWindowFlags(Qt::Dialog|Qt::FramelessWindowHint);
    this->setFixedSize(860, 370);
    ui->sysOk->setText(NULL);
    ui->sysCancel->setText(NULL);
    //添加探测器列表
    ui->fpdName->addItem(FPD_NAME_NONE_UI_STR, "");
    QMap<QString, QString> fMap= SettingCfg::getInstance().getSystemBaseCfg().fpdworkdirMap;
    foreach(const QString &str,fMap.keys()){
        ui->fpdName->addItem(str,fMap.value(str));
    }
    //添加休眠保护时间列表
    ui->sleepTime->addItem("off",-1);
    ui->sleepTime->addItem("1",1);
    ui->sleepTime->addItem("3",3);
    ui->sleepTime->addItem("5",5);
    ui->sleepTime->addItem("10",10);
    ui->sleepTime->addItem("15",15);
    ui->sleepTime->addItem("20",20);
    //添加自动关机时间列表
    ui->shutdownTime->addItem("off",-1);
    ui->shutdownTime->addItem("10",10);
    ui->shutdownTime->addItem("15",15);
    ui->shutdownTime->addItem("20",20);
    ui->shutdownTime->addItem("25",25);
    ui->shutdownTime->addItem("30",30);
    ui->fpdName->setPlaceholderText(tr("请选择探测器"));
    connect(ui->fpdName, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SystemSetting::updateAcceptButton);
    connect(ui->hvCtrlIntf, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SystemSetting::updateAcceptButton);
    ui->versionLabel->setText(APP_VER_STR);
    reloadSettings();
}

void SystemSetting::showEvent(QShowEvent *event)
{
    reloadSettings();
    QDialog::showEvent(event);
}

bool SystemSetting::interfaceAvailable(const QString &name)
{
    if (name == gs_hvCtrlIntfName_NIC)
        return true;
    for (const auto &port : QSerialPortInfo::availablePorts())
        if (port.portName() == name)
            return true;
    return false;
}

void SystemSetting::updateAcceptButton()
{
    ui->sysOk->setEnabled(SettingCfg::getInstance().baseConfigValid()
                          && ui->fpdName->currentIndex() >= 0 && ui->hvCtrlIntf->currentIndex() >= 0);
}

void SystemSetting::reloadSettings()
{
    auto &cfg = SettingCfg::getInstance();
    const auto &ssc = cfg.getSystemSettingCfg();
    ui->hvCtrlIntf->clear();
    for (const auto &port : QSerialPortInfo::availablePorts())
        ui->hvCtrlIntf->addItem(port.portName());
    ui->hvCtrlIntf->addItem(gs_hvCtrlIntfName_NIC);
    ui->hvCtrlIntf->setPlaceholderText(ssc.hvCtrlIntfName.isEmpty()
            ? tr("请选择下位机接口") : tr("%1 不可用，请重新选择").arg(ssc.hvCtrlIntfName));
    ui->hvCtrlIntf->setCurrentIndex(ui->hvCtrlIntf->findText(ssc.hvCtrlIntfName));
    ui->fpdName->setCurrentIndex(ui->fpdName->findText(cfg.fpd_name_internal_to_ui(ssc.fpdName)));
    updateAcceptButton();
    ui->sleepTime->setCurrentIndex(qMax(0, ui->sleepTime->findText(ssc.sleepTime)));
    ui->shutdownTime->setCurrentIndex(qMax(0, ui->shutdownTime->findText(ssc.shutdownTime)));
}

SystemSetting::~SystemSetting()
{
    delete ui;
}

void SystemSetting::on_sysOk_clicked()
{
    if (ui->sysOk->isEnabled())
        accept();
}

void SystemSetting::on_sysCancel_clicked()
{
    reject();
}

// 主窗口确认旧设备已断开后才应用选择，保存与重连由主窗口统一处理。
bool SystemSetting::applySelection() const
{
    auto &cfg = SettingCfg::getInstance();
    auto &ssc = cfg.getSystemSettingCfg();
    const QString name = cfg.fpd_name_ui_to_internal(ui->fpdName->currentText());
    auto candidate = ssc;
    candidate.hvCtrlIntfName = ui->hvCtrlIntf->currentText();
    if (!candidate.communicationValid() || result() != Accepted || !ui->sysOk->isEnabled() || !interfaceAvailable(ui->hvCtrlIntf->currentText())
            || (name != ssc.fpdName && !cfg.selectFpd(name)))
        return false;

    ssc.hvCtrlIntfName = ui->hvCtrlIntf->currentText();
    ssc.sleepTime = ui->sleepTime->currentText();
    ssc.shutdownTime = ui->shutdownTime->currentText();
    return true;
}
