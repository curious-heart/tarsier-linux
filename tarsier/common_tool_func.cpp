#include "common_tool_func.h"

#include <QDateTime>
#include <QProcess>
#include <QDir>

QList<FpdNetworkInterface> fpdNetworkInterfaces()
{
    QList<FpdNetworkInterface> result;
    for (const auto &iface : QNetworkInterface::allInterfaces())
    {
        FpdNetworkInterface item{iface.index(), iface.name(), iface.type(), iface.flags(), {}};
        for (const auto &entry : iface.addressEntries())
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                item.ipv4.append(entry.ip().toString());
        result.append(item);
    }
    return result;
}

QString common_tool_get_curr_dt_str()
{
    QDateTime curDateTime = QDateTime::currentDateTime();
    QString dtstr = curDateTime.toString("yyyyMMddhhmmss");
    return dtstr;
}

QString common_tool_get_curr_date_str()
{
    QDateTime curDateTime = QDateTime::currentDateTime();
    QString datestr = curDateTime.toString("yyyyMMdd");
    return datestr;
}

bool mkpth_if_not_exists(QString &pth_str)
{
    QDir data_dir(pth_str);
    bool ret = true;
    if(!data_dir.exists())
    {
        data_dir = QDir();
        ret = data_dir.mkpath(pth_str);
    }
    return ret;
}

QString shutdown_system(QString reason_str,int wait_time)
{
    QString s_c = "shutdown";
    QStringList ps_a;
    QProcess ps;
    ps.setProgram(s_c);
    ps_a << "/s" << "/t" << QString("%1").arg(wait_time);
    ps_a << "/d" << "u:4:1" << "/c" << reason_str;
    ps.setArguments(ps_a);
    ps.startDetached();
    return s_c + " " + ps_a.join(QChar(' '));
}
