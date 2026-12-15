#include "settingcfg.h"
#include "logger.h"
#include <QSettings>
#include <QFile>
#include <QHostAddress>

const QString gs_hvCtrlIntfName_NIC = "NIC";

static const char* SETTING_CFG_INI = "data/settingCfg.ini";

static const char* INI_GRP_USER_SETTINGS = "UserSettings";
static const char* INI_KEY_CURR_EXPOSURE_OPT = "currExposureOpt";
static const char* INI_KEY_RTUSERIAL_TUBE_VOL = "tubeVol";
static const char* INI_KEY_RTUSERIAL_TUBE_AMT = "tubeAmt";
static const char* INI_KEY_RTUSERIAL_EXPOSURE_TIME_IDX = "exposureTimeIndex";

static const char* INI_GRP_MB_TCP_CLIENT = "Mb_TCP";
static const char* INI_KEY_MB_TCP_IP_ADDR = "IP_Addr";
static const char* INI_KEY_MB_TCP_PORT = "TCP_Port";

static const char* INI_GRP_FPD_HIS = "FpdHistorySettings";
static const char* INI_KEY_TRIGGER_MODE = "trigger";
static const char* INI_KEY_CONNECT_MEDIA = "connectMedia";
static const char* INI_KEY_CONNECT_MEDIA_V_WIFI = "Wi-Fi";
static const char* INI_KEY_CONNECT_MEDIA_V_ETH = "Ethernet";

static const char* TAG_STR_EXPOSURE_OPTS = "exposure_opts";
static const char* TAG_STR_OPT = "opt";
static const char* TAG_STR_TYPE = "type";
static const char* TAG_STR_TITLE = "title";
static const char* TAG_STR_TUBE_VOL = INI_KEY_RTUSERIAL_TUBE_VOL;
static const char* TAG_STR_TUBE_AMT = INI_KEY_RTUSERIAL_TUBE_AMT;
static const char* TAG_STR_DURATION = "dura";
static const char* TAG_STR_IDX = "idx";
static const char* TAG_HOST_IP = "host_ip";

bool SettingCfg::check_exposure_opt_value(const exposure_opt_item_t &item) const
{
    if (item.idx < 0 || item.title.isEmpty())
        return false;
    if (item.type == exposure_opt_type_manual)
        return true;
    return item.type == exposure_opt_type_auto
            && item.vol >= MIN_TUBE_VOL && item.vol <= MAX_TUBE_VOL
            && item.amt >= MIN_TUBE_AMT && item.amt <= MAX_TUBE_AMT
            && item.dura >= 0 && item.dura < MAX_EXPOSURE_DURA_STEP;
}

/**
 * @brief SettingCfg::getInstance 获取单例的SettingCfg
 * @return 单例的SettingCfg实例
 */
SettingCfg &SettingCfg::getInstance(){
    static SettingCfg instance;
    return instance;
}


/**
 * @brief SettingCfg::SettingCfg 构造函数
 * @param parent
 */
SettingCfg::SettingCfg(QObject *parent): QObject(parent){
    readBaseConfig();
    readSettingConfig();
}

bool SystemSettingCfg::exposureValid() const
{
    return tubeVol >= MIN_TUBE_VOL && tubeVol <= MAX_TUBE_VOL
            && tubeAmt >= MIN_TUBE_AMT && tubeAmt <= MAX_TUBE_AMT
            && exposureTimeIndex >= 0 && exposureTimeIndex < MAX_EXPOSURE_DURA_STEP;
}

bool SystemSettingCfg::communicationValid() const
{
    // 上限限制错误配置造成的长时间积压。地址 0 是 RTU 广播，不能确认执行结果。
    if (hvCtrlIntfName.isEmpty() || timeout < 10 || timeout > 30000
            || numberOfRetries < 0 || numberOfRetries > 10
            || serverAddress < 1 || serverAddress > 247)
        return false;
    if (hvCtrlIntfName == gs_hvCtrlIntfName_NIC)
    {
        const QHostAddress ip(mb_tcp_ip_addr);
        return ip.protocol() == QAbstractSocket::IPv4Protocol && ip.toString() == mb_tcp_ip_addr
                && !ip.isMulticast() && ip != QHostAddress::AnyIPv4 && ip != QHostAddress::Broadcast
                && mb_tcp_port > 0 && mb_tcp_port <= 65535;
    }
    return serialBaudRate > 0 && serialDataBits == QSerialPort::Data8
            && (serialStopBits == QSerialPort::OneStop || serialStopBits == QSerialPort::TwoStop)
            && (serialParity == QSerialPort::NoParity || serialParity == QSerialPort::EvenParity
                || serialParity == QSerialPort::OddParity || serialParity == QSerialPort::MarkParity
                || serialParity == QSerialPort::SpaceParity);
}

void SettingCfg::confirmSelection()
{
    if (m_baseConfigValid && currentFpdModel() && systemSettingCfg.communicationValid()
            && exposureOptsCfg.contains(systemSettingCfg.currExposureOpt) && systemSettingCfg.exposureValid())
        m_selectionPending = false;
}

/**
 * @brief SettingCfg::readSettingConfig 读取data/settingCfg.ini文件中的数据
 */
void SettingCfg::readSettingConfig(){
    QSettings settings(SETTING_CFG_INI , QSettings::IniFormat);
    systemSettingCfg = SystemSettingCfg();
    auto &cfg = systemSettingCfg;
    auto integer = [&settings](const char *key, int fallback) {
        bool ok;
        const int value = settings.value(key, fallback).toInt(&ok);
        return ok ? value : -1;
    };
    settings.beginGroup("System");
    cfg.sleepTime = settings.value("sleepTime", cfg.sleepTime).toString();
    cfg.shutdownTime = settings.value("shutdownTime", cfg.shutdownTime).toString();
    cfg.imageDir = settings.value("imageDir").toString();
    cfg.hvCtrlIntfName = settings.value("hvCtrlIntfName").toString().trimmed();
    settings.endGroup();
    settings.beginGroup("RtuSerial");
    cfg.serialParity = integer("serialParity", cfg.serialParity);
    cfg.serialBaudRate = integer("serialBaudRate", cfg.serialBaudRate);
    cfg.serialDataBits = integer("serialDataBits", cfg.serialDataBits);
    cfg.serialStopBits = integer("serialStopBits", cfg.serialStopBits);
    cfg.timeout = integer("timeout", cfg.timeout);
    cfg.numberOfRetries = integer("numberOfRetries", cfg.numberOfRetries);
    cfg.serverAddress = integer("serverAddress", cfg.serverAddress);
    cfg.exposureTimeIndex = integer(INI_KEY_RTUSERIAL_EXPOSURE_TIME_IDX, DEF_EXPOSURE_DURA_IDX);
    cfg.tubeVol = integer(INI_KEY_RTUSERIAL_TUBE_VOL, DEF_TUBE_VOL);
    cfg.tubeAmt = integer(INI_KEY_RTUSERIAL_TUBE_AMT, DEF_TUBE_AMT);
    const bool manualValid = cfg.exposureValid() && settings.contains(INI_KEY_RTUSERIAL_TUBE_VOL)
            && settings.contains(INI_KEY_RTUSERIAL_TUBE_AMT) && settings.contains(INI_KEY_RTUSERIAL_EXPOSURE_TIME_IDX);
    if (!cfg.exposureValid())
    {
        // 仅供编辑，失效手动项必须由用户重新确认。
        cfg.tubeVol = DEF_TUBE_VOL;
        cfg.tubeAmt = DEF_TUBE_AMT;
        cfg.exposureTimeIndex = DEF_EXPOSURE_DURA_IDX;
    }
    cfg.isAutoOff = integer("isAutoOff", 0) == 1;
    settings.endGroup();

    settings.beginGroup(INI_GRP_MB_TCP_CLIENT);
    cfg.mb_tcp_ip_addr = settings.value(INI_KEY_MB_TCP_IP_ADDR, cfg.mb_tcp_ip_addr).toString().trimmed();
    cfg.mb_tcp_port = integer(INI_KEY_MB_TCP_PORT, cfg.mb_tcp_port);
    settings.endGroup();

    settings.beginGroup("Fpd");
    fpdSettingCfg.interfaceName = settings.value("interfaceName").toString().trimmed();
    const QString media = settings.value(INI_KEY_CONNECT_MEDIA, INI_KEY_CONNECT_MEDIA_V_WIFI).toString().trimmed();
    if (media == INI_KEY_CONNECT_MEDIA_V_WIFI)
        fpdSettingCfg.fpd_conn_media = IP_INTF_WIFI;
    else if (media == INI_KEY_CONNECT_MEDIA_V_ETH)
        fpdSettingCfg.fpd_conn_media = IP_INTF_ETHERNET;
    else
    {
        fpdSettingCfg.fpd_conn_media = IP_INTF_OTHER;
        DIY_LOG(LOG_ERROR, "探测器连接介质无效，请检查 connectMedia。");
    }

    const QString name = settings.value("fpdName").toString().trimmed();
    if (!selectFpd(name, settings.value(INI_KEY_TRIGGER_MODE, INVALID_TRIGGER_MODE).toInt()))
    {
        // 只有重新加载配置失败才清空当前选择，交互切换失败保留原型号。
        systemSettingCfg.fpdName.clear();
        systemSettingCfg.fpdWorkDir.clear();
        fpdSettingCfg.trigger = INVALID_TRIGGER_MODE;
        DIY_LOG(LOG_WARN, QString("Detector '%1' unavailable. Select a detector in system settings.").arg(name));
    }
    settings.endGroup();

    settings.beginGroup(INI_GRP_USER_SETTINGS);
    const int opt = integer(INI_KEY_CURR_EXPOSURE_OPT, DEF_CURR_EXPOSURE_OPT);
    // XML 无效时保留原配置键。有效 XML 中缺少已保存的选项时等待手动选择。
    if (!settings.contains(INI_KEY_CURR_EXPOSURE_OPT) && !exposureOptsCfg.contains(opt))
        systemSettingCfg.currExposureOpt = exposureOptsCfg.firstKey();
    else
        cfg.currExposureOpt = opt;
    const auto selected = exposureOptsCfg.constFind(cfg.currExposureOpt);
    if (selected != exposureOptsCfg.cend() && selected->type == exposure_opt_type_manual && !manualValid
            && (settings.contains(INI_KEY_CURR_EXPOSURE_OPT) || !cfg.fpdName.isEmpty()))
        cfg.currExposureOpt = -1;
    m_selectionPending = !exposureOptsCfg.contains(cfg.currExposureOpt);
    settings.endGroup();
}

// Resolve the model, work directory and trigger together. Never interpret an
// unknown or missing detector as an explicit request for controller-only mode.
bool SettingCfg::selectFpd(const QString &name, int trigger)
{
    const auto *model = fpdModels.get_fpd_minfo_from_name(name);
    if (!m_baseConfigValid || !model)
        return false;

    const QString key = model->configName();
    if (model->sid == FPD_SID_NONE)
    {
        systemSettingCfg.fpdName = key;
        systemSettingCfg.fpdWorkDir.clear();
        fpdSettingCfg.trigger = INVALID_TRIGGER_MODE;
        return true;
    }

    const QString dir = systemBaseCfg.fpdworkdirMap.value(key);
    const QStringList modes = fpdBaseCfg.fpdTriggerModeMap.value(key);
    if (dir.isEmpty() || modes.isEmpty() || fpdSettingCfg.fpd_conn_media == IP_INTF_OTHER)
        return false;

    if (trigger == INVALID_TRIGGER_MODE)
    {
        QSettings settings(SETTING_CFG_INI, QSettings::IniFormat);
        settings.beginGroup(INI_GRP_FPD_HIS);
        settings.beginGroup(key);
        trigger = settings.value(INI_KEY_TRIGGER_MODE, model->def_trigger_mdde).toInt();
    }
    // readBaseConfig only registers models with an available default mode.
    if (!modes.contains(model->trigger_mode_list.key(trigger)))
        trigger = model->def_trigger_mdde;

    systemSettingCfg.fpdName = key;
    systemSettingCfg.fpdWorkDir = dir;
    fpdSettingCfg.trigger = trigger;
    return true;
}

fpd_model_info_t *SettingCfg::currentFpdModel() const
{
    return m_baseConfigValid ? fpdModels.get_fpd_minfo_from_name(systemSettingCfg.fpdName) : nullptr;
}

/**
 * @brief SettingCfg::writeSettingConfig 写入data/settingCfg.ini文件中的数据
 * @param ssc 系统设置
 * @param fsc 探测器设置
 */
void SettingCfg::writeSettingConfig(SystemSettingCfg * ssc, FpdSettingCfg * fsc){
    if (!m_baseConfigValid || m_selectionPending)
        return;
    QSettings settings(SETTING_CFG_INI, QSettings::IniFormat);
    if(ssc)
    {
        settings.beginGroup("System");
        settings.setValue("sleepTime", ssc->sleepTime);
        settings.setValue("shutdownTime", ssc->shutdownTime);
        settings.setValue("imageDir", ssc->imageDir);
        settings.setValue("hvCtrlIntfName", ssc->hvCtrlIntfName);
        settings.endGroup();

        settings.beginGroup("RtuSerial");
        settings.setValue("serialParity", ssc->serialParity);
        settings.setValue("serialBaudRate", ssc->serialBaudRate);
        settings.setValue("serialDataBits", ssc->serialDataBits);
        settings.setValue("serialStopBits", ssc->serialStopBits);
        settings.setValue("timeout", ssc->timeout);
        settings.setValue("numberOfRetries", ssc->numberOfRetries);
        settings.setValue("serverAddress", ssc->serverAddress);
        settings.setValue("exposureTimeIndex", ssc->exposureTimeIndex);
        settings.setValue(INI_KEY_RTUSERIAL_TUBE_VOL, ssc->tubeVol);
        settings.setValue(INI_KEY_RTUSERIAL_TUBE_AMT, ssc->tubeAmt);
        settings.endGroup();


        settings.beginGroup(INI_GRP_MB_TCP_CLIENT);
        settings.setValue(INI_KEY_MB_TCP_IP_ADDR, ssc->mb_tcp_ip_addr);
        settings.setValue(INI_KEY_MB_TCP_PORT, ssc->mb_tcp_port);
        settings.endGroup();

        settings.beginGroup(INI_GRP_USER_SETTINGS);
        settings.setValue(INI_KEY_CURR_EXPOSURE_OPT, ssc->currExposureOpt);
        settings.endGroup();
    }
    // An unrelated settings save must not overwrite an unrecognized detector.
    if (systemSettingCfg.fpdName.isEmpty())
        return;
    settings.beginGroup("Fpd");
    if (ssc)
    {
        settings.setValue("fpdName", ssc->fpdName);
        settings.setValue("fpdWorkDir", ssc->fpdWorkDir);
    }
    if(fsc)
    {
        settings.setValue(INI_KEY_TRIGGER_MODE, fsc->trigger);
        settings.setValue("interfaceName", fsc->interfaceName);
        if (fsc->fpd_conn_media != IP_INTF_OTHER)
            settings.setValue(INI_KEY_CONNECT_MEDIA, fsc->fpd_conn_media == IP_INTF_WIFI
                              ? INI_KEY_CONNECT_MEDIA_V_WIFI : INI_KEY_CONNECT_MEDIA_V_ETH);
    }
    settings.endGroup();

    if (fsc && fsc->trigger != INVALID_TRIGGER_MODE)
    {
        settings.beginGroup(INI_GRP_FPD_HIS);
        settings.beginGroup(systemSettingCfg.fpdName);
        settings.setValue(INI_KEY_TRIGGER_MODE, fsc->trigger);
    }
}

/**
 * @brief SettingCfg::getSystemSettingCfg 获得系统设置的配置信息
 * @return
 */
SystemSettingCfg &SettingCfg::getSystemSettingCfg(){
    return systemSettingCfg;
}


/**
 * @brief SettingCfg::getFpdSettingCfg 获取探测器设置的配置信息
 * @return
 */
FpdSettingCfg &SettingCfg::getFpdSettingCfg(){
    return fpdSettingCfg;
}

static const char* DEF_EXPOSURE_OPTS_0_TITLE = "高";
static const int DEF_EXPOSURE_OPTS_0_VOL = MAX_TUBE_VOL;
static const int DEF_EXPOSURE_OPTS_0_AMT = MAX_TUBE_AMT;
static const int DEF_EXPOSURE_OPTS_0_DURA = MAX_EXPOSURE_DURA_STEP - 1;

static const char* DEF_EXPOSURE_OPTS_1_TITLE = "中";
static const int DEF_EXPOSURE_OPTS_1_VOL = MAX_TUBE_VOL;
static const int DEF_EXPOSURE_OPTS_1_AMT = DEF_TUBE_AMT;
static const int DEF_EXPOSURE_OPTS_1_DURA = MAX_EXPOSURE_DURA_STEP - 1;

static const char* DEF_EXPOSURE_OPTS_2_TITLE = "低";
static const int DEF_EXPOSURE_OPTS_2_VOL = 60; //be caful to adjust it according to MAX/MIN_TUBE_VOL
static const int DEF_EXPOSURE_OPTS_2_AMT = 1000; //be caful to adjust it according to MAX/MIN_TUBE_AMT
static const int DEF_EXPOSURE_OPTS_2_DURA = 6; //be caful to adjust it according to MAX_EXPOSURE_DURA_STEP

static const char* DEF_EXPOSURE_OPTS_3_TITLE = "手动设置";

void SettingCfg::construct_default_exposure_opts()
{
    static exposure_opt_item_t def_exposure_opts[] =
    {
        {exposure_opt_type_auto, DEF_EXPOSURE_OPTS_0_TITLE, 0,
        DEF_EXPOSURE_OPTS_0_VOL, DEF_EXPOSURE_OPTS_0_AMT, DEF_EXPOSURE_OPTS_0_DURA},

        {exposure_opt_type_auto, DEF_EXPOSURE_OPTS_1_TITLE, 1,
        DEF_EXPOSURE_OPTS_1_VOL, DEF_EXPOSURE_OPTS_1_AMT, DEF_EXPOSURE_OPTS_1_DURA},

        {exposure_opt_type_auto, DEF_EXPOSURE_OPTS_2_TITLE, 2,
        DEF_EXPOSURE_OPTS_2_VOL, DEF_EXPOSURE_OPTS_2_AMT, DEF_EXPOSURE_OPTS_2_DURA},

        {exposure_opt_type_manual, DEF_EXPOSURE_OPTS_3_TITLE, 3,
        DEF_EXPOSURE_OPTS_0_VOL, DEF_EXPOSURE_OPTS_0_AMT, DEF_EXPOSURE_OPTS_0_DURA},
    };

    for (const auto &item : def_exposure_opts)
        exposureOptsCfg.insert(item.idx, item);
}

/**
 * @brief SettingCfg::readBaseConfig 读取data/base.xml文件中的数据
 */
void SettingCfg::readBaseConfig(){
    m_baseConfigValid = false;
    QDomDocument doc;
    QFile file("data/base.xml");
    systemBaseCfg.fpdworkdirMap.clear();
    fpdBaseCfg.fpdTriggerModeMap.clear();
    fpdBaseCfg.fpdHostIp.clear();
    exposureOptsCfg.clear();
    if (!file.open(QIODevice::ReadOnly) || !doc.setContent(&file)
            || doc.documentElement().tagName() != "base")
    {
        DIY_LOG(LOG_ERROR, "无法读取或解析 data/base.xml，默认选项仅用于显示。");
        construct_default_exposure_opts();
        return;
    }
    const auto fpds = doc.documentElement().firstChildElement("fpds");
    for (auto fpd = fpds.firstChildElement("fpd"); !fpd.isNull(); fpd = fpd.nextSiblingElement("fpd"))
    {
        const QString name = fpd.firstChildElement("fpdname").text().trimmed();
        const auto *model = fpdModels.get_fpd_minfo_from_name(name);
        if (!model || model->sid != FPD_SID_PZM_STATIC)
            continue;

        const QString dir = fpd.firstChildElement("fpdworkdir").text().trimmed();
        const QString ip = fpd.firstChildElement(TAG_HOST_IP).text().trimmed();
        const QHostAddress address(ip);
        const QString key = model->configName();
        QStringList modes;
        for (const auto &mode : fpd.firstChildElement("fpdtriggermode").text().split('/'))
        {
            if (model->trigger_mode_list.value(mode.trimmed(), INVALID_TRIGGER_MODE) == PZM_TRIGGER_MODE_AED)
                modes << mode.trimmed();
        }
        if (dir.isEmpty() || modes.isEmpty() || systemBaseCfg.fpdworkdirMap.contains(key)
                || address.protocol() != QAbstractSocket::IPv4Protocol || address.toString() != ip
                || address.isMulticast() || address.isLoopback() || address == QHostAddress::AnyIPv4
                || address == QHostAddress::Broadcast)
        {
            DIY_LOG(LOG_WARN, QString("忽略无效或重复的探测器配置 %1").arg(key));
            continue;
        }

        systemBaseCfg.fpdworkdirMap.insert(key, dir);
        fpdBaseCfg.fpdTriggerModeMap.insert(key, modes);
        fpdBaseCfg.fpdHostIp.insert(key, ip);
    }
    fpdModels.fill_host_ip_info_from_cfg(fpdBaseCfg.fpdHostIp);

    read_exposure_opts_cfg(doc);
}

void SettingCfg::read_exposure_opts_cfg(QDomDocument &doc)
{
    const auto opts = doc.documentElement().firstChildElement(TAG_STR_EXPOSURE_OPTS);
    for (auto opt = opts.firstChildElement(TAG_STR_OPT); !opt.isNull(); opt = opt.nextSiblingElement(TAG_STR_OPT))
    {
        auto number = [&opt](const char *tag) {
            bool ok;
            const int value = opt.firstChildElement(tag).text().toInt(&ok);
            return ok ? value : -1;
        };
        const int type = number(TAG_STR_TYPE);
        if (type != exposure_opt_type_auto && type != exposure_opt_type_manual)
            continue;

        exposure_opt_item_t item = {
            static_cast<exposure_opt_type_t>(type), opt.firstChildElement(TAG_STR_TITLE).text().trimmed(),
            number(TAG_STR_IDX), number(TAG_STR_TUBE_VOL), number(TAG_STR_TUBE_AMT), number(TAG_STR_DURATION)
        };
        if (!check_exposure_opt_value(item) || exposureOptsCfg.contains(item.idx))
        {
            DIY_LOG(LOG_WARN, "忽略无效或重复的曝光选项。");
            continue;
        }
        exposureOptsCfg.insert(item.idx, item);
    }
    m_baseConfigValid = !exposureOptsCfg.isEmpty();
    if (!m_baseConfigValid)
    {
        DIY_LOG(LOG_WARN, "无有效曝光选项，使用默认值。");
        construct_default_exposure_opts();
    }
}

const exposure_opts_t& SettingCfg::getExposureOptsCfg() const
{
    return exposureOptsCfg;
}

/**
 * @brief SettingCfg::getSystemBaseCfg 获得系统设置中的基础信息
 * @return
 */
SystemBaseCfg& SettingCfg::getSystemBaseCfg(){
    return systemBaseCfg;
}

/**
 * @brief SettingCfg::getFpdBaseCfg 获得探测器设置中的基础数据
 * @return
 */
FpdBaseCfg& SettingCfg::getFpdBaseCfg(){
    return fpdBaseCfg;
}


QString SettingCfg::fpd_name_internal_to_ui(const QString &name)
{
    if(name == FPD_NAME_NONE_INTERNAL_STR)
    {
        return FPD_NAME_NONE_UI_STR;
    }
    else
    {
        return name;
    }
}

QString SettingCfg::fpd_name_ui_to_internal(const QString &name)
{
    if(name == FPD_NAME_NONE_UI_STR)
    {
        return FPD_NAME_NONE_INTERNAL_STR;
    }
    else
    {
        return name;
    }
}
