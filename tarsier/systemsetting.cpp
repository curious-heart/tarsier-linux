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
    for (auto *box : {ui->sleepTime, ui->shutdownTime})
    {
        box->addItem(tr("暂不支持"));
        box->setEnabled(false);
        box->setToolTip(tr("请在 Linux 系统设置中管理电源。"));
    }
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

#ifdef TARSIER_TEST_PORTS
QMap<QString, QString> SystemSetting::testPorts;
#endif

static QMap<QString, QString> serialPorts()
{
#ifdef TARSIER_TEST_PORTS
    return SystemSetting::testPorts;
#else
    QMap<QString, QString> ports;
    for (const auto &port : QSerialPortInfo::availablePorts())
        ports.insert(port.portName(), port.systemLocation());
    return ports;
#endif
}

bool SystemSetting::interfaceAvailable(const QString &name)
{
    if (name == gs_hvCtrlIntfName_NIC)
        return true;
    const auto ports = serialPorts();
    return !name.isEmpty() && (ports.contains(name) || !ports.key(name).isEmpty());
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
    const auto ports = serialPorts();
    // 已配置的完整路径原样回显和保存，避免改变历史恢复记录的哈希输入。
    for (auto it = ports.cbegin(); it != ports.cend(); ++it)
        ui->hvCtrlIntf->addItem(it.value() == ssc.hvCtrlIntfName ? it.value() : it.key());
    ui->hvCtrlIntf->addItem(gs_hvCtrlIntfName_NIC);
    ui->hvCtrlIntf->setPlaceholderText(ssc.hvCtrlIntfName.isEmpty()
            ? tr("请选择下位机接口") : tr("%1 不可用，请重新选择").arg(ssc.hvCtrlIntfName));
    ui->hvCtrlIntf->setCurrentIndex(ui->hvCtrlIntf->findText(ssc.hvCtrlIntfName));
    ui->fpdName->setCurrentIndex(ui->fpdName->findText(cfg.fpd_name_internal_to_ui(ssc.fpdName)));
    updateAcceptButton();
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
    return true;
}
