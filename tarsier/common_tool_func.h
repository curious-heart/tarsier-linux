#ifndef COMMON_TOOL_FUNC_H
#define COMMON_TOOL_FUNC_H

#include <QString>
#include <QNetworkInterface>

typedef enum
{
    /*every bit corresponds to one kind of intf.*/
    IP_INTF_OTHER = 0,
    IP_INTF_WIFI = 0x01,
    IP_INTF_ETHERNET = 0x02,
}ip_intf_type_t;

QString common_tool_get_curr_dt_str();
QString common_tool_get_curr_date_str();

// 单次枚举的只读快照，保留同一接口上的所有 IPv4 地址。
struct FpdNetworkInterface
{
    int index;
    QString name;
    QNetworkInterface::InterfaceType type;
    QNetworkInterface::InterfaceFlags flags;
    QStringList ipv4;
};
QList<FpdNetworkInterface> fpdNetworkInterfaces();

bool mkpth_if_not_exists(QString &pth_str);

#define DEF_SHUTDOWN_WAIT_TIME 3
/*return the shutdown command line.*/
QString shutdown_system(QString reason_str = "", int wait_time = DEF_SHUTDOWN_WAIT_TIME);

#define ROUNDUP_UINT16_TO_10(x) ((quint16)(((quint16)(((x) + 5) / 10)) * 10))
#define ARRAY_COUNT(a) (sizeof((a)) / sizeof((a)[0]))
#endif // COMMON_TOOL_FUNC_H
