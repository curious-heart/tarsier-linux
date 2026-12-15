#include "pzm_fpd.h"
#include "logger.h"

#include <QDir>
#include <QMutex>
#include <QWaitCondition>
#include <limits>
#include <memory>
#include <new>

namespace {
// NetCom 回调不携带用户上下文，同一进程只允许一个实例持有 SDK。
// 生命周期操作在对象所属线程执行。锁只保护入口和计数，调用 SDK 时不持锁。
struct CallbackGate
{
    QMutex mutex;
    QWaitCondition drained;
    CPZM_Fpd *owner = nullptr;
    bool accepting = false;
    bool blocked = false;
    int active = 0;
};

CallbackGate gate;
thread_local int callbackDepth = 0;

// 每个获准进入的回调持有一个栈对象，提前返回也会递减计数。
// active 统计所有线程，callbackDepth 仅检测当前线程是否正处于回调内。
class Callback
{
    Q_DISABLE_COPY(Callback)
public:
    Callback()
    {
        QMutexLocker lock(&gate.mutex);
        if (gate.accepting)
        {
            target = gate.owner;
            ++gate.active;
            ++callbackDepth;
        }
    }
    ~Callback()
    {
        if (!target)
            return;
        QMutexLocker lock(&gate.mutex);
        --callbackDepth;
        if (--gate.active == 0)
            gate.drained.wakeAll();
    }
    CPZM_Fpd *target = nullptr;
};

const char *statusName(int status)
{
    static const char *const names[] = {
        "STATUS_NULL", "STATUS_IDLE", "STATUS_HST", "STATUS_AED1", "STATUS_AED2",
        "STATUS_RECOVER", "STATUS_OLAED1", "STATUS_OLAED2", "STATUS_CBCT",
        "STATUS_DST", "STATUS_CBCT2"
    };
    return status >= 0 && status < int(ARRAY_COUNT(names)) ? names[status] : "UNKNOWN";
}
}

CPZM_Fpd::CPZM_Fpd(QObject *parent, fpd_model_info_t* model, ip_intf_type_t intf)
    : QObject(parent), m_obj_init_ok(true), m_api_lib(new QLibrary(this)), m_model_info(model)
{
    Q_UNUSED(intf)
}

CPZM_Fpd::~CPZM_Fpd()
{
    disconnect_from_fpd(m_model_info);
}

bool CPZM_Fpd::load_library()
{
    QString err_str;
    if(!m_model_info)
    {
        return false;
    }

    m_api_lib->setFileName(QDir::current().absoluteFilePath(m_model_info->api_lib_pfn));
    if(!m_api_lib->load())
    {
        err_str = QString("PZM: Load library %1 error: %2.").arg(m_model_info->api_lib_pfn, m_api_lib->errorString());
        DIY_LOG(LOG_ERROR, err_str);
        return false;
    }
    m_lib_loaded = true;
    return true;
}

bool CPZM_Fpd::pzm_fpd_obj_init_ok()
{
    return m_obj_init_ok;
}

bool CPZM_Fpd::resolve_lib_functions()
{
    QString error;
    if (m_api.resolve(*m_api_lib, error))
        return true;

    DIY_LOG(LOG_ERROR, error);
    return false;
}

#define REGISTER_EVT_CALL_BACK(evt, cb, cb_str)\
{\
    BOOL ret;\
    ret = m_api.fn_COM_RegisterEvCallBack((evt), (cb));\
    if(!ret)\
    {\
        DIY_LOG(LOG_ERROR, QString("PZM: Register callback function error: %1").arg((cb_str)));\
        return false;\
    }\
}
bool CPZM_Fpd::reg_pzm_callbacks()
{
    REGISTER_EVT_CALL_BACK(EVENT_LINKUP, FuncLinkCallBack, "FuncLinkCallBack");
    REGISTER_EVT_CALL_BACK(EVENT_LINKUPEX, FuncLinkexCallBack, "FuncLinkexCallBack");
    REGISTER_EVT_CALL_BACK(EVENT_LINKDOWN, FuncBreakCallBack, "FuncBreakCallBack");
    REGISTER_EVT_CALL_BACK(EVENT_LINKDOWNEX, FuncBreakexCallBack, "FuncBreakexCallBack");
    REGISTER_EVT_CALL_BACK(EVENT_HEARTBEAT, FuncHeartBeatCallBack, "FuncHeartBeatCallBack");
    REGISTER_EVT_CALL_BACK(EVENT_IMAGEVALID, FuncImageCallBack, "FuncImageCallBack");
    REGISTER_EVT_CALL_BACK(EVENT_CMDEND, FuncCmdEndCallBack, "FuncCmdEndCallBack");
    REGISTER_EVT_CALL_BACK(EVENT_AED_A1, FuncAEDAxCallBack, "FuncAEDAxCallBack");
    REGISTER_EVT_CALL_BACK(EVENT_AED_A2, FuncAEDAxCallBack, "FuncAEDAxCallBack");

    return true;
}
#undef REGISTER_EVT_CALL_BACK

BOOL CPZM_Fpd::FuncLinkCallBack(INT16)
{
    Callback cb;
    auto *self = cb.target;
    if (!self)
        return FALSE;
    CHAR sn[PZM_SN_LEN + 1] = {};
    if (!self->m_api.fn_COM_GetFPsn(sn))
        return FALSE;
    sn[PZM_SN_LEN] = 0;
    const QString serial = QString::fromLatin1(sn);
    if (serial.isEmpty() || serial.contains('/') || serial == "." || serial == "..")
        return FALSE;

    emit self->pzm_fpd_comm_sig(EVENT_LINKUP, 0, serial);
    self->install_tpl(serial);
    return TRUE;
}

BOOL CPZM_Fpd::FuncLinkexCallBack(INT16 index)
{
    Callback cb;
    if (!cb.target || index < 0 || index > std::numeric_limits<INT8>::max())
        return FALSE;
    CHAR sn[PZM_SN_LEN + 1] = {};
    if (!cb.target->m_api.fn_COM_GetFPsnEx(INT8(index), sn))
        return FALSE;
    sn[PZM_SN_LEN] = 0;
    emit cb.target->pzm_fpd_comm_sig(EVENT_LINKUPEX, index, QString::fromLatin1(sn));
    return TRUE;
}

BOOL CPZM_Fpd::FuncBreakCallBack(INT16 parameter)
{
    Callback cb;
    if (!cb.target)
        return FALSE;
    // 断线后不依赖 SDK 仍能读取序列号。
    emit cb.target->pzm_fpd_comm_sig(EVENT_LINKDOWN, parameter);
    return TRUE;
}

BOOL CPZM_Fpd::FuncBreakexCallBack(INT16 index)
{
    Callback cb;
    if (!cb.target)
        return FALSE;
    emit cb.target->pzm_fpd_comm_sig(EVENT_LINKDOWNEX, index);
    return TRUE;
}

BOOL CPZM_Fpd::FuncHeartBeatCallBack(INT16)
{
    Callback cb;
    auto *self = cb.target;
    if (!self)
        return FALSE;
    QString pending;
    {
        QMutexLocker lock(&self->m_statusMutex);
        if (self->m_beatsUntilRefresh > 0)
        {
            --self->m_beatsUntilRefresh;
            return TRUE;
        }
        self->m_beatsUntilRefresh = self->m_firstBeat ? 10 : 100;
        self->m_firstBeat = false;
        pending = self->m_pendingTemplate;
    }

    TFPStat stat = {};
    if (!self->m_api.fn_COM_GetFPStatus(&stat))
        DIY_LOG(LOG_ERROR, "PZM: Get FPStatus error.");
    const int status = self->m_api.fn_COM_GetFPCurStatus();
    DIY_LOG(LOG_INFO, QString("PZM: heartbeat %1:%2").arg(status).arg(statusName(status)));
    int remain = 0, full = 0;
    if (self->readBattery(&remain, &full))
        emit self->pzm_fpd_batt_level_sig(remain, full);
    if (!pending.isEmpty())
        self->check_and_set_tpl(pending);
    return TRUE;
}

BOOL CPZM_Fpd::FuncHeartBeatexCallBack(INT16)
{
    Callback cb;
    return cb.target != nullptr;
}

BOOL CPZM_Fpd::FuncImageCallBack(INT16)
{
    Callback cb;
    auto *self = cb.target;
    if (!self)
        return FALSE;
    TImageMode mode = {};
    if (!self->m_api.fn_COM_GetImageMode(&mode))
    {
        DIY_LOG(LOG_ERROR, "PZM: GetImageMode failed.");
        return FALSE;
    }
    const int w = mode.usCol, h = mode.usRow, bits = mode.usPix;
    const int maxSide = IMG_PIX_NORM_17I_43CM_L2;
    // 仅接受两款探测器范围内的紧密排列 8/16 位容器。SDK 不提供目标缓冲长度参数。
    if (w <= 0 || h <= 0 || w > maxSide || h > maxSide || (bits != 8 && bits != 16))
    {
        DIY_LOG(LOG_ERROR, QString("PZM: unsupported image %1x%2, %3 bits").arg(w).arg(h).arg(bits));
        return FALSE;
    }
    // 这里计算的是预期长度。usPix 含义、行跨度和实际写入长度仍需厂商或实机确认。
    const qint64 bytes = qint64(w) * h * (bits / 8);
    std::unique_ptr<CHAR[]> pixels(new (std::nothrow) CHAR[bytes]());
    if (!pixels || !self->m_api.fn_COM_GetImage(pixels.get()))
    {
        DIY_LOG(LOG_ERROR, "PZM: image allocation or GetImage failed.");
        return FALSE;
    }
    if (!self->m_api.fn_COM_Stop())
        DIY_LOG(LOG_WARN, "PZM: COM_Stop failed.");
    // 主窗口的唯一直接接收者接管内存，断开信号前必须先排空回调。
    if (self->receivers(SIGNAL(pzm_fpd_img_received_sig(CHAR*,int,int,int))) != 1)
        return FALSE;
    emit self->pzm_fpd_img_received_sig(pixels.release(), w, h, bits);
    return TRUE;
}

BOOL CPZM_Fpd::FuncCmdEndCallBack(INT16)
{
    Callback cb;
    return cb.target != nullptr;
}

BOOL CPZM_Fpd::FuncAEDAxCallBack(INT16)
{
    Callback cb;
    return cb.target != nullptr;
}

bool CPZM_Fpd::set_cali_mode()
{
    static const CHAR def_cali_mode = (CHAR)(IMG_CALIB_OFFSET | IMG_CALIB_GAIN | IMG_CALIB_DEFECT);
    BOOL api_ret;
    CHAR cur_cali_mode = m_api.fn_COM_GetCalibMode();
    if(def_cali_mode == cur_cali_mode)
    {
        DIY_LOG(LOG_INFO, QString("Curr cali mode is already %1").arg((int)cur_cali_mode));
        return true;
    }
    api_ret = m_api.fn_COM_SetCalibMode(def_cali_mode);
    if(!api_ret)
    {
        DIY_LOG(LOG_WARN, QString("PZM: SetCaliMode to %1 error!").arg((int)def_cali_mode));
        return false;
    }
    DIY_LOG(LOG_INFO, QString("PZM: SetCaliMode to %1 ok!").arg((int)def_cali_mode));
    return true;
}

void CPZM_Fpd::check_and_set_tpl(const QString &directory)
{
    if (!QFile::exists(directory + "/gain.tpl"))
        return;
    if (!m_api.fn_COM_SetAllTpl())
    {
        DIY_LOG(LOG_WARN, "PZM: COM_SetAllTpl failed.");
        return;
    }
    QMutexLocker lock(&m_statusMutex);
    if (m_pendingTemplate == directory)
        m_pendingTemplate.clear();
}

void CPZM_Fpd::install_tpl(const QString &serial)
{
    QString directory = m_tpl_path + "/" + serial;
    {
        QMutexLocker lock(&m_statusMutex);
        m_pendingTemplate.clear();
    }
    // 沿用已有 gain.tpl 时跳过下载的策略。SDK 是否自动加载已有模板仍待实机确认。
    if (!mkpth_if_not_exists(directory) || QFile::exists(directory + "/gain.tpl"))
        return;
    QByteArray path = directory.toUtf8();
    if (!m_api.fn_COM_DownLoadFPZMTpl(FP_TPL_1x1, path.data()))
        DIY_LOG(LOG_WARN, "PZM: COM_DownLoadFPZMTpl failed.");
    // 异步下载，心跳继续检查尚未就绪的模板。
    {
        QMutexLocker lock(&m_statusMutex);
        m_pendingTemplate = directory;
    }
    check_and_set_tpl(directory);
}

bool CPZM_Fpd::connect_to_fpd(fpd_model_info_t* model, ip_intf_type_t intf)
{
    if (!model || m_lib_loaded || !m_obj_init_ok)
        return false;
    m_model_info = model;
    if (!checkNetwork(intf))
        return false;
    {
        QMutexLocker lock(&gate.mutex);
        if (gate.blocked || gate.owner)
        {
            const bool blocked = gate.blocked;
            lock.unlock();
            emit fpdErrorOccurred(blocked ? tr("探测器 SDK 未安全退出，请重启程序。")
                                         : tr("探测器 SDK 已被占用。"));
            return false;
        }
        gate.owner = this;
    }
    // 占用 SDK 后统一回滚。只有 Init 成功才执行 Uninit，Open 失败时不调用 Close。
    auto fail = [this, model](const QString &step) {
        const bool clean = disconnect_from_fpd(model);
        emit fpdErrorOccurred(clean ? tr("探测器连接失败：%1").arg(step)
                                    : tr("探测器连接失败：%1，SDK 清理失败，请重启程序。").arg(step));
        return false;
    };
    if (!load_library())
        return fail(tr("加载 SDK"));
    if (!resolve_lib_functions())
        return fail(tr("解析 SDK 接口"));
    if (!reg_pzm_callbacks())
        return fail(tr("注册 SDK 回调"));

    const QDir root = QDir::current();
    QByteArray config = root.absoluteFilePath(model->cfg_file_pth).toUtf8();
    if (!m_api.fn_COM_SetCfgFilePath(config.data()))
        return fail("COM_SetCfgFilePath");
    QByteArray log = root.absoluteFilePath(model->log_file_pth).toUtf8();
    if (!m_api.fn_COM_LogPathSet(log.data()))
        DIY_LOG(LOG_WARN, "PZM: COM_LogPathSet failed.");
    m_tpl_path = root.absoluteFilePath(model->tpl_file_pth);
    QByteArray tpl = m_tpl_path.toUtf8();
    if (!m_api.fn_COM_TplPathSet(tpl.data()))
        DIY_LOG(LOG_WARN, "PZM: COM_TplPathSet failed.");
    QByteArray image = root.absoluteFilePath(model->img_file_pth).toUtf8();
    if (!m_api.fn_COM_ImgPathSet(image.data()))
        DIY_LOG(LOG_WARN, "PZM: COM_ImgPathSet failed.");

    if (!m_api.fn_COM_Init())
        return fail("COM_Init");
    m_initialized = true;
    {
        // Open 可能同步发出上线事件。
        QMutexLocker lock(&gate.mutex);
        gate.accepting = true;
    }
    if (!m_api.fn_COM_Open(nullptr))
        return fail("COM_Open");
    m_com_opened = true;
    set_cali_mode();
    return true;
}

bool CPZM_Fpd::disconnect_from_fpd(fpd_model_info_t* /*model*/)
{
    {
        QMutexLocker lock(&gate.mutex);
        if (gate.owner != this)
            return m_obj_init_ok;
        // 直接接收者不能在回调内同步等待自己退出。
        if (callbackDepth)
            return false;
        gate.accepting = false;
        while (gate.active)
            gate.drained.wait(&gate.mutex);
    }

    // Close / Uninit 也可能同步回调。此处入口已关闭，不持有入口锁。
    // 等待仅覆盖已进入的回调，真实 SDK 返回后是否仍会产生迟到事件待实机验证。
    const bool closed = !m_com_opened || m_api.fn_COM_Close();
    m_com_opened = false;
    const bool uninitialized = !m_initialized || m_api.fn_COM_Uninit();
    m_initialized = false;
    m_api = PzmApi();
    bool ok = closed && uninitialized;
    if (ok && m_lib_loaded)
        ok = m_api_lib->unload();
    if (!ok)
    {
        // 厂商线程可能仍在执行，禁止卸载及进程内再次打开。
        DIY_LOG(LOG_ERROR, QString("PZM: cleanup failed (Close=%1, Uninit=%2), restart required.")
                .arg(closed).arg(uninitialized));
        m_obj_init_ok = false;
    }
    m_lib_loaded = false;
    m_pendingTemplate.clear();
    m_firstBeat = true;
    m_beatsUntilRefresh = 0;
    {
        QMutexLocker lock(&gate.mutex);
        gate.blocked = !ok;
        gate.owner = nullptr;
    }
    return ok;
}

bool CPZM_Fpd::start_aed_acquiring()
{
    if (!m_com_opened)
        return false;
    CHAR fp_curr_status;
    BOOL api_ret;

    fp_curr_status = m_api.fn_COM_GetFPCurStatus();
    bool ret = true;
    switch(fp_curr_status)
    {
        case STATUS_IDLE:
        {
            DIY_LOG(LOG_INFO, "PZM: fpd is idle, now start aed acquiring.");
            api_ret = m_api.fn_COM_AedAcq();
            if(!api_ret)
            {
                DIY_LOG(LOG_ERROR, "PZM: COM_AedAcq error!");
                ret = false;
            }
        }
        break;

        default:
        {
            DIY_LOG(LOG_ERROR,
                    QString("PZM: AedAcq works only in idle status, but current status is %1:%2.")
                    .arg((int)fp_curr_status).arg(statusName(fp_curr_status)));
            ret = false;
        }
        break;
    }

    return ret;
}

bool CPZM_Fpd::pzm_get_fpd_batt(int *bat_remain, int* bat_full)
{
    return m_com_opened && readBattery(bat_remain, bat_full);
}

bool CPZM_Fpd::readBattery(int *remain, int *full)
{
    TFPStatex state = {};
    if ((!remain && !full) || !m_api.fn_COM_GetFPStatusP(&state))
        return false;
    if (remain)
        *remain = state.tBatInfo1Ex.Remain + state.tBatInfo2Ex.Remain;
    if (full)
        *full = state.tBatInfo1Ex.full + state.tBatInfo2Ex.full;
    return true;
}
