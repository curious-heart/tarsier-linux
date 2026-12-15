#ifndef SYSTEMSETTING_H
#define SYSTEMSETTING_H

#include <QDialog>
#include <QMap>

namespace Ui {
class SystemSetting;
}

class SystemSetting : public QDialog
{
    Q_OBJECT

public:
    explicit SystemSetting(QWidget *parent = nullptr);
    ~SystemSetting();
    bool applySelection() const;
    static bool interfaceAvailable(const QString &name);

#ifdef TARSIER_TEST_PORTS
    static QMap<QString, QString> testPorts;
#endif

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void on_sysOk_clicked();

    void on_sysCancel_clicked();

private:
    void reloadSettings();
    void updateAcceptButton();
    Ui::SystemSetting *ui;
};

#endif // SYSTEMSETTING_H
