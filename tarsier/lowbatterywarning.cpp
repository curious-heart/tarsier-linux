#include "lowbatterywarning.h"
#include "ui_lowbatterywarning.h"

LowBatteryWarning::LowBatteryWarning(QWidget *parent)
    : QDialog(parent), ui(new Ui::LowBatteryWarning)
{
    ui->setupUi(this);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setFixedSize(590, 302);
    ui->pushButton_notPrompt->setAccessibleName(ui->pushButton_notPrompt->text());
    ui->pushButton_tenMinutesLater->setAccessibleName(ui->pushButton_tenMinutesLater->text());
    ui->pushButton_notPrompt->setText({});
    ui->pushButton_tenMinutesLater->setText({});
    reminder.setSingleShot(true);
    reminder.setInterval(10 * 60 * 1000);
    connect(&reminder, &QTimer::timeout, this, &QDialog::open);
    connect(ui->pushButton_tenMinutesLater, &QPushButton::clicked, this, [this] {
        reminder.start();
        accept();
    });
    connect(ui->pushButton_notPrompt, &QPushButton::clicked, this, &QDialog::reject);
}

LowBatteryWarning::~LowBatteryWarning()
{
    delete ui;
}

void LowBatteryWarning::resetWarning()
{
    reminder.stop();
    level = Level::Normal;
    if (isVisible())
        reject();
}

void LowBatteryWarning::updateVoltage(quint16 millivolts)
{
    // 沿用原有六节电池的电压阈值。仅提示，不退出程序或控制操作系统。
    if (millivolts > 3700 * 6)
    {
        resetWarning();
        return;
    }

    const Level next = millivolts <= 3200 * 6 ? Level::Critical : Level::Low;
    if (next == level)
        return;
    const bool escalate = next == Level::Critical;
    const bool notify = level == Level::Normal || escalate;
    level = next;
    ui->label_promptMsg1->setText(escalate ? tr("电池电压过低，请立即接通电源")
                                           : tr("电量不足，请接通电源"));
    if (notify)
    {
        reminder.stop();
        if (!isVisible())
            open();
    }
}
