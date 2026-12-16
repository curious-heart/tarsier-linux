#ifndef PZM_FPD_H
#define PZM_FPD_H

#include "common_tool_func.h"
#include "pzm_api.h"
#include "../fpdmodels.h"
#include <QObject>
#include <QMutex>
#include <QLibrary>

#define PZM_SN_LEN (32)

/**
 * @brief PZM SDK 4.4.1 封装。对象所属线程串行管理连接，SDK 线程可并发回调。
 *
 * model 由调用方持有，须在使用期间保持有效。构造时只保存型号并创建加载器，
 * 连接时才按 connect_to_fpd 的 intf 检查网卡。静态回调没有实例参数，
 * 同一进程同一时刻只允许一个对象占用 SDK。
 */
class CPZM_Fpd: public QObject
{
    Q_OBJECT
public:
    CPZM_Fpd(QObject *parent = nullptr, fpd_model_info_t* model = nullptr,
             ip_intf_type_t intf = IP_INTF_ETHERNET);
    ~CPZM_Fpd();

    /** 当前对象的加载标记。不能据此判断探测器在线或库已从进程卸载。 */
    bool library_loaded() {return m_lib_loaded;}

    /**
     * @brief 校验本机网络，加载库并注册回调，配置路径后执行 Init 和 Open。
     * @param intf 省略时使用 IP_INTF_ETHERNET，无线连接传 IP_INTF_WIFI。
     * @return true 表示 Open 成功。Demo 还需收到本次连接的 EVENT_LINKUP 才置为在线。
     * Open 期间可能同步回调，应预先接好信号。校正模式设置失败只记录日志。
     */
    bool connect_to_fpd(fpd_model_info_t* model, ip_intf_type_t intf = IP_INTF_ETHERNET);

    /**
     * @brief 停止接收新回调，等待在途回调结束，再按已完成步骤关闭 SDK。
     * model 仅为兼容原接口保留。禁止在直接回调中同步断开或销毁对象。
     * Close、Uninit 或卸载失败后，进程内禁止重新打开 SDK。
     */
    bool disconnect_from_fpd(fpd_model_info_t* model);

    /** 仅在已打开且状态空闲时提交 AED 采集。成功返回后仍需等待图像回调。 */
    bool start_aed_acquiring();
    /** 对象自身是否可用。构造成功时尚未调用 COM_Init。 */
    bool pzm_fpd_obj_init_ok();
    /** 最近一次连接前的本机网卡校验结果。此接口不修改 IP。 */
    bool pzm_ip_set_ok();
    /** 成功时分别输出两块电池的剩余量之和及满容量之和，至少提供一个有效输出指针。 */
    bool pzm_get_fpd_batt(int *bat_remain, int* bat_full);
    /** 最近匹配的本机网卡索引，未匹配时为 -1。 */
    int get_fpd_used_if_idx() {return m_fpd_used_if_idx;}

    // 最近一次只读校验的快照，不代表 SDK 绑定的接口。
    QString networkCheckSummary() const { return m_networkCheckSummary; }

    // SDK 回调参数为 INT16。实际注册项见 reg_pzm_callbacks，HEARTBEATEX 未注册。
    static BOOL FuncLinkCallBack(INT16 nEvent); /*EVENT_LINKUP*/
    static BOOL FuncLinkexCallBack(INT16 npara); /*EVENT_LINKUPEX*/
    static BOOL FuncBreakCallBack(INT16 npara); /*EVENT_LINKDOWN*/
    static BOOL FuncBreakexCallBack(INT16 npara); /*EVENT_LINKDOWNEX*/
    static BOOL FuncHeartBeatCallBack(INT16 nEvent); /*EVENT_HEARTBEAT*/
    static BOOL FuncHeartBeatexCallBack(INT16 nEvent); /*EVENT_HEARTBEATEX*/
    static BOOL FuncImageCallBack(INT16 nEvent); /*EVENT_IMAGEVALID*/
    static BOOL FuncCmdEndCallBack(INT16 nEvent); /*EVENT_CMDEND*/
    static BOOL FuncAEDAxCallBack(INT16 nEvent); /*EVENT_AED_A1 and EVENT_AED_A2*/

private:
    bool m_obj_init_ok = false;
    bool checkNetwork(ip_intf_type_t media);
    bool m_initialized = false;
    bool m_com_opened = false;
    QLibrary *m_api_lib = nullptr;
    bool m_lib_loaded = false;
    fpd_model_info_t* m_model_info = nullptr; // 借用型号配置
    int m_fpd_used_if_idx = -1;
    QString m_networkCheckSummary;

    QMutex m_statusMutex;
    int m_beatsUntilRefresh = 0;
    bool m_firstBeat = true;
    QString m_pendingTemplate;
    QString m_tpl_path;

    bool load_library();
    bool resolve_lib_functions();
    bool reg_pzm_callbacks();
    bool set_cali_mode();
    void install_tpl(const QString &serial);
    void check_and_set_tpl(const QString &directory);
    bool readBattery(int *remain, int *full);

signals:
    void fpdErrorOccurred(QString errorInfo);
    /** SDK 线程可能发出连接事件。界面排队处理，并按连接代次过滤迟到事件。 */
    void pzm_fpd_comm_sig(int evt, int sn_id = -1, QString sn_str = "");

    /**
     * @brief 唯一的 Qt::DirectConnection 接收者取得 img 数组所有权，最终用 delete[] 释放。
     * 在回调线程先接管缓冲并复制上下文，再向界面线程排队。禁止直接操作控件。
     * width 和 height 以像素计，bit_dep 按 8 或 16 位紧密排列容器解释。
     * 拆除连接前先排空回调。示例见 MainWindow::update_fpd_handler_on_new_model。
     */
    void pzm_fpd_img_received_sig(CHAR* img, int width, int height, int bit_dep);
    void pzm_fpd_batt_level_sig(int bat_remain, int bat_full);

private:
    PzmApi m_api;
};
#endif // PZM_FPD_H
