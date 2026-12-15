#include "exitsystem.h"
#include "ui_exitsystem.h"

ExitSystem::ExitSystem(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::ExitSystem)
{
    ui->setupUi(this);
    this->setWindowFlags(Qt::Dialog|Qt::FramelessWindowHint);
    this->setFixedSize(590, 302);
    ui->exitOk->setAccessibleName(ui->exitOk->text());
    ui->exitCancel->setAccessibleName(ui->exitCancel->text());
    ui->exitOk->setText({});
    ui->exitCancel->setText({});
    connect(ui->exitOk, &QPushButton::clicked, this, &QDialog::accept);
    connect(ui->exitCancel, &QPushButton::clicked, this, &QDialog::reject);
}

ExitSystem::~ExitSystem()
{
    delete ui;
}
