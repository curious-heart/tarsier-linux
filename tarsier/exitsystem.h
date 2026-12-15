#ifndef EXITSYSTEM_H
#define EXITSYSTEM_H

#include <QDialog>

namespace Ui {
class ExitSystem;
}

class ExitSystem : public QDialog
{
    Q_OBJECT

public:
    explicit ExitSystem(QWidget *parent = nullptr);
    ~ExitSystem();

private:
    Ui::ExitSystem *ui;
};

#endif // EXITSYSTEM_H
