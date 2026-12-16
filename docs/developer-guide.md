# Tarsier Linux 二次开发指南

本文面向自行开发界面、图像处理和存储的合作方。按下文接入 DR 下位机和 PZM 4343Z／3543Z，即可从设置曝光参数、读取电量和状态，一直走到接收内存中的原始像素。完整 Demo 的构建、打包和回归见[后半部分](#release-部署与验收)。

## 接入清单

| 用途 | 文件或目录 | 如何接入 |
| --- | --- | --- |
| 编入 DR | `tarsier/dr/`、`mycontroller.h/.cpp`、`connection_state.h` | `dr.pri` 提供参数转换、寄存器定义和业务层。`MyController` 提供 Modbus RTU／TCP 传输。 |
| 编入 PZM | `tarsier/pzm/pzm_fpd.h/.cpp`、`pzm_network.cpp`、`pzm_api.h`、`fpdmodels.h/.cpp` | `CPZM_Fpd` 封装连接、在线事件、电量、AED 采集和取图。编译需要 SDK 4.4.1 的 `NetCom.h`。运行时带上 `libComApi.so.1`、`PCConfig.ini` 及按型号配置的校正路径。 |
| 一并编入的依赖 | `tarsier/settingcfg.h/.cpp`、`common_tool_func.h/.cpp`、`logger.h/.cpp`、`version_def.h/.cpp` | 现有 `MyController` 从 `SettingCfg` 取通信参数，PZM 网卡校验从这里取接口名。沿用 Demo 配置时带上 `data/base.xml` 和 `data/settingCfg.ini`。自有配置和日志系统可在上述入口适配。 |
| 复用操作保护 | `tarsier/exposure/exposure_coordinator.pri`、`exposure_recovery.h/.cpp` | 协调器跟踪请求、忙闲、等图和操作许可。恢复模块提供未完成记录和只读核对。应用层接设备信号、维护定时器，处理断线及内存图像交付结果。 |
| 参考接线 | `tarsier/mainwindow.cpp`、`image/frame_receiver.h/.cpp`、`tests/` | 主窗口展示了信号分流和生命周期管理。`FrameReceiver` 可参考线程切换和所有权处理。原始像素入口是 PZM 图像信号，现有 `ImageFrame` 封装只公开预览和摘要。 |
| 自行实现 | 界面、图像显示和文件保存 | `ImageLabel`、`FrameStorage`、窗体与资源可从接入工程中省略。获取原始像素无需引入 Qt Widgets、Qt Gui 或 TIFF 插件。 |

### 无界面 qmake 清单

以项目 `.pro` 和保留原结构的 `tarsier/` 同级为例。加入自己的应用入口，使用有事件循环的 `QCoreApplication`。DR 传输、业务模块与协调器在同一线程使用。

```qmake
TEMPLATE = app
QT = core network serialbus serialport xml
CONFIG += console c++11
device_src = $$PWD/tarsier
INCLUDEPATH += $$device_src $$device_src/pzm/sdk_4.4.1/ComApi

include($$device_src/dr/dr.pri)
include($$device_src/exposure/exposure_coordinator.pri)

SOURCES += $$device_src/mycontroller.cpp \
           $$device_src/settingcfg.cpp \
           $$device_src/common_tool_func.cpp \
           $$device_src/logger.cpp \
           $$device_src/version_def.cpp \
           $$device_src/fpdmodels.cpp \
           $$device_src/pzm/pzm_fpd.cpp \
           $$device_src/pzm/pzm_network.cpp \
           $$device_src/exposure/exposure_recovery.cpp

HEADERS += $$device_src/mycontroller.h \
           $$device_src/settingcfg.h \
           $$device_src/logger.h \
           $$device_src/pzm/pzm_fpd.h
```

## 从设置参数到收到内存图像

### 1. 连接 DR 并设置曝光参数

1. 在 `SettingCfg::getSystemSettingCfg()` 中设置串口、站号、波特率等通信参数。接好 `MyController` 的状态、读取和写入信号，再调用 `ConnectionController()`。等到 `modbusStateChanged(Connected)` 后，应用先读取操作状态（寄存器 `11`）确认空闲。
2. 以管电压（kV）、电流设定原值、时间档位构造 `DrParameters`，调用 `DrController::synchronizeParameters(parameters, station)`。模块写入 `5～7`。把参数写回复交给 `processParameterReply()`，等待 `parameterSyncSucceeded()` 后才标记参数已确认。调用返回 `true` 表示请求已受理，实际输出需另行核实。
3. 常规读取结果交给 `processMonitoringReply()`。恢复核对和曝光状态读取应先按请求编号分流。发送关键请求前登记编号，因为完成信号可能同步发出。参数变更或曝光开始时暂停常规监测，条件满足后再恢复。

无界面接线见 [`drRtuWithoutWindow` 和 `drTcpWithoutWindow`](../tests/mycontroller/tst_mycontroller.cpp#L93)。Demo 界面中，预设和「手动设置」都进入 [`MainWindow::applyParameters`](../tarsier/mainwindow.cpp#L1711)，同步完成时在状态栏显示「下位机参数已确认」。

### 2. 读取电量和设备状态

参数确认且 DR 空闲后调用 `DrController::startMonitoring()`，订阅下表信号。若需要曝光时间回读，接收 `durationReadDue` 后按当前操作状态调用 `readDuration()`。

| 读数 | 信号 | Demo 中的位置或刷新时机 |
| --- | --- | --- |
| DR 电量百分比（`14`） | `batteryLevelRead` | 「设备电量」。开始监测时立即请求，随后每 60 秒请求一次。 |
| DR 设备状态（`4`） | `stateRead` | 「设备状态」。每秒请求，显示正常或高温、低温、内部错误、电压低等状态。 |
| 管电压、管电流（`8～9`）与时间（`7`） | `voltageRead`、`currentRead`、`durationRead` | 参数区的回读值。电压、电流每秒请求，时间按上层条件追加。 |
| 范围指示（`10`） | `rangeStatusRead` | 范围指示按钮，轮询按需开启。 |
| PZM 电量 | `CPZM_Fpd::pzm_fpd_batt_level_sig` | 「探测器电量」。SDK 心跳路径提供剩余容量和满容量，Demo 换算成百分比。 |

监测周期见 [`DrController::startMonitoring`](../tarsier/dr/dr_controller.cpp#L173)，界面映射见 [`MainWindow::bindMonitoringDisplay`](../tarsier/mainwindow.cpp#L991)。曝光是否结束由下一步的寄存器 `11` 判断。

### 3. 发起曝光并等待 DR 和 PZM

1. 使用 PZM 时，先接好在线、错误和图像信号，再调用 `connect_to_fpd(model, media)`。型号对象须在连接期间有效。函数返回成功表示 SDK 的 Open 成功，以本次连接的 `EVENT_LINKUP` 确认在线。SDK 同时只允许一个封装实例占用。
2. 在应用层使用 `ExposureCoordinator::permissions()` 复核设备和参数状态。先用 `ExposureRecovery::markPending()` 建立未完成记录，暂停常规监测，再用 `ExposureCoordinator::begin(id)` 登记请求编号。Demo 通过 `MyController::writeData(ExposureStart, 1, station, {2}, id)` 提交请求。提交成功后仍需等待匹配的写回复。可从 [`MainWindow::requestExposure`](../tarsier/mainwindow.cpp#L696) 对照顺序。
3. 匹配的写回复交给 `writeReply()`。使用 PZM 时，只有返回 `Accepted` 且存在待采集编号，才冻结本次采集标签并调用 `start_aed_acquiring()`。该调用成功表示 SDK 已受理，之后等待 `EVENT_IMAGEVALID`。仅用 DR 时无需等待图像。参见 [写回复接线](../tarsier/mainwindow.cpp#L476)。
4. Demo 每 200 ms 尝试读取一次寄存器 `11`，最多一个在途请求。只将匹配的有效状态传给 `observeStatus()`。`0` 表示空闲，非零表示忙。单次操作须先观察到忙再回空闲。使用 PZM 时，DR 回空闲和匹配帧完成都要满足，两者可能先后到达。应用层在完成后处理记录，再恢复监测和下一次操作。断线、无效回复或 30 秒超时走[恢复核对](#恢复核对)。

### 4. 把原始像素交给应用

`CPZM_Fpd::FuncImageCallBack` 收到 `EVENT_IMAGEVALID` 后，先用 `COM_GetImageMode` 取宽、高和位深，再用 `COM_GetImage` 把数据写入堆数组，通过 `pzm_fpd_img_received_sig` 交付。该信号只接一个 `Qt::DirectConnection` 接收者，由它在 SDK 回调线程立即接管数组。应用在自己的线程消费图像。

以下是内存交付的接线片段。`detector` 是现有 `CPZM_Fpd`，`receiver` 是应用线程上的 `QObject`。应用提供 `snapshotCaptureTag`，在锁内复制当前连接代次与采集编号。`onFrame` 在目标线程核对标签后接收共享像素与尺寸。

```cpp
QObject::connect(&detector, &CPZM_Fpd::pzm_fpd_img_received_sig, &receiver,
    [&receiver, snapshotCaptureTag, onFrame](char *data, int width, int height, int bits) {
        const std::shared_ptr<const char> pixels(data, std::default_delete<char[]>());
        const auto tag = snapshotCaptureTag();
        QMetaObject::invokeMethod(&receiver, [onFrame, tag, pixels, width, height, bits] {
            onFrame(tag, pixels, width, height, bits);
        }, Qt::QueuedConnection);
    }, Qt::DirectConnection);
```

- **帧交付**　应用按值持有 `pixels`，直到处理完成。当前按紧密排列的 8 或 16 位灰度容器解释。`width × height × (bits / 8)` 是应用计算的预期长度。实际行跨度、字节序、`usPix` 含义和 SDK 写入长度需由厂商或实机核对。
- **帧归属**　回调中的标签是应用快照。用连接代次与采集编号过滤旧帧。若沿用 `recordAndMatchFrame()`，同时提供原始像素摘要做重复检测。标签和摘要无法证明物理帧来源。应用确认匹配帧已在内存接收后，可将其作为自己的 `finishFrame()` 时机。Demo 在预览成功后调用。
- **关闭连接**　先停止接收新投递、作废本次采集标签，再从设备所属线程调用 `disconnect_from_fpd()`。保留直接接收者和目标对象，直到 SDK 回调排空。SDK 线程上的直接回调只做接管、标记和投递，断开或销毁在所属线程进行。

源码参见 [SDK 取图](../tarsier/pzm/pzm_fpd.cpp#L226)、[Demo 图像信号接线](../tarsier/mainwindow.cpp#L1153) 和 [FrameReceiver](../tarsier/image/frame_receiver.cpp)。可分别对照[无界面 DR 测试](../tests/mycontroller/tst_mycontroller.cpp#L93)、[操作协调器测试](../tests/exposurecoordinator/tst_exposurecoordinator.cpp#L10)和[模拟 PZM 取图测试](../tests/pzmlifecycle/tst_pzmlifecycle.cpp#L169)。

### Demo 的显示和保存对照

Demo 的 `receiveFrame()` 核对帧归属，先尝试自动保存原始 AOF 和 TIFF 到 `captures/<日期>/`，再用独立灰度预览更新 `ImageLabel`。未确认帧隔离到 `unconfirmed/`。普通「保存图片」将 `ImageLabel` 持有的图像导出为 TIFF。自动保存失败时，可重试或另存原图。参见 [接帧](../tarsier/mainwindow.cpp#L1821)、[原图保存](../tarsier/image/frame_storage.cpp)和[手动保存](../tarsier/mainwindow.cpp#L1291)。

## 配置与协议参考

### 运行配置

沿用 Demo 时，在初次使用 `SettingCfg` 前确定应用工作目录。配置和 SDK 路径以工作目录为基准，Demo 启动时将其设为可执行文件所在目录。SDK 路径由 `fpdmodels.cpp` 提供，可按目标项目调整。完整 Demo 构建会通过 `deploy-runtime` 补齐缺失的配置和 SDK 文件并保留已有配置。

| 配置位置 | 用途 |
| --- | --- |
| `data/base.xml` | 型号、主机 IPv4、触发模式和曝光预设。 |
| `[System] hvCtrlIntfName`、`[RtuSerial]` | RTU 接口、站号和串口参数。`NIC` 表示 Modbus TCP，地址和端口来自 `[Mb_TCP]`。 |
| `[Fpd]` | `fpdName` 可为 `PZM4343Z`、`PZM3543Z` 或 `None`。默认 `connectMedia=Ethernet`，`interfaceName` 留空时要求唯一匹配。 |
| `pzm/sdk_4.4.1/` | SDK 配置 `PCConfig.ini` 和 `ComApi/x64/libComApi.so.1`。SDK 日志与校正路径应可用。 |
| `data/.exposure-pending` 与 `captures/` | 前者是未完成操作记录，后者是 Demo 的原图目录。迁移运行目录前核对记录、配置和需要保留的数据。 |

两款 PZM 默认使用本机 IPv4 `192.168.11.252`。主机静态地址由现场预设。应用只读核对介质、链路和地址，实际通信出口取决于系统路由和 SDK。单播路径可用 [`check_route.py`](../tests/pzmroute/check_route.py) 核对。

### 寄存器与单位

地址为 Modbus 保持寄存器的零基偏移。

| 地址 | 用途 |
| --- | --- |
| 4 | 设备状态 |
| 5、6、7 | 管电压设置（kV）、电流设定原值、时间（写入和回读用 ms） |
| 8、9 | 管电压、电流回读 |
| 10、12 | 范围指示状态与控制 |
| 11、13 | 操作忙闲状态与曝光请求 |
| 14、15 | 电量百分比、兼容路径的电池电压原值 |

时间档位索引从 0 至 16，对应 500～1300 ms，每档 50 ms。常规时间回读允许按档位匹配，恢复按三项原值精确比较。电流物理单位和倍率待协议确认。更多定义见 [`dr_registers.h`](../tarsier/dr/dr_registers.h) 与 [`dr_parameters.cpp`](../tarsier/dr/dr_parameters.cpp)。

### 恢复核对

异常中断后保留未完成记录，暂停新操作。`ExposureRecovery::ReadOnlyCheck` 在原接口复连后先读 `11`，明确空闲才连续读 `5～7`。接口匹配使用原接口文本和站号，TCP 另含地址和端口，串口仍需现场确认物理设备。忙态、缺项或超时继续保留保护。完整但不匹配时由应用提示人工同步，恢复阶段不自动补写参数。参见[恢复实现](../tarsier/exposure/exposure_recovery.cpp)。

## Release 部署与验收

源码 Demo 使用 Qt 5.15.2 Desktop GCC 64bit 编译。以下开发构建会写入本机 Qt 库搜索路径，免安装交付使用本节末尾的打包脚本。下列命令从仓库根目录执行，首次部署选用空的 `build/stage8` 目录。

```bash
(
  set -e
  root="$PWD"
  qt="${TARSIER_QT_ROOT:-$HOME/Qt/5.15.2/gcc_64}"
  test "$("$qt/bin/qmake" -query QT_VERSION)" = 5.15.2
  mkdir -p build/stage8/full/app-build
  cd build/stage8/full/app-build
  "$qt/bin/qmake" "$root/tarsier/tarsier.pro" -spec linux-g++ CONFIG+=release DESTDIR=../tarsier
  make -j8
  test -x ../tarsier/tarsier
)
```

`app-build/` 保存 Makefile、对象文件和生成代码，旁边的 `tarsier/` 是可执行文件及运行数据目录。部署使用整个运行目录。qmake 默认的 `make install` 规则仅安装可执行文件，会遗漏相对路径下的配置和 SDK。

### 检查 Qt 与 SDK 依赖

下列命令以 X11/XCB 为例，检查 Release 程序、厂商库、XCB、离屏、TIFF 和虚拟键盘插件。其他桌面环境还需核对实际使用的平台插件。

```bash
(
  set -e
  qt="${TARSIER_QT_ROOT:-$HOME/Qt/5.15.2/gcc_64}"
  plugins=$("$qt/bin/qmake" -query QT_INSTALL_PLUGINS)
  cd build/stage8/full/tarsier
  for file in ./tarsier ./pzm/sdk_4.4.1/ComApi/x64/libComApi.so.1 \
    "$plugins"/platforms/{libqxcb,libqoffscreen}.so \
    "$plugins"/imageformats/libqtiff.so \
    "$plugins"/platforminputcontexts/libqtvirtualkeyboardplugin.so; do
    test -r "$file"
    deps=$(ldd "$file")
    printf '%s\n' "$file"
    if grep -F 'not found' <<<"$deps"; then exit 1; fi
  done
)
```

- 出现 `not found` 时，检查目标机的 Qt 安装目录和对应系统共享库。SDK 库部署权限为 0644，部分系统的 ldd 会提示缺少执行位。应用通过 QLibrary 加载，另用下方部署测试核对加载及符号解析。
- `QT_IM_MODULE` 未设置时，程序默认使用 `qtvirtualkeyboard`。如沿用系统输入法，请在启动前设置对应值。触控环境还要核对 Qt Virtual Keyboard 的 QML 资源和实际输入效果。
- 使用运行程序的普通用户核对目录权限。程序需要读取配置和库、写入配置及未完成记录，并在图像、校正和日志目录创建文件。串口访问权限由目标系统设备组或 ACL 分配，避免以管理员身份运行界面。
- 现场启动前，确认系统静态地址、设备选择和网络访问范围。正式程序使用 `QHostAddress::Any` 监听非加密 WebSocket 端口 65432，可接收操作请求。应在受控网络中限制可访问该端口的来源。

### 隔离检查与交接

```bash
bash tests/pzmapi/test-deployment.sh
bash tests/startup/test-startup.sh stage8
```

第一个脚本在临时目录独立构建，检查配置保留、库更新、清理重建和部署副本的加载。第二个脚本使用上面生成的 Release 程序，隔离运行四个启动场景。两者均读取 `TARSIER_QT_ROOT`，默认值为 `$HOME/Qt/5.15.2/gcc_64`。完整回归命令见下节。

现场启动入口为 `build/stage8/full/tarsier/tarsier`。已有有效配置时，启动可能自动连接下位机并在空闲核对后同步参数。升级前先退出应用并处理未保存原图，核对旧运行目录的配置、恢复记录和校正数据。正式运行目录由现场保管。交付源码从版本管理导出，避免携带设备数据或本机配置。

### 打包到未安装 Qt 的工作电脑

在装有 Qt 5.15.2 Desktop GCC 64bit 的开发机上，从仓库根目录运行：

```bash
./deploy_tarsier.sh build/portable
```

目标目录必须为空，路径不存在时脚本会创建。Qt 安装在其他位置时，用 `TARSIER_QT_ROOT` 指定 Kit 安装目录。脚本独立构建 Release，生成 `tarsier_release/` 和 `tarsier_release.tar.gz`。包内含程序、初始配置、PZM SDK、Qt 运行库、XCB 平台插件、TIFF 插件和虚拟键盘 QML 资源。初始配置来自源码模板。

把压缩包拷到工作电脑，在普通用户可写的目录中解压并运行：

```bash
tar -xzf tarsier_release.tar.gz
./tarsier_release/run_tarsier.sh
```

启动脚本从包内定位 Qt 库和插件，默认使用 XCB，在 X11 或带 XWayland 的会话里运行。目标机仍需提供兼容的 Linux x86_64 系统库、图形驱动及桌面组件。换发行版或系统版本时，在实际目标机验证启动、TIFF 和触控输入。

## 完整离线回归

在仓库根目录执行。示例将测试构建到 stage8 目录。两个控制器套件使用本机回环监听和自建伪终端，需要环境允许这些操作。主窗口套件使用替代设备，组合套件使用正式 MyController 与替代探测器。SDK 生命周期套件使用模拟库，SDK 加载套件仅加载动态库、解析符号及卸载。

```bash
(
  set -e
  root="$PWD"
  qt="${TARSIER_QT_ROOT:-$HOME/Qt/5.15.2/gcc_64}"
  out="$root/build/stage8/full"
  test "$("$qt/bin/qmake" -query QT_VERSION)" = 5.15.2
  export QT_QPA_PLATFORM=offscreen
  for suite in drparameters exposurecoordinator fpdsettings mainwindow mycontroller mainwindowcontroller pzmapi pzmlifecycle; do
    mkdir -p "$out/$suite"
    (
      cd "$out/$suite"
      "$qt/bin/qmake" "$root/tests/$suite/$suite.pro" -spec linux-g++ CONFIG+=debug
      make -j8
      timeout 60 "./tst_$suite" -silent
    )
  done
  python3 -B -m unittest discover -s tests/pzmroute
)
```

另执行上节的部署及隔离启动检查。验收基准为 Qt 测试 182 项通过且零失败、零跳过，路由模拟和隔离启动各 4 项通过。Qt 测试总数含各套初始化和清理。路由模拟不向设备发送数据。

## 故障排查

| 现象 | 检查顺序 |
| --- | --- |
| qmake 或链接失败 | 用绝对路径查询 Qt 版本，核对缺失的 Qt 模块和系统库。更换 Qt Kit 后选用新的构建目录。 |
| 启动显示基础配置无效或一直待选择 | 核对可执行文件目录内的 `data/base.xml`、INI 和权限，检查旧型号、旧串口名及参数选项。若缺少运行文件，在对应构建目录执行 `make deploy-runtime`。 |
| 下位机未连接或参数未确认 | 按状态栏核对串口权限、占用、接口、站号及通信配置。区分首次状态读取失败、设备忙和批次写回显缺失。 |
| 尚有未完成记录 | 检查原运行目录、原接口和站号，确认设备后走“重新核对下位机状态”。对于 TCP 同时核对地址和端口。保留记录以维持恢复保护。 |
| 探测器网卡校验失败 | 核对型号、本机静态地址、连接介质、链路及网卡名。指定名称后只检查该网卡。 |
| 网卡校验通过但无法上线 | 分别检查 SDK 文件和符号、SDK 错误、系统路由、配置及上线事件。应用的网卡匹配结果无法确定 SDK 套接字出口。 |
| 提示 SDK 清理失败 | 记录脱敏错误和清理步骤，按界面提示重启应用后再核对。 |
| 无预览、出现未确认图像 | 检查当前连接代次和采集标签、图像尺寸与位深，以及 `captures/` 下的 `unconfirmed` 子目录。预览和原图路径分别检查。 |
| AOF 或 TIFF 保存失败 | 检查目录权限、空间和 TIFF 插件。通过界面重试、另存原图或明确放弃。 |
| 桌面启动报平台插件错误 | 检查 Qt 5 平台插件及系统依赖。可对二进制和插件执行 `ldd`，必要时使用 `QT_DEBUG_PLUGINS=1` 获取脱敏诊断。离屏验证使用 README 中的隔离脚本。 |

## 验证边界

- **已经验证**　Qt 5.15.2 独立构建、隔离启动、回环及伪终端通信、模拟 SDK 生命周期、已知像素保存以及异常恢复。
- **下位机待核对**　电流物理单位与倍率、固件是否支持连续读取 5–7 并精确回读，以及断线重连时序。
- **PZM 待核对**　两款型号的实际 SDK 选路、上线与回调时序、关闭后的回调、`usPix` 含义、行跨度、字节序、实际缓冲长度和物理帧归属。
- **桌面与现场待核对**　真实平台插件、触控输入和具体部署环境。离屏验证覆盖模拟数据和启动流程。

设备交互依据和 Windows 对照见[核对记录](../00.proj-works/04-device-interaction-audit.md)。运行问题应记录可复现条件及必要的脱敏日志。
