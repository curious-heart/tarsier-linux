#include "fpdmodels.h"
#include "logger.h"

/*
 * All supported FPD models info.
*/

static const char* FPD_MFG_PZM = "PZM"; //品臻
static const char* PZM_MODEL_4343Z = "4343Z";
static const char* PZM_MODEL_3543Z = "3543Z";

static const char* FPD_MFG_NONE = "None";
static const char* FPD_MODEL_NONE = FPD_MFG_NONE;
const char* FPD_NAME_NONE_UI_STR = "无";
const char* FPD_NAME_NONE_INTERNAL_STR = FPD_MFG_NONE;

CFpdModels::CFpdModels()
{
    setup_fpd_model_list();
}

CFpdModels::~CFpdModels()
{
    clear_fpd_model_list();
}

void CFpdModels::setup_fpd_model_list()
{
    /*Set fpd information according to series.*/
    fpd_model_info_t* info;
    clear_fpd_model_list();

    /*None----------------------------------------*/
    info = new(fpd_model_info_t);
    if(info)
    {
        info->sid = FPD_SID_NONE;
        info->mfg = FPD_MFG_NONE;
        info->model = FPD_MODEL_NONE;
        info->api_lib_pfn = "";
        info->cfg_file_pth = "";
        info->log_file_pth = "";
        info->tpl_file_pth = "";
        info->img_file_pth = "";
        info->img_file_ext = "";
        info->img_info = {0, 0, 0};
        info->trigger_mode_list.clear();
        info->def_trigger_mdde = INVALID_TRIGGER_MODE;
        info->host_ip = "";
        m_fpd_model_info_list.insert(FPD_MODEL_NONE, info);
    }

    /*PZM----------------------------------------*/
    static const char* TRIGGER_MODE_AED = "AED";
    static const char* TRIGGER_MODE_HST = "HST";
    static const char* PZM_API_LIB_PFN = "pzm/sdk_4.4.1/ComApi/x64/libComApi.so.1";
    static const char* PZM_CFG_FILE_PTH = "pzm/sdk_4.4.1";
    static const char* PZM_LOG_FILE_PTH = "pzm_sdk_log";
    static const char* PZM_TPL_FILE_PTH = "pzm/tpl_path";
    static const char* PZM_IMG_FILE_PTH = "pzm/img_path";
    static const char* PZM_IMG_FILE_EXT = ".aof";
    info = new(fpd_model_info_t);
    if(info)
    {//4343Z
        info->sid = FPD_SID_PZM_STATIC;
        info->mfg = FPD_MFG_PZM;
        info->model = PZM_MODEL_4343Z;
        info->api_lib_pfn = PZM_API_LIB_PFN;
        info->cfg_file_pth = PZM_CFG_FILE_PTH;
        info->log_file_pth = QString(log_dir_str) + "/" + PZM_LOG_FILE_PTH;
        info->tpl_file_pth = PZM_TPL_FILE_PTH;
        info->img_file_pth = PZM_IMG_FILE_PTH;
        info->img_file_ext = PZM_IMG_FILE_EXT;
        info->img_info = {IMG_PIX_NORM_17I_43CM_L2, IMG_PIX_NORM_17I_43CM_L2, IMG_BITS_DEP_NORM};
        info->trigger_mode_list.insert(TRIGGER_MODE_AED, PZM_TRIGGER_MODE_AED);
        info->trigger_mode_list.insert(TRIGGER_MODE_HST, PZM_TRIGGER_MODE_HST);
        info->def_trigger_mdde = PZM_TRIGGER_MODE_AED;
        info->host_ip = "";

        m_fpd_model_info_list.insert(PZM_MODEL_4343Z, info);
    }
    info = new(fpd_model_info_t);
    if(info)
    {//3543Z
        info->sid = FPD_SID_PZM_STATIC;
        info->mfg = FPD_MFG_PZM;
        info->model = PZM_MODEL_3543Z;
        info->api_lib_pfn = PZM_API_LIB_PFN;
        info->cfg_file_pth = PZM_CFG_FILE_PTH;
        info->log_file_pth = QString(log_dir_str) + "/" + PZM_LOG_FILE_PTH;
        info->tpl_file_pth = PZM_TPL_FILE_PTH;
        info->img_file_pth = PZM_IMG_FILE_PTH;
        info->img_file_ext = PZM_IMG_FILE_EXT;
        info->img_info = {IMG_PIX_NORM_14I_35CM_L2, IMG_PIX_NORM_17I_43CM_L2, IMG_BITS_DEP_NORM};
        info->trigger_mode_list.insert(TRIGGER_MODE_AED, PZM_TRIGGER_MODE_AED);
        info->trigger_mode_list.insert(TRIGGER_MODE_HST, PZM_TRIGGER_MODE_HST);
        info->def_trigger_mdde = PZM_TRIGGER_MODE_AED;
        info->host_ip = "";

        m_fpd_model_info_list.insert(PZM_MODEL_3543Z, info);
    }
}

/*
 * the host ip info here is not used actually, just record it for info complement...
 * we use the host ip infro directly from cfg file.
*/
void CFpdModels::fill_host_ip_info_from_cfg(const QMap<QString, QString>& fpd_name_host_ip_map)
{
    QMap<QString, QString>::const_iterator it;
    fpd_model_info_t * model_info;
    for(it = fpd_name_host_ip_map.begin(); it != fpd_name_host_ip_map.end(); ++it)
    {
        model_info = get_fpd_minfo_from_name(it.key());
        if(model_info)
        {
            model_info->host_ip = it.value();
        }
    }
}

void CFpdModels::clear_fpd_model_list()
{
    fpd_model_info_list_t::iterator it = m_fpd_model_info_list.begin();

    while(it != m_fpd_model_info_list.end())
    {
        delete it.value();
        ++it;
    }
    m_fpd_model_info_list.clear();
}

fpd_model_info_t* CFpdModels::get_fpd_minfo_from_name(const QString &name) const
{
    // The XML and INI use the full name. Also accept an exact short model number.
    for (auto *info : m_fpd_model_info_list)
    {
        if (name == info->model || name == info->configName())
            return info;
    }
    return nullptr;
}
