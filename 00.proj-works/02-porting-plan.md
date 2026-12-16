# Linux + PZM 移植计划

专项二按用户指定从 `f535825` 创建 `refactor/demo` 分支，按阶段核对改动和验证结果。每个阶段可作为一个独立提交单元。实际完成情况见 [进度记录](03-progress.md)。

## 交付目标

交付一套合作方可独立编译、运行、阅读和复用的 Linux Qt 5.15.2 参考 Demo。合作方应能从文档直接找到两条主流程的源码入口，无需先理解全部产品界面。

- **DR**　通过 Modbus RTU 设置曝光相关参数、读取设备状态。明确寄存器定义、单位转换、异步请求与回复、参数确认及异常恢复的职责。
- **PZM**　通过有线以太网连接 4343Z、3543Z。讲清 SDK 加载与初始化、回调注册、图像获取、跨线程传递、显示和资源释放。

保留已有 TCP 和 Wi-Fi 功能，暂不扩展周边产品功能。主机休眠、关机及相关权限研究维持阶段 4 的范围。

## 验收原则

用户确认 Windows 版本已通过实机验证。以移植前基线 `80985d6` 为主要源码对照。逐项核对后，设备交互语义一致的部分可沿用 Windows 验证结论。对平台适配、可靠性改动及 SDK 差异，结合接口定义、代码和离线测试记录依据与影响。无法确认的差异明确列为待核实。

分别标注 Windows 既有验证、Linux 离线验证和 Linux 实机待验。缺少真实设备不阻塞后续工程工作或参考源码交付。保留操作保护，不触发实际曝光。

**后续顺序**　6.4 → 5 → 7 → 设备交互一致性核对 → Demo 代码整理 → 合作方开发文档 → 8。保留原阶段编号。

## 已完成的工程侧适配

| 阶段 | 工作内容 | 验收标准 |
| --- | --- | --- |
| 1　基线编译 | 用 [Qt 5.15.2 目录外构建命令](01-environment.md) 编译原工程。按 iRay、旧 PZM SDK、Windows API、Qt/GCC 和路径问题归类。 | 记录源码版本、命令、退出状态及首批根因。即使编译失败，也保留可复现的基线。 |
| 2　移除 iRay 依赖 | 从 `tarsier.pro`、`fpdmodels`、`fpdsetting`、`mainwindow`、`myfpd` 和配置文件中梳理并移除 iRay 专用逻辑。保留公共代码。 | 编译路径不再引用 iRay SDK。配置和界面能识别两款 PZM 及“无探测器”。旧配置中的 Mars 型号有明确处理。 |
| 3　迁移 PZM SDK | 更新 SDK 路径，对照新头文件逐项核对函数类型、回调、结构体和动态库导出。处理校正模板接口差异。 | 中间层可编译，能在隔离测试中加载指定库并解析必需符号。缺少必需能力时明确报错。 |

### 阶段 3 子阶段

| 步骤 | 工作范围 | 验收重点 |
| --- | --- | --- |
| 3.1　SDK 接口与加载（离线验收通过） | 统一 4.4.1 运行时路径、函数指针及必需符号，恢复离线测试构建。差异清单见[进度记录](03-progress.md)。 | Qt 5.15.2 干净构建并链接主工程，重建并运行四套离线测试。独立测试复用正式解析逻辑，验证指定库加载、必需符号解析、缺符号报错及卸载。隔离网卡和设备，不调用 SDK 初始化、打开或采集接口。 |
| 3.1.1　网卡选择与只读校验（离线验收通过） | 用户预设静态 IP。按介质、可选接口名、链路和本机 IPv4 校验，不修改系统网络。 | 覆盖多网卡、指定错误、无链路、IP 不符及重试。无探测器跳过校验，网卡异常不影响下位机。 |
| 3.2　回调和生命周期（离线验收通过） | 修复 P01、P02，核对初始化回滚、回调停止、静态指针、卸载顺序和图像长度。 | 模拟异常和迟到回调。核实 `COM_GetImageID` 的语义后再决定能否用于判断帧归属。 |
| 3.3　运行目录（构建及部署回归通过） | 自动部署默认配置、SDK 配置和库，明确程序工作目录及可写数据目录。 | 干净构建后无需手动复制，重复构建不得覆盖用户配置、恢复记录或采集数据。 |

### 阶段 4

| 阶段 | 工作内容 | 验收标准 |
| --- | --- | --- |
| 4　Linux 编译、链接与平台功能收尾（离线验收通过） | 清理 `-lpowrprof`、Windows 头文件和系统调用，隔离网络、电源、关机及外部工具依赖。处理 GCC 兼容性和文件名大小写。 | 从干净构建目录生成 Linux 可执行文件。未实现的平台功能有明确提示，不能返回虚假的成功状态。 |

## 阶段 6 通信和系统集成（提前执行）

| 子阶段 | 工作内容 | 验收重点 |
| --- | --- | --- |
| 6.1　Linux 串口与 Modbus RTU | 核对串口枚举、名称、权限、端口占用、配置及异常恢复。 | 伪终端验证打开失败、挂断、重连与有效读回。界面保留错误原因，失效或身份不明时不自动改选其他接口。离线验收已通过。恢复须匹配原始接口文本及站号，并由用户确认原设备后只读核对。实机拔插及稳定标识单独验收。 |
| 6.2　Modbus TCP | 检查连接超时、异常断开和重连。 | 用本机回环服务模拟故障，验证旧会话回复隔离和恢复。离线通过，连接期限采用信号模拟，实际网络故障待现场验收。 |
| 6.3　PZM 网络通信 | 保留只读网卡校验，核实多网卡、路由和 SDK 实际通信接口。 | 分开记录工程侧选择结果和真实通信路径，不能仅凭地址匹配判定实机成功。工程侧与模拟路由测试通过，现场路由和 SDK 实际出口待验。 |
| 6.4　通信集成验证 | 核对主窗口、下位机与探测器的连接顺序及异常恢复，使用模拟设备联测。 | 覆盖不同连接顺序、单设备掉线、重新连接和未完成记录保护，离线组合回归通过，实机联调另列为后续补验。 |

## 后续阶段

| 阶段 | 工作内容 | 验收标准 |
| --- | --- | --- |
| 5　离线启动 | 核对运行目录和虚拟键盘需求。检查启动、退出、设置保存、无设备提示及错误处理。 | 普通用户可启动、保存设置、重启和退出。测试不修改真实网卡、不关机、不访问真实设备。正式程序四项隔离启动检查通过，触控输入待桌面补验。 |
| 7　图像与探测器验证 | 用已知像素的测试帧检查接收、跨线程传递、显示、窗宽窗位、缩放、旋转、反色及 AOF/TIFF 保存。按型号记录模拟结果。实机补验项包括 Close/Uninit 返回后是否仍有回调、图像 ID 与采集的对应关系、usPix 含义、行跨度及实际写入长度。 | 核对像素值、位深、尺寸、文件长度、连续帧内存释放和写入失败处理。两款型号配置的模拟测试通过，真实面板格式、回调及采集归属均待补验。 |
| 专项一　[设备交互一致性核对](04-device-interaction-audit.md)（源码对照和专项复测完成） | 对照基线与当前代码，核对 DR 协议、参数与状态语义、PZM 调用及图像处理。 | 逐项记录源码位置、证据和结论，区分保持一致、Linux 必要适配、可靠性改进、待确认差异。 |
| 专项二　Demo 代码整理（已完成） | 沿用现有 UI 和底层封装，理清 DR 业务、SDK 封装、图像处理与主窗口的边界，补齐关键注释。 | 两条流程可独立追踪，说明可复用模块。保留参数确认、会话隔离与未完成操作保护，每次调整后离线回归。 |
| 专项三　合作方开发文档（已完成，见 [README](../README.md) 和[二次开发指南](../docs/developer-guide.md)） | 编写 README 和二次开发指南，覆盖构建、配置、源码入口、寄存器语义、SDK 生命周期、图像内存管理、故障排查及验证边界。 | 按文档可从干净目录构建，能定位实际文件和函数，并了解如何复用模块和替换 UI。 |
| 8　清理与部署（源码 Demo 离线验收完成） | 核对旧 SDK 引用后清理旧文件。整理 Qt 插件、PZM 库、配置、运行目录、权限和部署步骤。 | 在干净目录复现构建与部署，离线回归通过，列出仍需现场验证的事项。 |

## 基线中的具体检查点

- **型号与配置**　`fpdmodels.cpp` 使用 `4343Z`、`3543Z`，`data/base.xml` 使用 `PZM4343Z`、`PZM3543Z`。现有匹配方式是包含匹配。`data/settingCfg.ini` 默认仍为 `Mars1417V3`。迁移时同时检查读写、历史配置和工作目录。
- **SDK 接口**　旧版 `FP_EVENT_CALLBACK` 用 `WINAPI` 和 `CHAR`，新版回调参数为 `INT16`。新版 `COM_RegisterEvCallBack` 的事件参数仍为 `CHAR`，两处类型要分别核对。
- **动态加载**　`CPZM_Fpd::resolve_lib_functions()` 遇到缺失符号会失败。4.4.1 的库未导出旧封装要求的 `COM_DownloadOffsetTpl`、`COM_DownloadGainTpl`、`COM_DownloadDefectTpl`。先查实际调用和替代接口，再确定哪些能力必需。
- **图像数据**　`CPZM_Fpd::FuncImageCallBack()` 经队列信号将缓冲区交给 `MainWindow::on_pzm_fpd_img_received_sig()`。当前 AOF 写入固定按每像素 2 字节计算，显示路径还支持 8 位。重点核对长度、行跨度及异常路径的缓冲区所有权。

## 专项二实施顺序

以 `f535825` 为重构前行为基线，Windows 对照仍用 `80985d6`。每次迁移同步核对主工程和 `tests/mainwindow/offline.pri`，保留模拟控制器和正式控制器两条测试路径。每步先跑相关用例，阶段结束执行完整离线回归。

| 步骤 | 模块边界和验收重点 | 主要测试 |
| --- | --- | --- |
| 二.1 | 独立构建并记录重构前测试结果，梳理覆盖缺口 | 全部 |
| 二.2 | 从 MainWindow 提取 dr_registers 和 dr_parameters。核对 21 个地址、17 档时间、预设和手动输入。常规回读取整与恢复精确比较分开 | 新增参数测试、mainwindow、mainwindowcontroller |
| 二.3 | 保留 MyController 和 CPZM_Fpd 接口。注释请求编号、会话代次、回调线程、失败回滚及释放顺序 | mycontroller、pzmapi、pzmlifecycle |
| 二.4 | 从 FrameFiles、FrameInbox 提取 FrameStorage、FrameReceiver 和 ImageFrame。缓冲只接管一次，排队前冻结标签。ImageLabel 只处理预览，归属判断留在业务侧 | mainwindow、pzmlifecycle |
| 二.5 | DrController 管理参数确认和常规轮询。保留同步完成、乱序回复及断线失效处理，界面只展示结果 | mainwindow、mycontroller、mainwindowcontroller |
| 二.6 | ExposureRecovery 管理未完成记录。保持原始接口身份、文件格式和只读恢复，人工确认留在界面 | mainwindow、mainwindowcontroller |
| 二.7 | ExposureCoordinator 统一管理跨设备操作状态。验证忙态先到、迟到图像、超时、未保存原图和多入口限制 | exposurecoordinator、mainwindow、mainwindowcontroller |
| 二.8 | 核对 UI 依赖、源码入口和接口注释，交接专项三 | 全部及新增测试 |

核心接口使用中文 Doxygen 注释说明调用条件、完成通知、单位、线程和所有权。实现注释解释保护原因。电流单位、固件连读、SDK 选路和帧格式按[专项一](04-device-interaction-audit.md)标明证据边界。

## 专项二交接索引

以下路径相对 `tarsier/`。按调用顺序查找函数即可追踪两条流程。实机证据边界见[专项一核对](04-device-interaction-audit.md)。

| 流程 | 集成入口及后续调用 | 复用时由上层负责 |
| --- | --- | --- |
| DR 连接与确认 | `mainwindow.cpp` 的 bindDrController 绑定信号，ConnectionControllerAndSetting 发起连接。首次状态读取确认空闲后，initializeController 将参数提交给 `dr/dr_controller.cpp` 的 synchronizeParameters。 | MyController 读取 SettingCfg。先连接信号，再提交异步请求。全部匹配的回显只确认写入，设备状态另行核对。 |
| DR 监测与操作 | startControllerMonitoring 启动常规监测。requestExposure 汇合按钮、按键和 WebSocket 请求。onWriteControllerDataFinished 和 onReadControllerDataFinished 分流回复。 | `exposure/exposure_coordinator.h` 定义许可和事件处理结果。调用方维护总超时、连接代次和未保存原图。恢复经 verifyControllerIdle 进入 `exposure/exposure_recovery.cpp` 的 ReadOnlyCheck，保留人工确认。 |
| PZM 连接与释放 | update_fpd_handler_on_new_model 绑定图像接收器，ConnectionFPD 发起连接。见 `pzm/pzm_network.cpp` 的 checkNetwork 和 `pzm/pzm_fpd.cpp` 的 connect_to_fpd、disconnect_from_fpd。 | 按连接代次处理上线通知。清理时停止向界面投递，保留直接接收者直至在途回调排空。 |
| PZM 图像 | FuncImageCallBack 交出数组，唯一的直接接收者接管后调用 `image/frame_receiver.cpp` 的 post。窗口线程 receiveFrame 核对归属，FrameStorage 保存原图，ImageFrame::preview 生成独立预览供 ImageLabel 使用。 | 原始缓冲只接管一次。预览和原图分别管理，未确认帧隔离保存。原图保存失败时保留重试、另存和人工放弃入口。 |

`dashboard_modules.pri` 汇合 DR、协调器、恢复及图像代码。独立复用示例见 `tests/mycontroller` 的 drRtuWithoutWindow、drTcpWithoutWindow 和 `tests/exposurecoordinator` 的 completeCycle，测试路径相对仓库根目录。图像模块使用 Qt Gui 的 QImage，存储还依赖文件工具、日志和 TIFF 插件。主窗口保留 Qt Widgets 展示及交互。
