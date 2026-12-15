#ifndef PZM_FPD_H
#define PZM_FPD_H

#include "common_tool_func.h"
#include "pzm_api.h"
#include "../fpdmodels.h"
#include <QObject>
#include <QLibrary>

#define PZM_SN_LEN (32)

class CPZM_Fpd: public QObject
{
    Q_OBJECT
public:
    /*model can't be nullptr when constructing.*/
    CPZM_Fpd(QObject *parent = nullptr, fpd_model_info_t* model = nullptr,
             ip_intf_type_t intf = IP_INTF_WIFI);
    ~CPZM_Fpd();
    bool library_loaded() {return m_lib_loaded;}
    bool connect_to_fpd(fpd_model_info_t* model, ip_intf_type_t intf = IP_INTF_WIFI);
    bool disconnect_from_fpd(fpd_model_info_t* model);
    bool start_aed_acquiring();
    bool pzm_fpd_obj_init_ok();
    bool pzm_ip_set_ok();
    bool pzm_get_fpd_batt(int *bat_remain, int* bat_full);
    int get_fpd_used_if_idx() {return m_fpd_used_if_idx;}

    /*Callback functions*/
    static BOOL FuncLinkCallBack(INT16 nEvent); /*EVENT_LINKUP*/
    static BOOL FuncLinkexCallBack(INT16 npara); /*EVENT_LINKUPEX*/
    static BOOL FuncBreakCallBack(INT16 npara); /*EVENT_LINKDOWNEX*/
    static BOOL FuncBreakexCallBack(INT16 npara); /*EVENT_LINKDOWNEX*/
    static BOOL FuncHeartBeatCallBack(INT16 nEvent); /*EVENT_HEARTBEAT*/
    static BOOL FuncHeartBeatexCallBack(INT16 nEvent); /*EVENT_HEARTBEATEX*/
    static BOOL FuncImageCallBack(INT16 nEvent); /*EVENT_IMAGEVALID*/
    static BOOL FuncCmdEndCallBack(INT16 nEvent); /*EVENT_CMDEND*/
    static BOOL FuncAEDAxCallBack(INT16 nEvent); /*EVENT_AED_A1 and EVENT_AED_A2*/

private:
    bool m_obj_init_ok = false;
    bool checkNetwork(ip_intf_type_t media);
    bool m_com_opened = false;
    QLibrary *m_api_lib = nullptr;
    bool m_lib_loaded = false;
    fpd_model_info_t* m_model_info = nullptr; //this var is set by parent, so do not delete it here.
    int m_fpd_used_if_idx = -1;

    QString m_cur_fpd_sn;
    QString m_tpl_path;
    bool m_tpl_file_ready = false;

private:
    bool load_library();
    bool unload_library();
    bool resolve_lib_functions();
    bool reg_pzm_callbacks();
    bool set_cali_mode();
    bool install_tpl();
    void check_and_set_tpl();
    bool fpl_file_exists();

signals:
    void fpdErrorOccurred(QString errorInfo);
    void pzm_fpd_comm_sig(int evt, int sn_id = -1, QString sn_str = "");
    void pzm_fpd_img_received_sig(CHAR* img, int width, int height, int bit_dep);
    void pzm_fpd_batt_level_sig(int bat_remain, int bat_full);

private:
    PzmApi m_api;
};
#endif // PZM_FPD_H
