#include "fpdsetting.h"
#include "ui_fpdsetting.h"
#include "settingcfg.h"

FpdSetting::FpdSetting(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::FpdSetting)
{
    ui->setupUi(this);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setFixedSize(810, 480);
    ui->ok->setText(QString());
    ui->cancel->setText(QString());
    updateTriggerMode();
}

FpdSetting::~FpdSetting()
{
    delete ui;
}

void FpdSetting::on_ok_clicked()
{
    auto &cfg = SettingCfg::getInstance();
    if (ui->trigger->currentIndex() >= 0)
    {
        auto &fpd = cfg.getFpdSettingCfg();
        fpd.trigger = ui->trigger->currentData().toInt();
        cfg.writeSettingConfig(nullptr, &fpd);
    }
    close();
    emit maskWidgetClosed();
}

void FpdSetting::on_cancel_clicked()
{
    close();
    emit maskWidgetClosed();
}

void FpdSetting::updateTriggerMode()
{
    auto &cfg = SettingCfg::getInstance();
    const auto *model = cfg.currentFpdModel();
    ui->trigger->clear();
    if (model)
    {
        const auto modes = cfg.getFpdBaseCfg().fpdTriggerModeMap.value(model->configName());
        for (auto it = model->trigger_mode_list.cbegin(); it != model->trigger_mode_list.cend(); ++it)
        {
            if (modes.contains(it.key()))
                ui->trigger->addItem(it.key(), it.value());
        }
        ui->trigger->setCurrentIndex(ui->trigger->findData(cfg.getFpdSettingCfg().trigger));
    }
    ui->trigger->setEnabled(ui->trigger->count() > 0);
    ui->ok->setEnabled(ui->trigger->currentIndex() >= 0);
}
