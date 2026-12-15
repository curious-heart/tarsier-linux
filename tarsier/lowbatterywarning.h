#ifndef LOWBATTERYWARNING_H
#define LOWBATTERYWARNING_H

#include <QDialog>
#include <QTimer>

namespace Ui {
class LowBatteryWarning;
}

class LowBatteryWarning : public QDialog
{
    Q_OBJECT
public:
    explicit LowBatteryWarning(QWidget *parent = nullptr);
    ~LowBatteryWarning();
    void updateVoltage(quint16 millivolts);
    void resetWarning();

private:
    enum class Level { Normal, Low, Critical };
    Level level = Level::Normal;
    QTimer reminder;
    Ui::LowBatteryWarning *ui;
};

#endif // LOWBATTERYWARNING_H
