#ifndef SETTINGCFG_H
#define SETTINGCFG_H

#include "common_tool_func.h"

#include <QObject>
#include <QMap>
#include <QSerialPort>
#include <QtXml/QDomDocument>
#include "fpdmodels.h"

#define MIN_TUBE_VOL 55 //kv
#define MAX_TUBE_VOL 90
#define DEF_TUBE_VOL 70
#define MIN_TUBE_AMT 500 //mA
#define MAX_TUBE_AMT 8000
#define DEF_TUBE_AMT 3000

#define MAX_EXPOSURE_DURA_STEP 17 //idx. refer to exposureTimeList in MainWindow.cpp.
#define DEF_EXPOSURE_DURA_IDX 3
#define DEF_CURR_EXPOSURE_OPT 1

extern const QString gs_hvCtrlIntfName_NIC;
typedef enum
{
    exposure_opt_type_auto = 0,
    exposure_opt_type_manual = 1,
}exposure_opt_type_t;
typedef struct
{
    exposure_opt_type_t type;
    QString title;
    int idx;
    int vol, amt, dura;
}exposure_opt_item_t;
typedef QMap<int, exposure_opt_item_t> exposure_opts_t;

struct SystemSettingCfg{
    QString hvCtrlIntfName;  //串口名称
    int serialParity=QSerialPort::NoParity;
    int serialBaudRate=QSerialPort::Baud9600;
    int serialDataBits=QSerialPort::Data8;
    int serialStopBits=QSerialPort::OneStop;
    QString mb_tcp_ip_addr = "10.10.18.1";
    int mb_tcp_port = 502;

    int timeout=1000;
    int numberOfRetries=3;
    int serverAddress=1;
    int exposureTimeIndex=DEF_EXPOSURE_DURA_IDX /*25*/;
    int tubeVol = DEF_TUBE_VOL;
    int tubeAmt = DEF_TUBE_AMT;
    int isAutoOff=0;
    QString fpdName; // Empty until selected. "None" is an explicit choice.
    QString fpdWorkDir="";
    QString sleepTime="off";
    QString shutdownTime="off";
    QString imageDir="";
    int currExposureOpt = DEF_CURR_EXPOSURE_OPT;
    bool communicationValid() const;
    bool exposureValid() const;
};
struct SystemBaseCfg{
    QMap<QString, QString> fpdworkdirMap;//探测器与工作目录的对应关系
};
struct FpdSettingCfg{
    int trigger = INVALID_TRIGGER_MODE;
    QString interfaceName;
    ip_intf_type_t fpd_conn_media = IP_INTF_WIFI;
};
struct FpdBaseCfg{
    QMap<QString, QStringList> fpdTriggerModeMap;//探测器与触发模式列表的对应关系
    QMap<QString, QString> fpdHostIp;
};

class SettingCfg : public QObject
{
    Q_OBJECT
public:
    static SettingCfg & getInstance();
    explicit SettingCfg(QObject *parent = nullptr);
    void readSettingConfig();
    void writeSettingConfig(SystemSettingCfg * ssc,FpdSettingCfg * fsc);
    bool selectFpd(const QString &name, int trigger = INVALID_TRIGGER_MODE);
    fpd_model_info_t *currentFpdModel() const;
    QString fpd_name_internal_to_ui(const QString &name);
    QString fpd_name_ui_to_internal(const QString &name);
    /*
     * 20230307：
     * 注意：这几个函数的返回类型改为了reference，这样可以避免多次拷贝；但在使用时就必须注意，
     * 如果对返回的结构体中某项进行了赋值，一定要writeSettingConfig，以避免本地数据与配置文件数据
     * 不一致。
    */
    SystemSettingCfg &getSystemSettingCfg();
    FpdSettingCfg &getFpdSettingCfg();
    void readBaseConfig();
    bool selectionPending() const { return m_selectionPending; }
    void confirmSelection();
    bool baseConfigValid() const { return m_baseConfigValid; }
    SystemBaseCfg& getSystemBaseCfg();
    FpdBaseCfg &getFpdBaseCfg();
    const exposure_opts_t& getExposureOptsCfg() const;
private:
    SystemSettingCfg systemSettingCfg;
    FpdSettingCfg fpdSettingCfg;
    SystemBaseCfg systemBaseCfg;
    FpdBaseCfg fpdBaseCfg;
    CFpdModels fpdModels;

    bool m_selectionPending = false;
    bool m_baseConfigValid = false;
    exposure_opts_t exposureOptsCfg;
    void read_exposure_opts_cfg(QDomDocument &doc);
    void construct_default_exposure_opts();
    bool check_exposure_opt_value(const exposure_opt_item_t &item) const;
};

#endif // SETTINGCFG_H
