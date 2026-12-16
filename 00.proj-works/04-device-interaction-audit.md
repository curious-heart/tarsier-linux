# Windows 与 Linux 设备交互一致性核对

2026-12-15，专项一。对照 Windows 移植前基线 `80985d6` 和 `c5db93f` 加阶段 6.4、5、7 的工作区。以下源码路径相对 `tarsier/`，行号对应本次快照。用 `git show 80985d6:tarsier/mainwindow.cpp` 等命令可查看原文。

**结论**　可沿用 Windows 已验证的主要寄存器映射、既有预设数值及 PZM 正常调用顺序作为开发参考。Linux 版改变了请求时序、异常处理、SDK 版本和部分图像处理。Windows 实机结果由用户提供，本次没有 Windows 运行抓包或 Linux 实机数据，不能证明两端实际通信完全等价。

## 1. DR 与 Modbus RTU

地址采用 Qt 传入的零基偏移。表中对应关系来自程序，不替代下位机协议。

| 核对项 | 基线与当前证据 | 分类与影响 |
| --- | --- | --- |
| 寄存器定义 | 基线与专项一快照均见 `mainwindow.cpp` 的 `Enm_Controller_Address`，二.2 后见 `dr/dr_registers.h`。逐项比较，22 项变为 21 项，唯一删除的是基线仅声明的 Poweroff 17。 | 保持一致。保留项未重排。 |
| 串口与请求 | `mycontroller.cpp` 的 ConnectionController、readData、writeData。继续使用 QModbusRtuSerialMaster 和 HoldingRegisters，正常读取与单寄存器写入对应功能码 03、06。两个版本 `data/settingCfg.ini` 的 RtuSerial 段一致。 | 保持一致。默认 9600、8N1、站号 1、请求超时 1000 ms。重试策略见下。 |
| 接口选择 | 基线默认 COM3。当前 `systemsetting.cpp` 校验短名和枚举路径，空配置待选，NIC 仍表示 TCP。 | Linux 必要适配。接口文本与站号只约束恢复记录，换口不自动认定为原设备。 |
| 预设及参数 | 基线 `mainwindow.cpp:2347–2362,2949–2961`，当前 setup_exposure_options_combox、initializeController 和 DrParameters::registerValues。两款 PZM 和 5 个选项的 XML 子项逐项一致。按地址升序写入 5 管电压、6 电流设置值、7 时间。 | 保持一致。电压和电流均直接传整数。时间按同一 17 档表从秒转毫秒。用单精度重算，截断与 qRound 在现有表中得到相同的 500 至 1300 ms，步长 50 ms。 |
| 电流单位 | `ExpoParamSettingdialog.ui` 与主窗口文件名使用 uA，基线 `settingcfg.h` 的 MIN_TUBE_AMT 注释写 mA，基线函数 writeExposuremA 的入参名又是 ua。读出 8、9 直接显示数值。 | 待确认。源码能证明数值路径一致，不能证明 6 和 9 的物理单位及比例。取得协议前不增加倍率转换。 |
| 首次同步 | 基线 ConnectionControllerAndSetting 在连接调用返回成功后即提交参数。当前 onControllerConnectStateChanged → receivedExposureStatus → initializeController 先读 11，空闲才写，并逐项核对请求编号、功能码、回显地址和值。 | 可靠性改进。三个写请求按序提交，全部确认后才放行。回显不代表实际输出已达设定值。首次读取失败不写参数。 |
| 常规状态读取 | 基线 `mainwindow.cpp:1956–1994,2364`，当前 MainWindow::startControllerMonitoring 和 DrController::startMonitoring。4 为设备状态，8 起连读两项，7 回读时间，14 电量，10 范围指示状态。 | 主要地址和周期保持一致。电量启动时读取并每分钟刷新，其余常规监测约一秒，范围状态按需。当前在参数确认后启动，操作期间暂停常规监测。 |
| 时间回读 | 基线 `mainwindow.cpp:1453–1493` 通过手动输入处理函数可能重新写三项。当前 DrController::processMonitoringReply 分流时间回读，MainWindow::applyDurationRead 对有效变化只更新本地配置和界面，无法匹配时取消确认。 | 可靠性改进。避免将旧值回写。常规回读按最接近的 10 ms 四舍五入（专项二.2 核对原宏后更正），恢复核对则要求原始值相等。 |
| 操作与状态 | 基线 ControllerExposure、onWriteControllerDataFinished 及 `mainwindow.cpp:1531–1565`，二.7.4 后见 MainWindow 的 requestExposure、statusCheckFailed 和 ExposureCoordinator 的 permissions、writeReply、takeStatusReply、observeStatus。13 的操作值保持为 2，11 非零视为忙，回零视为空闲。范围指示仍用 12。 | 正常报文语义保持一致。状态轮询从 1000 ms 改为 200 ms，当前限制同时在途的状态请求并设 30 秒总期限。忙态早于写回复、仅收到空闲、图像晚到均分别处理。实际忙态持续时间和总线负载待确认。 |
| 超时与重连 | 基线 `mycontroller.cpp:124–125` 全局使用配置重试。当前 readData、writeData、closeSession 按代次隔离，RTU 不重试，只有 TCP 普通后台读可用配置重试。 | 可靠性改进。超时或断线后不自动重放操作，不能把配置中的次数理解为 RTU 自动重发次数。 |
| 未完成记录 | 二.6 后见 `exposure/exposure_recovery.cpp` 的 controllerIdentity、ReadOnlyCheck 及 `mainwindow.cpp` 的 verifyControllerIdle、onReadControllerDataFinished。新连接先核对 11，再从 5 起连续读取 3 个设定值。 | 新增保护，待确认真实下位机是否支持该连续读及精确回读。模拟通过不能代替固件证据。核对失败保持保护，不自动补写。 |

## 2. PZM SDK 和图像

| 核对项 | 基线与当前证据 | 分类与影响 |
| --- | --- | --- |
| 动态库与 ABI | `fpdmodels.cpp`、两版 `ComApi/NetCom.h`、当前 `pzm/pzm_api.h`。Windows 4.1.16 换为 Linux 4.4.1 的 libComApi.so.1，回调参数从 WINAPI 下的 CHAR 改为 INT16，注册事件参数仍为 CHAR。 | Linux 必要适配。按新头文件声明解析 22 个必需符号。旧析构时用于日志的 COM_List 不再调用。未修改厂商文件。 |
| 网络与配置 | 基线 CPZM_Fpd 构造及连接时可设置本机地址，当前 `pzm/pzm_network.cpp` 只读校验。两个型号 host_ip 不变。两版 PCConfig.ini 的 IPAllocate 和 UDPPortStart 一致，HostIPAddr 从 192.168.11.252 变为空。 | Linux 必要适配及待确认差异。COM_Open(nullptr) 未传网卡索引。模板新增的 SynBoxMode 和 SynBoxPort 也不能单凭字段断定实际串口占用。保留厂商模板，实际配置、路由与 SDK 出口待核实。 |
| 正常连接 | 基线 `pzm/pzm_fpd.cpp:587–698`，当前 connect_to_fpd。解析、注册、配置路径、Init、Open(nullptr)、校正模式的主顺序一致。普通 LINKUP 才进入在线状态，LINKUPEX 仍不单独置在线。 | 保持一致。当前增加实例互斥、失败回滚和序列号检查。读取序列号失败、为空或不适合作目录时不再上报普通上线。 |
| 回调与掉线 | 两版 reg_pzm_callbacks 的 9 个注册项及对应事件数值一致。基线 FuncBreakCallBack、FuncBreakexCallBack 发出 LINKUP、LINKUPEX，当前发出 LINKDOWN、LINKDOWNEX。 | 可靠性改进。修正基线事件方向错误，当前主窗口断开清理并隔离旧回调。 |
| 校正、模板、心跳 | 两版 set_cali_mode 的 OFFSET、GAIN、DEFECT 标志及数值一致。install_tpl 仍按序列号查 gain.tpl，缺失时请求 1×1 模板，心跳检查完成情况。 | 正常调用意图保持一致。现版每次连接重置心跳计数，模板设置失败仍可再次检查。已有文件由 SDK 自动加载的假设、异步下载时机和实际校正效果需厂商或现场证据。 |
| 采集与清理 | 两版 start_aed_acquiring 均在正常写完成后检查 STATUS_IDLE 并调用 COM_AedAcq。当前额外检查打开状态、会话及回复有效性。disconnect_from_fpd 仍先 Close 再 Uninit。 | 可靠性改进。当前先关闭回调入口、等待进行中的回调退出，清理失败禁止进程内再次打开。模拟库不能证明真实库关闭后无迟到回调。 |
| 图像回调 | 基线 `pzm/pzm_fpd.cpp:390–434`，当前 FuncImageCallBack。均用 GetImageMode、GetImage、Stop，再交付帧。二.7.2 后应用侧归属判断见 MainWindow::receiveFrame 及 ExposureCoordinator::recordAndMatchFrame。当前仅接受范围内的紧密排列 8/16 位容器，拒绝其他位深。 | 待确认。4.4.1 的 COM_GetImage 只有目标指针参数。usPix 语义、实际字节数、行跨度、字节序和图像归属没有实机证据。不能把 14 位有效数据直接当成已验证的 16 位存储格式。 |
| 内存及原图 | 基线 `mainwindow.cpp:3060` 起按每像素两字节写 AOF。当前由唯一的直接接收者接管缓冲，FrameReceiver::post 冻结上下文并排队，MainWindow::receiveFrame 调用 FrameStorage::save。AOF 按实际容器宽度写，TIFF 保留位深。 | 可靠性改进。8 位帧不再按两字节读出；未确认帧隔离，不能以内容哈希证明物理帧来源。原图写入失败保留重试路径。 |
| 预览 | 当前 `imagelabel.cpp` 的 loadImage、set_def_WWWL、getWWWLImage 和 paintEvent。 | 有意改变显示算法。16 位灰度预览、逐行处理、纯色窗口、反色及坐标变换见阶段 7。显示像素不要求与旧版逐点相同，原图另行核对。 |

## 3. 复测与交付边界

本次以 Git 源码、两个版本的厂商头文件和仓库配置模板进行对照。模板不代表此前 Windows 实机的实际运行配置。未编译或执行 Windows 程序。按[环境记录](01-environment.md)使用阶段 7 构建产物重跑以下专项，合计 48 项通过，含各套初始化与清理。未重新统计为新增用例。

```bash
(
  set -e
  cd build/stage7/full
  export QT_QPA_PLATFORM=offscreen
  (cd mainwindow && timeout 45 ./tst_mainwindow parameterConfirmation parameterTimeout oldRepliesAfterReconnect busyBeforeWriteReply statusBeforeWriteReply timeoutAndLateEvent frameBeforeIdleAndDuplicate packedFrame currentFrameStorageFailure)
  (cd mycontroller && timeout 45 ./tst_mycontroller serialOpenFailure serialHangup serialQueueAborted)
  (cd mainwindowcontroller && timeout 45 ./tst_mainwindowcontroller serialEthernet serialRecovery)
  (cd pzmlifecycle && timeout 45 ./tst_pzmlifecycle)
  (cd pzmapi && timeout 45 ./tst_pzmapi)
)
```

后续模块整理应保留已验证的数值映射、请求代次、手动恢复、回调所有权和原图保护。合作方文档中优先标出三项未决问题：电流单位及固件回读能力、SDK 实际网络路径、图像缓冲契约。离线开发可以继续，Linux 实机结论单独记录。
