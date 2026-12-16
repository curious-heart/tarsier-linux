# Tarsier Linux 二次开发指南

面向接手 Linux Demo 的开发人员。先按 [README](../README.md) 构建并完成隔离启动，再按本文定位设备接口、图像处理和可复用模块。

## 运行目录与配置

可执行文件所在目录是所有相对路径的根目录。qmake 生成的构建规则通过 `deploy-runtime` 检查运行文件。已有 Makefile 时可用 `make deploy-runtime` 补齐缺失文件。使用 `DESTDIR` 时，以实际可执行文件的输出目录为准。

| 相对路径 | 用途 |
| --- | --- |
| `data/base.xml` | 支持型号、主机地址、模式与参数预设。构建只补齐缺失副本。 |
| `data/settingCfg.ini` | 现场选择、通信参数和用户选项。改动运行副本后重新启动程序。 |
| `pzm/sdk_4.4.1/PCConfig.ini` | SDK 配置模板，已有副本由现场维护。 |
| `pzm/sdk_4.4.1/ComApi/x64/libComApi.so.1` | 工程加载的 SDK 库。构建会补齐或替换为源码对应版本。 |
| `data/.exposure-pending` | 未完成操作保护记录。更换运行目录时应核对原目录记录与对应配置。 |
| `captures/`、`tarsier_log/` | 原图、未确认图像和日志。 |
| `pzm/tpl_path/`、`pzm/img_path/`、`work_dir/` | SDK 模板、SDK 图像及型号工作目录。 |

普通 `make clean` 保留运行数据。删除整个构建目录前，备份其中仍需保留的配置、记录、校正数据及图像。运行数据、凭据和完整现场日志留在版本管理之外。

### 下位机与探测器

| INI 组和键 | 配置方法 |
| --- | --- |
| `[System] hvCtrlIntfName` | RTU 优先在界面选择系统枚举到的串口。工程识别已枚举的短名或设备路径。确认普通用户有读写权限且串口未被占用。选择 `NIC` 使用 Modbus TCP。 |
| `[RtuSerial]` | 串口参数模板为 9600、8N1，`serverAddress=1`，`timeout=1000`（毫秒）。站号和超时字段也用于 TCP。有效站号为 1–247。 |
| `[Mb_TCP] IP_Addr, TCP_Port` | 使用现场下位机的规范 IPv4 字符串和端口。选择 RTU 时不使用该 TCP 地址。 |
| `[Fpd] fpdName, trigger` | 系统设置明确选择 4343Z、3543Z 或“无”，对应 `PZM4343Z`、`PZM3543Z` 和 `None`。PZM Demo 使用 AED，型号可用模式见 `base.xml`。 |
| `[Fpd] connectMedia, interfaceName` | 默认使用 `Ethernet`，无线需显式设置 `Wi-Fi`。升级时保留已有运行配置，有线现场沿用旧配置时应将 `Wi-Fi` 改为 `Ethernet`。网卡名可填现场名称，留空时要求唯一匹配。 |
| `[UserSettings] currExposureOpt` | 选项键来自 `base.xml`。手动参数使用 `[RtuSerial]` 中的 `tubeVol`、`tubeAmt`、`exposureTimeIndex`，通过界面确认。 |

两款 PZM 的默认 `host_ip` 均为 `192.168.11.252`，表示**本机**静态 IPv4。应用在连接前检查网卡介质、启用状态、链路、本机地址和匹配唯一性。应用校验通过后，实际通信接口仍取决于系统路由和 SDK。若现场已知探测器单播地址，可用 [check_route.py](../tests/pzmroute/check_route.py) 只读查询系统选源及出口，参数顺序为接口名、本机 IPv4、探测器 IPv4。现场核对方法见[环境记录](../00.proj-works/01-environment.md#阶段-63-pzm-多网卡和路由)。

## DR 通信、参数与恢复

### 从连接跟到参数确认

1. `MainWindow::bindDrController` 绑定传输和业务信号。`ConnectionControllerAndSetting` 检查配置和未完成记录，`MyController::ConnectionController` 创建相应的 Modbus 客户端。
2. 首次连接收到明确空闲状态后，`MainWindow::initializeController` 交给 `DrController::synchronizeParameters`。收到三个匹配写回显后，才确认本批参数并启动常规监测。回显只证明写入回复符合预期，实际输出仍需现场证据。
3. 上层先分配非零请求编号并登记，再调用传输接口，因为回复可能同步发出。关键请求使用同一编号序列，重连后仍继续分配。传输层另有连接代次，用于丢弃旧会话回复。写入和 RTU 读取均禁用自动重试，只有 TCP 无编号后台读可使用配置重试次数。

源码见 [mainwindow.cpp](../tarsier/mainwindow.cpp)、[mycontroller.cpp](../tarsier/mycontroller.cpp) 和 [dr_controller.h](../tarsier/dr/dr_controller.h)。

### 寄存器与单位

地址采用 Qt Modbus 的零基偏移，对应保持寄存器。表格说明当前 Demo 使用的字段。完整定义及保留地址见 [dr_registers.h](../tarsier/dr/dr_registers.h)。

| 地址 | 在 Demo 中的用途 |
| --- | --- |
| 4 | 设备状态，由 `DrController` 解释。 |
| 5、6、7 | 管电压设置（kV）、电流设定整数、时间（ms）。 |
| 8、9 | 管电压、电流回读。 |
| 10、12 | 范围指示状态和控制。 |
| 11、13 | 操作状态和操作请求。状态值 0 表示空闲，非零表示忙。 |
| 14、15 | 电量百分比和兼容路径的电压原值。 |

`DrParameters` 将时间档位索引 0–16 映射到 500–1300 ms，步长 50 ms。常规回读先按 10 ms 四舍五入再查找档位，恢复使用三项原值的精确比较。电流设定和回读沿用整数，物理单位和倍率待协议或现场确认。参见 [dr_parameters.cpp](../tarsier/dr/dr_parameters.cpp)。

### 操作许可与异常恢复

- 按钮、按键和 WebSocket 消息都进入 `MainWindow::requestExposure`，先计算许可并持久化未完成记录，再登记写请求。协调器处理写回复、忙闲状态及图像等待。仅收到空闲状态不足以确认一次操作已经结束。
- 操作状态按 200 ms 周期轮询，最多一个在途状态读取。总期限为 30 秒，超时或断线使在途编号失效。忙闲周期先于写回复结束时，保留异常保护，避免触发迟到的采集请求。
- 重新核对时匹配原接口配置。记录使用接口文本和站号计算摘要，TCP 另含 IP 和端口。短名与设备路径可能指向同一串口，但记录按原配置文本匹配。串口恢复还需人工确认物理设备。
- `ReadOnlyCheck` 先查 11，明确空闲后连续读取 5–7。回复缺项、忙态或超时继续锁定并保留记录。完整回复的数值不一致时，由用户手动同步，恢复过程不会自动重写。未保存原图继续限制新操作、参数编辑及普通退出。

源码见 [exposure_coordinator.h](../tarsier/exposure/exposure_coordinator.h) 和 [exposure_recovery.cpp](../tarsier/exposure/exposure_recovery.cpp)。

## PZM 生命周期与图像所有权

### SDK 连接与清理

`MainWindow::update_fpd_handler_on_new_model` 绑定唯一图像接收者。`MainWindow::ConnectionFPD` 开始新连接代次，并调用 `CPZM_Fpd::connect_to_fpd`。封装先只读校验网卡，再加载动态库、解析符号、注册回调和设置工作路径，随后执行 Init、Open 和校正模式设置。Open 期间可能同步回调，在线判断使用当前代次的 `EVENT_LINKUP`。

SDK 静态回调在进程内共享入口，同一时刻只允许一个对象占用 SDK。构造传入的型号数据需在使用期间有效。断开时关闭新回调入口、等待在途回调退出，再按已完成的步骤执行 Close、Uninit 和卸载。封装遇到清理失败时禁止在进程内重新打开 SDK。直接回调中避免同步断开或销毁接收对象，以免等待自身退出。

源码见 [pzm_fpd.h](../tarsier/pzm/pzm_fpd.h)、[pzm_fpd.cpp](../tarsier/pzm/pzm_fpd.cpp) 和 [pzm_network.cpp](../tarsier/pzm/pzm_network.cpp)。

### 图像交付和保存

| 位置 | 职责 |
| --- | --- |
| `CPZM_Fpd::FuncImageCallBack` | 读取模式与原始像素，停止本次采集，交付数组。唯一的 `Qt::DirectConnection` 接收者用带 `delete[]` 的共享指针接管。 |
| `FrameReceiver::post` | 在 SDK 线程复制连接代次、采集编号和参数标签，然后排队到目标线程。排队事件共享持有缓冲。替换接收器或销毁目标前先 detach，直接接收者保留到在途回调排空。 |
| `MainWindow::receiveFrame` | 在窗口线程核对连接代次、采集编号及像素摘要。匹配只为应用层归属判断提供依据，软件标签和摘要无法证明实际帧来源。未确认图像隔离保存。 |
| `ImageFrame` 与 `FrameStorage` | 共享原始缓冲，当前按紧密排列的 8 或 16 位灰度容器解释。原始 AOF 不做预览变换，TIFF 保留位深。两种文件独立提交，任一失败则保留当前原图及原编号供重试或另存。 |
| `ImageFrame::preview` 与 `ImageLabel` | 独立的 16 位预览负责显示、窗宽窗位、旋转和反色，可在更换界面时替换。 |

源码见 [图像模块](../tarsier/image/) 和 [imagelabel.cpp](../tarsier/imagelabel.cpp)。

## 复用模块或替换界面

| 模块 | 构建入口与调用边界 |
| --- | --- |
| DR 业务 | qmake 工程包含 [dr.pri](../tarsier/dr/dr.pri)，调用方提供 `MyController` 实现。正式传输还依赖 Qt SerialBus、SerialPort、Network 及 `SettingCfg`。在同一有事件循环的线程创建控制器与业务对象。业务对象由传输对象作为 QObject 父对象管理。 |
| 操作协调器 | 包含 [exposure_coordinator.pri](../tarsier/exposure/exposure_coordinator.pri)，只需 Qt Core。调用方提供设备状态、请求标识及事件，负责定时器、持久化与 SDK 调用。 |
| 主窗口集成 | [dashboard_modules.pri](../tarsier/dashboard_modules.pri) 汇合 DR、恢复、协调器及图像模块。设备实现、配置、日志和文件工具另行接入。图像模块使用 Qt Gui 的 QImage，原图存储还需要 TIFF 插件。 |

替换界面时，先按 `MainWindow::bindDrController` 接通信号。读回复先分流恢复和操作轮询，剩余读数交给常规监测。由新界面提供统一的操作入口、恢复确认及原图保存失败的处理入口。窗口控件的启用状态用于展示许可，实际执行前仍应重新判断许可。可从测试中的 `drRtuWithoutWindow`、`drTcpWithoutWindow` 与 `completeCycle` 追踪可复用的调用顺序。参见 [控制器测试](../tests/mycontroller/tst_mycontroller.cpp) 和 [协调器测试](../tests/exposurecoordinator/tst_exposurecoordinator.cpp)。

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
