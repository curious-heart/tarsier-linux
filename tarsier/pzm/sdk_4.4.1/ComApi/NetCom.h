#pragma once
#ifndef _NET_COM_H_
#define _NET_COM_H_

typedef		unsigned int        UINT;
typedef     unsigned long		DWORD;
typedef		int                 INT32;
typedef		unsigned char		UINT8;
typedef     signed char         INT8;
typedef		unsigned short      UINT16;
typedef		unsigned int        UINT32;
typedef		char                CHAR;
typedef     int                 BOOL;
typedef		short				SHORT;
typedef		short				INT16;
typedef 	long				LONG;
typedef		unsigned char		UCHAR;
typedef		unsigned short		USHORT;
typedef     unsigned long		ULONG;
typedef		unsigned long long 	UINT64;
typedef 	int 				INT;
typedef		double				DOUBLE;

typedef BOOL ( *FP_EVENT_CALLBACK)(INT16 parameter);
typedef BOOL ( *FP_EVENT_CALLBACKEX)(INT16 parameter,INT8 index);

#undef FALSE
#undef TRUE
#undef NULL

#define FALSE   0
#define TRUE    1
#define NULL    0

#define CONNECT_WIFI          (CHAR)4
#define CONNECT_WIRE          (CHAR)5
#define CONNECT_NONE          (CHAR)0xff

#define FP_OPEND              (CHAR)1
#define FP_CLOSED             (CHAR)0

#define EVENT_LINKUP          (INT16)1//FP Attach
#define EVENT_LINKDOWN        (INT16)2//FP has disconnected
#define EVENT_BUSY            (INT16)3//The FP is busy and cannot execute the CMD
#define EVENT_CMDSTART        (INT16)4
#define EVENT_IMAGEVALID      (INT16)5//SDK receives the image
#define EVENT_CMDEND          (INT16)6
#define EVENT_READY           (INT16)7//The FP is ready to receive XRay.
#define EVENT_EXPOSE          (INT16)8//Exposure detected
#define EVENT_EXPEND          (INT16)9//Exposure has ended
#define EVENT_AED_A1          (INT16)10//AED1
#define	EVENT_AED_A2          (INT16)11//AED2
#define EVENT_AEC_STOP		  (INT16)12//Aec stop
#define EVENT_OFFSETDONE	  (INT16)13
#define EVENT_XWINEND		  (INT16)14
#define	EVENT_AED_PREP_DONE   (INT16)15//The offset is done in the AED.
#define EVENT_INFO_MODIFIED	  (INT16)16 //INFO of FP is modified.
#define EVENT_LicenseOK		  (INT16)17
#define EVENT_LicenseSnErr	  (INT16)18
#define EVENT_LicenseTypeErr  (INT16)19

#define	EVENT_HEARTBEAT       (INT16)20//HEARTBEAT
#define EVENT_CalInterrupt    (INT16)21

#define EVENT_LINKUPEX        (INT16)26
#define EVENT_LINKDOWNEX      (INT16)27
#define EVENT_HEARTBEATEX     (INT16)28

#define EVENT_UPLOADFILESTEP  (INT16)30
#define EVENT_IMAGESTART      (INT16)50
#define	EVENT_IMAGEEND        (INT16)51
#define EVENT_BATTLOW1        (INT16)52
#define	EVENT_BATTLOW2        (INT16)53
#define EVENT_NETWORKBUSY	  (INT16)54
#define EVENT_ErrDDRFULL      (INT16)98
#define EVENT_ImageFrameLost  (INT16)99
#define EVENT_TrigErr         (INT16)100

#define BINNING_1x1           (UCHAR)0
#define BINNING_2x2           (UCHAR)1
#define BINNING_3x3           (UCHAR)2
#define BINNING_4x4           (UCHAR)3
#define BINNING_6x6           (UCHAR)4
#define BINNING_8x8           (UCHAR)5

#define FP_TPL_1x1 (UCHAR)0x01
#define FP_TPL_2x2 (UCHAR)0x02
#define FP_TPL_3x3 (UCHAR)0x03
#define FP_TPL_4x4 (UCHAR)0x04
#define FP_TPL_6x6 (UCHAR)0x05
#define FP_TPL_8x8 (UCHAR)0x06

#define IMG_CALIB_RAW         (CHAR)0x00
#define IMG_CALIB_OFFSET      (CHAR)0x01
#define IMG_CALIB_GAIN        (CHAR)0x02
#define IMG_CALIB_DEFECT      (CHAR)0x04

#define STATUS_NULL           (CHAR)0
#define STATUS_IDLE           (CHAR)0x01
#define STATUS_HST            (CHAR)0x02
#define STATUS_AED1           (CHAR)0x03
#define STATUS_AED2           (CHAR)0x04
#define STATUS_RECOVER		  (CHAR)0x05
#define STATUS_OLAED1		  (CHAR)0x06
#define STATUS_OLAED2		  (CHAR)0x07
#define STATUS_CBCT           (CHAR)0x08
#define STATUS_DST		      (CHAR)0x09
#define STATUS_CBCT2          (CHAR)0x0a

#define COM_SUCCESS            (INT32)1000
#define COM_INIT_FAIL          (INT32)1001
#define COM_NO_TPL             (INT32)1002
#define COM_FP_BUSY            (INT32)1003
#define COM_LK_BREAK           (INT32)1004
#define COM_LK_ERR             (INT32)1005
#define COM_TIMEOUT            (INT32)1006
#define COM_TP_ALARM           (INT32)1007

#define FP_TYPE_ERR            (UCHAR)10
#define FP_TYPE_3543           (UCHAR)11
#define FP_TYPE_4343           (UCHAR)12
#define FP_TYPE_1723           (UCHAR)13
#define FP_TYPE_3030           (UCHAR)14
#define FP_TYPE_2925           (UCHAR)15
#define FP_TYPE_A843           (UCHAR)16
#define FP_TYPE_1613		   (UCHAR)17
#define FP_TYPE_3543B          (UCHAR)18
#define FP_TYPE_4343ZF         (UCHAR)19
#define FP_TYPE_3543ZF         (UCHAR)20
#define FP_TYPE_3025ZF         (UCHAR)21
#define FP_TYPE_6543           (UCHAR)22
#define FP_TYPE_2121           (UCHAR)23
#define FP_TYPE_6561           (UCHAR)24
#define FP_TYPE_4386           (UCHAR)25
#define FP_TYPE_4365           (UCHAR)26
#define FP_TYPE_6557		   (UCHAR)27
#define FP_TYPE_4314		   (UCHAR)28
#define FP_TYPE_1917		   (UCHAR)29
#define FP_TYPE_2929		   (UCHAR)30
#define FP_TYPE_2417		   (UCHAR)31
#define FP_TYPE_3543ZB         (UCHAR)32
#define FP_TYPE_2417Z          (UCHAR)33
#define FP_TYPE_1313           (UCHAR)34
#define FP_TYPE_C243           (UCHAR)35

#define FP_COMPATIBLE_VER      (CHAR)1
#define ZM_COMPATIBLE_VER      (CHAR)2
#define ERR_COMPATIBLE_VER      (CHAR)0xFF

#define MAX_CONF_SIZE                   0x100
#define META_DATA_LEN                   40
#define SHOCK_REC_NUM                   50

#define AEC_NUM_1  (CHAR)0x01
#define AEC_NUM_2  (CHAR)0x02
#define AEC_NUM_3  (CHAR)0x04
#define AEC_NUM_4  (CHAR)0x08
#define AEC_NUM_5  (CHAR)0x10

#ifdef _WIN32
#define COM_API __declspec(dllexport)
#else
#define COM_API __attribute__((visibility("default")))
#endif

typedef struct 
{
	UINT16  usRow;
	UINT16  usCol;
	UINT16  usPix ;
	UINT16  usType ;
}TImageMode,*pTImageMode;

typedef struct
{
	UINT16  usTopRowShift;
	UINT16  usLeftColShift;
	UINT16  usBottomRowShift;
	UINT16  usRightColShift;
}TImageShiftMode, *pTImageShiftMode;

typedef struct
{
	INT16 Temp;            
	INT16 Hum;             
}TFpTempHum;
typedef struct
{
	UINT16 Remain;
	UINT16 full;
}TFpBatInfo;
typedef struct
{
	UCHAR       ucSignal_level;
	UCHAR       ucNoise_level;
	UINT16      usFrequency;
	UINT16		iMode;
	UINT16		power_level;
	INT32       iBitrates;
}TWifiStatus;

typedef struct
{
	TWifiStatus tWifiStatus;
	TFpTempHum  tFpTempHum;
	TFpBatInfo  tBatInfo1;
	TFpBatInfo  tBatInfo2;
}TFPStat;
typedef struct
{
	UINT16 Remain;
	UINT16 full;
	UINT16 cycles;
	UINT16 serialNum;		
	UINT8 partNum[16]; 
	UINT8 reserve[16];
}TFpBatInfoEx;
typedef struct
{
	TWifiStatus tWifiStatus;
	TFpTempHum  tFpTempHum;
	TFpBatInfoEx  tBatInfo1Ex;
	TFpBatInfoEx  tBatInfo2Ex;
}TFPStatex;
typedef struct
{
    UINT16 wRepeatTimes;  //set repeat
    UINT16 wCmdDelayTime;
    UINT16 wXwinTime;     //xwin

    UINT16 wAutoScrubEnable;   //NA
    UINT16 wXwinTimeH;  //NA
	UINT16 wRefreshEnable;     //0 
	
    UINT16 wXWin_g_delay;//NA
	UINT16 wPreProcessing; 
    UINT32 dwRefreshCycle;
}TFPUserCfg;

typedef struct
{
    UCHAR dwBoardSn[32];       //PSN
	UCHAR dwMcuVer[16];
    UCHAR dwFpgaVer[16];       //FPGA version
    UCHAR dwSwVer[16];         //CPU version
    UINT32 dwUsage;         //NA
    UINT32 dwFreeFallTimes;  //NA
    UINT32 dwExposureDose;   //NA
	UINT32  dwFpIp;    
	UCHAR  dwFpMac[6];           
    UCHAR ucConMod;           //NA
}TFPInfo;

typedef struct  
{
	UINT16 wTubeReady;
	UINT16 wFPAck;
	UINT16 wXwin;
	UINT16 wExposure;
	UINT16 wHSMODE;
//	UINT16 wPort;
    char Port[64];
	UINT16 wXwinH;
}TRBConf;

typedef struct
{
	CHAR FPPsn[32];
	UINT32 FPIP;
	CHAR connect;
	CHAR opened;
}TComFpNode;

typedef struct
{
	TComFpNode tFpNode[16];
	CHAR ncount;
}TComFpList;

typedef struct
{
    CHAR essid[64]; 
    CHAR key[64];
	CHAR channel[64]; 
}TWifiConf;

typedef struct
{
	CHAR   license;      //0:permanent  1:  Authorized permission 	
	CHAR   remainDays;   //Remaining days  0x1F mean > 30 days
	CHAR   permission;   //0:yes  1:no	
}TLicenseInfo;

typedef struct
{
	INT32 w;
	INT32 x;
	INT32 y;
	INT32 z;
}TQuaternionVectorData;
typedef struct
{
	INT32 h;
	INT32 r;
	INT32 p;
}TEulerVectorData;
typedef struct
{
	INT32 x;
	INT32 y;
	INT32 z;
}TAngularVelocityData;
typedef struct
{
	INT32 x;
	INT32 y;
	INT32 z;
}TGravityVectorData;
typedef struct
{
	TQuaternionVectorData tQuaterV; 
	TEulerVectorData tEulerV;
	TAngularVelocityData tAngVelocity;
	TGravityVectorData tGravityV;
}TMotionFeatures;
typedef struct
{
	UINT16 year;
	UINT8 mon;
	UINT8 day;
	UINT8 hour;
	UINT8 min;
    UINT8 shockLevel;  //1:1.4K   2:4.0K
}TShockDate;
typedef struct
{
	UINT16 shockCount;
	TShockDate dateInfo[SHOCK_REC_NUM];
}TShockInfo;

typedef struct
{
	UINT8 Meta[META_DATA_LEN];
}TMetaData;
typedef struct
{
	UINT8 IsOn;
	UINT32  dwIpStr;
	UINT32  dwIpEnd;
}TDhcpCfg;

#ifdef __cplusplus
extern "C" {
#endif
	COM_API BOOL COM_Init();
	COM_API BOOL COM_Uninit();
	COM_API BOOL COM_SetCfgFilePath(CHAR* path);
    COM_API BOOL COM_GetCfgFilePath(CHAR* path);
	COM_API BOOL COM_List(TComFpList* ptComFpList);
	COM_API BOOL COM_ListClr();
	COM_API BOOL COM_Open(CHAR *psn);
	COM_API BOOL COM_Close();
	COM_API BOOL COM_StopNet();
	COM_API BOOL COM_StartNet();
	COM_API BOOL COM_RegisterEvCallBack(CHAR nEvent,FP_EVENT_CALLBACK funcallback);	
	COM_API BOOL COM_SetPreCalibMode(CHAR nCalMode);
	COM_API CHAR COM_GetPreCalibMode();
	COM_API BOOL COM_SetCalibMode(CHAR nCalMode);
	COM_API CHAR COM_GetCalibMode();
	COM_API BOOL COM_HstAcq();
	COM_API BOOL COM_AedAcq();
	COM_API BOOL COM_Trigger();
	COM_API BOOL COM_Trigger2();
	COM_API BOOL COM_Prep();
	COM_API BOOL COM_Acq();
	COM_API BOOL COM_PrepAcq();
	COM_API BOOL COM_SetAcq();
	COM_API BOOL COM_ComAcq();	
	COM_API BOOL COM_ExposeReq();	
	COM_API BOOL COM_AedTrigger();
	COM_API BOOL COM_AedPrep();
	COM_API BOOL COM_Aed2Acq();
	COM_API BOOL COM_Stop();
	COM_API BOOL COM_Dst();
	COM_API BOOL COM_Dacq();
	COM_API BOOL COM_Dacqaed();
	COM_API BOOL COM_Cbct();
	COM_API BOOL COM_Cbct2();
	COM_API BOOL COM_Dexit();
	COM_API BOOL COM_Dprep();
	COM_API BOOL COM_Cprep();
	COM_API BOOL COM_Exprep();
	COM_API BOOL COM_SetConfigId(UCHAR ucConfigId);   //V2 Config ID = (0,1);
	COM_API BOOL COM_GetConfigId(UCHAR* ucConfigId);
	COM_API BOOL COM_SetModeId(UCHAR ucModeId);     //V2 Mode ID = (0 - 9)
	COM_API BOOL COM_GetModeId(UCHAR* ucModeId);
	COM_API BOOL COM_LoadFullCfg(UCHAR ucModeId);
	COM_API BOOL COM_SaveFullCfg(UCHAR ucModeId);
    COM_API BOOL COM_LoadGroupCfg(UCHAR ucModeId);
    COM_API BOOL COM_SaveGroupCfg(UCHAR ucModeId);
	COM_API BOOL COM_SetMetaData(TMetaData tMetaData);
	COM_API BOOL COM_GetMetaData(TMetaData* ptMetaData);
	COM_API BOOL COM_GetPreImg();
	COM_API BOOL COM_AedAcqOffLine();
	COM_API BOOL COM_AcqOffLineImage();
	COM_API UINT32 COM_GetNumOffLineImg();
	COM_API BOOL COM_ImgSaveStart();
	COM_API BOOL COM_ImgSaveExit();
	COM_API BOOL COM_ImgSavedRead();
	
	COM_API BOOL COM_GetImageMode(TImageMode* ptImageMode);
	COM_API BOOL COM_GetImageModeV(TImageMode* ptImageMode);
	COM_API BOOL COM_GetImageShiftMode(TImageShiftMode* ptImageShiftMode);
	COM_API BOOL COM_GetImageName(CHAR* name);
	COM_API BOOL COM_ClrImageID();
	COM_API BOOL COM_GetImageID(UINT32 *pimgID);
	COM_API BOOL COM_GetImage(CHAR* pImageBuff);
	COM_API BOOL COM_GetImageV(CHAR* pImageBuff);
    COM_API BOOL COM_GetImageOverlay(CHAR* pImageBuff);
	COM_API BOOL COM_ResetFP();	
	COM_API BOOL COM_FpTurnOff();
	COM_API INT32 COM_GetErrNo();
	COM_API BOOL COM_DhcpActivate(CHAR enableflag);
	COM_API BOOL COM_DhcpSetCfg(TDhcpCfg* tDhcpCfg);
	COM_API BOOL COM_DhcpGetCfg(TDhcpCfg* tDhcpCfg);
	COM_API BOOL COM_ImgOverlayEnable(UCHAR on);
    COM_API BOOL COM_GetImgOverlayStatus(UCHAR* pon);
    COM_API BOOL COM_SetImgOverlayNum(UINT32 OverlayNum);

	COM_API BOOL COM_SetFPConf(TFPUserCfg* ptFpUserCfg);
	COM_API BOOL COM_GetFPConf(TFPUserCfg* ptFpUserCfg);
	COM_API BOOL COM_SetRBConf(TRBConf* ptRbConf);
	COM_API BOOL COM_GetRBConf(TRBConf* ptRbConf);
	COM_API BOOL COM_SetWifiMode(CHAR ApMode);
	COM_API CHAR COM_GetWifiMode();
	COM_API BOOL COM_SetWifiConf(TWifiConf* ptWifiConf);
	COM_API BOOL COM_GetWifiConf(TWifiConf* ptWifiConf);
	COM_API BOOL COM_SetWifiConfig(TWifiConf* ptWifiConfAp, TWifiConf* ptWifiConfSta);
	COM_API BOOL COM_GetWifiConfig(TWifiConf* ptWifiConfAp, TWifiConf* ptWifiConfSta);
	COM_API BOOL COM_SetWifiCountry(CHAR* pCountry);
	COM_API BOOL COM_GetWifiCountry(CHAR* pCountry);
	COM_API BOOL COM_SetApEssid(CHAR* pessid);
	COM_API BOOL COM_GetApEssid(CHAR* pessid);
	COM_API BOOL COM_DefFPConf();
	COM_API BOOL COM_DefFPTpl();
	COM_API BOOL COM_SetXwin(UINT32 xwin);
	COM_API BOOL COM_GetXwin(UINT32* xwin);
	COM_API BOOL COM_SetXwin_us(UINT32 xwin_us);
	COM_API BOOL COM_GetXwin_us(UINT32* pxwin_us);
	COM_API BOOL COM_SetTrailTime(USHORT msec);
    COM_API BOOL COM_SetDynamicPara(UINT32 xwin, UINT16 repeat, UCHAR binMode, CHAR sync);
    COM_API BOOL COM_GetDynamicPara(UINT32* pxwin, UINT16* prepeat, UCHAR* pbinMode, CHAR* psync);
    COM_API BOOL COM_SetBinningMode(UCHAR cbinningMode);
    COM_API BOOL COM_GetBinningMode(UCHAR* cbinningMode);
    COM_API BOOL COM_SetDynamicFps(UINT32 fps100Set);
    COM_API BOOL COM_GetDynamicFps(UINT32* pfps100);
    COM_API BOOL COM_SetDyncParaEnd();
	COM_API BOOL COM_SetRoiPara(USHORT startRow, USHORT endRow, USHORT startCol, USHORT endCol);
	COM_API BOOL COM_GetRoiPara(USHORT* startRow, USHORT* endRow, USHORT* startCol, USHORT* endCol);	
    COM_API BOOL COM_SetIfsRef(UCHAR cbinningMode, UCHAR cIfs, UCHAR cRef);
    COM_API BOOL COM_GetIfsRef(UCHAR cbinningMode, UCHAR* cIfs, UCHAR* cRef);
    COM_API BOOL COM_SetGainValue(UCHAR cbinningMode, UCHAR ucGain);
    COM_API BOOL COM_GetGainValue(UCHAR cbinningMode, UCHAR* ucGain);
	COM_API BOOL COM_SetFpIpNetmask(UINT32 Ip,UINT32 netmask);
	COM_API BOOL COM_GetFpIpNetmask(UINT32* pIp, UINT32* pnetmask);
	COM_API BOOL COM_SetSenValue(USHORT senValue,CHAR* ppassword);
	COM_API BOOL COM_GetSenValue(USHORT* psenValue);
	COM_API BOOL COM_SetClientSn(CHAR* pClientSn, CHAR* ppassword);
	COM_API BOOL COM_GetClientSn(CHAR* pClientSn);
	COM_API BOOL COM_SetClientPn(CHAR* pClientPn, CHAR* ppassword);
	COM_API BOOL COM_GetClientPn(CHAR* pClientPn);
	COM_API BOOL COM_SetNickname(CHAR* pNickname);
	COM_API BOOL COM_GetNickname(CHAR* pNickname);
	COM_API BOOL COM_SetExtBattDefaultCapacity(int iCapacity);
	COM_API BOOL COM_GetExtBattDefaultCapacity(int* piCapacity);
	COM_API BOOL COM_SetAecEnable(UINT16 aecGroup);
	COM_API BOOL COM_SetAecThreshold(CHAR aecNum,UINT16 valueset);
	COM_API BOOL COM_GetInfoModified(CHAR* pInfo);
	COM_API BOOL COM_SetImgAverageNum(UINT16 setvalue);
    COM_API BOOL COM_SetOffsetAverageNum(CHAR setvalue);
    COM_API BOOL COM_GetOffsetAverageNum(CHAR* psetvalue);
	COM_API BOOL COM_GetFPPnandSn(CHAR* pPnSn);
	COM_API BOOL COM_SetSdkLogLevel(UCHAR sdklevel);
	COM_API BOOL COM_GetSdkLogLevel(UCHAR* psdklevel);

	COM_API BOOL COM_GetFPsn(CHAR* psn);
	COM_API CHAR COM_GetFPCurStatus();
	COM_API CHAR COM_GetFPWireState();
	COM_API UINT32 COM_GetFpPowerMode();
	COM_API UCHAR COM_GetFpWorkState();
	COM_API UCHAR COM_GetFpPendingState();
	COM_API BOOL COM_ClearPendingState();
	COM_API BOOL COM_GetFPStatus(TFPStat* ptFPStat);
	COM_API BOOL COM_GetFPStatusP(TFPStatex* ptFPStatex);
	COM_API BOOL COM_GetConnectEssid(CHAR* pessid);

	COM_API BOOL COM_QuaternionActivate(CHAR enableflag);
	COM_API BOOL COM_GetFPMotionFeatures(TMotionFeatures* tMotionFeatures);
	COM_API BOOL COM_GetFPShock(TShockInfo* pShockInfo);
	COM_API BOOL COM_ClearFPShock(CHAR* ppassword);
	COM_API BOOL COM_SetPacketPauseTime(USHORT pauseT_us);
	COM_API BOOL COM_SetFpSelfStart(CHAR enableflag);
	COM_API BOOL COM_SetFpTime2TurnOffAfterDisc(UINT32 time_mins);
	COM_API BOOL COM_SetFpAutoAedOffline(CHAR enableflag);

	COM_API BOOL COM_SetAllTpl();
	COM_API BOOL COM_DownloadDefectMap(CHAR* pData);
	COM_API BOOL COM_DownloadDefectMapV(CHAR* pData);
	COM_API BOOL COM_UploadAedTOffsetTpl(CHAR* path);
	COM_API BOOL COM_DownloadAedTOffsetTpl(CHAR* path);
    COM_API BOOL COM_UploadFPZMTpl(UCHAR TplType, CHAR * Tplpath);
    COM_API BOOL COM_DownLoadFPZMTpl(UCHAR TplType= FP_TPL_1x1, CHAR * Tplpath=NULL);
	COM_API BOOL COM_SetOffsetTpl(CHAR* path);
	COM_API BOOL COM_SetGainTpl(CHAR* path);
	COM_API BOOL COM_GenOffsetTpl();
	COM_API BOOL COM_GenGainTpl();
	COM_API BOOL COM_GenDefectTpl();
	COM_API BOOL COM_CalibOffsetTpl(CHAR* pData);
	COM_API BOOL COM_CalibGainTpl(CHAR* pData);
	COM_API BOOL COM_CalibDefectTpl(CHAR* pData);
	COM_API BOOL COM_TplPathSet(CHAR* path);
	COM_API BOOL COM_TplPathGet(CHAR* path);
	COM_API BOOL COM_ImgPathSet(CHAR* path);
	COM_API BOOL COM_ImgPathGet(CHAR* path);
	COM_API BOOL COM_LogPathSet(CHAR* path);
	COM_API BOOL COM_LogPathGet(CHAR* path);
	COM_API INT32 COM_BatLow1Get();
	COM_API INT32 COM_BatLow2Get();
	COM_API BOOL COM_BatLow1Set(INT32 iBatLow);
	COM_API BOOL COM_BatLow2Set(INT32 iBatLow);
	COM_API BOOL COM_SdkLog(BOOL on);
	COM_API BOOL COM_EditDefectTpl(UINT16 x,UINT16 y,BOOL valid);
	COM_API BOOL COM_EditLineDefectTpl(UINT16 line, BOOL bRow, BOOL valid);
	COM_API BOOL COM_StartTplMakeProcess();
	COM_API BOOL COM_EndTplMakeProcess();

	COM_API BOOL COM_GetDllVer(CHAR* pcSDKVer);
	COM_API BOOL COM_GetFPInfo(TFPInfo* ptFPInfo);

	COM_API CHAR COM_GetFPType();
	COM_API BOOL COM_SetFPType(CHAR ucFpType);
	COM_API CHAR COM_GetFPCompatibleVer();

	COM_API BOOL COM_FpVerUpgrade(CHAR* pcVerPath);
	COM_API BOOL COM_FpgaVerUpgrade(CHAR* pcVerPath);
	COM_API BOOL COM_McuVerUpgrade(CHAR* pcVerPath);	

	COM_API BOOL COM_GenAEDParam();
	COM_API BOOL COM_SetAedCorrKB();
	COM_API BOOL COM_PrintLog(const char* logText);

	COM_API BOOL COM_AEDTriggerByHst();
	COM_API BOOL COM_HstTriggerPre();
	COM_API BOOL COM_AEDTriggerByHstStop();			
	COM_API BOOL COM_SetAedTOffsetTpl(CHAR* path);
	COM_API BOOL COM_CalibAedTTpl(char* pData, USHORT u16LineNum);
    COM_API BOOL COM_GetFPLicense(TLicenseInfo* tLicenseInfo,INT8 choose = 0);
	COM_API BOOL COM_SetRecoverTime(unsigned char ucTime);
	COM_API UCHAR COM_GetRecoverTime();

	//Multi FP API
    COM_API BOOL COM_SetPreCalibModeEx(CHAR nCalMode, INT8 index=-1);
    COM_API BOOL COM_HstAcqEx(INT8 index = -1);
    COM_API BOOL COM_AedAcqEx(INT8 index = -1);
    COM_API BOOL COM_TriggerEx(INT8 index = -1);
    COM_API BOOL COM_Trigger2Ex(INT8 index = -1);
    COM_API BOOL COM_PrepEx(INT8 index = -1);
    COM_API BOOL COM_AcqEx(INT8 index = -1);
    COM_API BOOL COM_PrepAcqEx(INT8 index = -1);
    COM_API BOOL COM_ExposeReqEx(INT8 index=-1);
    COM_API BOOL COM_SetAcqEx(INT8 index = -1);
    COM_API BOOL COM_StopEx(INT8 index = -1);
    COM_API BOOL COM_DstEx(INT8 index = -1);
    COM_API BOOL COM_DacqEx(INT8 index = -1);
    COM_API BOOL COM_DacqaedEx(INT8 index = -1);
    COM_API BOOL COM_CbctEx(INT8 index = -1);
    COM_API BOOL COM_Cbct2Ex(INT8 index = -1);
    COM_API BOOL COM_DexitEx(INT8 index = -1);
    COM_API BOOL COM_DprepEx(INT8 index = -1);
    COM_API BOOL COM_CprepEx(INT8 index = -1);
    COM_API BOOL COM_ExprepEx(INT8 index = -1);
    COM_API BOOL COM_AedPrepEx(INT8 index = -1);
    COM_API BOOL COM_Aed2AcqEx(INT8 index = -1);
    COM_API BOOL COM_SetConfigIdEx(UCHAR ucConfigId, INT8 index = -1);
    COM_API BOOL COM_GetConfigIdEx(UCHAR* ucConfigId, INT8 index = -1);
    COM_API BOOL COM_LoadFullCfgEx(UCHAR ucModeId, INT8 index = -1);
    COM_API BOOL COM_SaveFullCfgEx(UCHAR ucModeId, INT8 index = -1);
    COM_API BOOL COM_LoadGroupCfgEx(UCHAR ucModeId, INT8 index=-1);
    COM_API BOOL COM_SaveGroupCfgEx(UCHAR ucModeId, INT8 index = -1);
    COM_API BOOL COM_ImgSaveStartEx(INT8 index = -1);
    COM_API BOOL COM_ImgSaveExitEx(INT8 index = -1);
    COM_API BOOL COM_ImgSavedReadEx(INT8 index = -1);

	COM_API BOOL COM_RegisterEvCallBackEx(INT16 nEvent, FP_EVENT_CALLBACKEX funcallbackex);
    COM_API BOOL COM_GetImageModeEx(TImageMode* ptImageMode, INT8 index = -1);
    COM_API BOOL COM_GetImageModeVEx(TImageMode* ptImageMode, INT8 index = -1);
    COM_API BOOL COM_GetImageShiftModeEx(TImageShiftMode* ptImageShiftMode, INT8 index = -1);
    COM_API BOOL COM_GetImageNameEx(CHAR* name, INT8 index = -1);
    COM_API BOOL COM_GetImageIDEx(UINT32 *pimgID, INT8 index = -1);
    COM_API BOOL COM_GetImageEx(CHAR* pImageBuff, INT8 index = -1);
    COM_API BOOL COM_GetImageVEx(CHAR* pImageBuff, INT8 index = -1);
    COM_API BOOL COM_SetXwinEx(UINT32 xwin, INT8 index = -1);
    COM_API BOOL COM_SetXwin_usEx(UINT32 xwin_us, INT8 index = -1);
    COM_API BOOL COM_GetFPLicenseEx(TLicenseInfo* tLicenseInfo, INT8 choose = 0, INT8 index = -1);
    COM_API BOOL COM_SetMetaDataEx(TMetaData tMetaData, INT8 index = -1);
    COM_API BOOL COM_GetMetaDataEx(TMetaData* ptMetaData, INT8 index = -1);
    COM_API UCHAR COM_GetFpPendingStateEx(INT8 index = -1);
    COM_API BOOL COM_ClearPendingStateEx(INT8 index = -1);

    COM_API BOOL COM_GetFPsnEx(INT8 index, CHAR* psn);
    COM_API CHAR COM_GetFPCurStatusEx(INT8 index = -1);
    COM_API CHAR COM_GetFPWireStateEx(INT8 index = -1);
    COM_API UINT32 COM_GetFpPowerModeEx(INT8 index = -1);
    COM_API UCHAR COM_GetFpWorkStateEx(INT8 index = -1);
    COM_API BOOL COM_GetFPStatusEx(TFPStat* ptFPStat, INT8 index = -1);
    COM_API BOOL COM_GetFPStatusPEx(TFPStatex* ptFPStatex, INT8 index = -1);
    COM_API BOOL COM_GetConnectEssidEx(CHAR* pessid, INT8 index = -1);

    COM_API BOOL COM_SetDynamicParaEx(UINT32 xwin, UINT16 repeat, UCHAR binMode, CHAR sync, INT8 index = -1);
    COM_API BOOL COM_GetDynamicParaEx(UINT32* pxwin, UINT16* prepeat, UCHAR* pbinMode, CHAR* psync, INT8 index = -1);
    COM_API BOOL COM_SetBinningModeEx(UCHAR cbinningMode, INT8 index = -1);
    COM_API BOOL COM_SetDynamicFpsEx(UINT32 fps100Set, INT8 index = -1);
    COM_API BOOL COM_GetDynamicFpsEx(UINT32* pfps100, INT8 index = -1);
    COM_API BOOL COM_SetDyncParaEndEx(INT8 index = -1);
    COM_API BOOL COM_SetRoiParaEx(USHORT startRow, USHORT endRow, USHORT startCol, USHORT endCol, INT8 index = -1);
    COM_API BOOL COM_GetRoiParaEx(USHORT* startRow, USHORT* endRow, USHORT* startCol, USHORT* endCol, INT8 index = -1);
    COM_API BOOL COM_SetIfsRefEx(UCHAR cbinningMode, UCHAR cIfs, UCHAR cRef, INT8 index = -1);
    COM_API BOOL COM_GetIfsRefEx(UCHAR cbinningMode, UCHAR* cIfs, UCHAR* cRef, INT8 index = -1);
    COM_API BOOL COM_SetOffsetAverageNumEx(CHAR setvalue, INT8 index = -1);
    COM_API BOOL COM_GetOffsetAverageNumEx(CHAR* psetvalue, INT8 index = -1);

    COM_API BOOL COM_SetAllTplEx(INT8 index = -1);
    COM_API BOOL COM_SetOffsetTplEx(CHAR* path, UCHAR TplType = FP_TPL_1x1, INT8 index = -1);
    COM_API BOOL COM_SetGainTplEx(CHAR* path, UCHAR TplType = FP_TPL_1x1, INT8 index = -1);
//	COM_API BOOL COM_SetDefectTplEx(CHAR* path, CHAR TplType = FP_TPL_1x1, INT8 index = -1);
    COM_API BOOL COM_GenOffsetTplEx(UCHAR TplType = FP_TPL_1x1);
    COM_API BOOL COM_GenGainTplEx(UCHAR TplType = FP_TPL_1x1);
    COM_API BOOL COM_GenDefectTplEx(UCHAR TplType = FP_TPL_1x1);
    COM_API BOOL COM_CalibOffsetTplEx(CHAR* pData, UCHAR TplType = FP_TPL_1x1, INT8 index = -1);
    COM_API BOOL COM_CalibGainTplEx(CHAR* pData, UCHAR TplType = FP_TPL_1x1, INT8 index = -1);
    COM_API BOOL COM_CalibDefectTplEx(CHAR* pData, UCHAR TplType = FP_TPL_1x1, INT8 index = -1);
    COM_API CHAR COM_GetFPTypeEx(INT8 index = -1);
    COM_API BOOL COM_EditDefectTplEx(UINT16 x, UINT16 y, BOOL valid, UCHAR TplType = FP_TPL_1x1);
    COM_API BOOL COM_EditLineDefectTplEx(UINT16 line, BOOL bRow, BOOL valid, UCHAR TplType = FP_TPL_1x1);
    COM_API BOOL COM_SetAedTOffsetTplEx(CHAR* path, INT8 index = -1);
    COM_API BOOL COM_CalibAedTTplEx(char* pData, USHORT u16LineNum, INT8 index = -1);

    COM_API BOOL COM_GetFPUseEx(UCHAR* pUse, INT8 index = -1);
    COM_API BOOL COM_UseActiveEx(INT8 index = -1);

#ifdef __cplusplus
}
#endif

#endif

