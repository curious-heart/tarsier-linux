# 本机开发环境

核对日期为 2026-12-15。路径以仓库根目录为基准，`$HOME` 指当前开发用户的主目录。

| 项目 | 本机记录 |
| --- | --- |
| 系统 | Fedora Linux 43 Workstation，x86_64 |
| 编译工具 | GCC / G++ 15.3.1，GNU Make 4.4.1，Git 2.55.0 |
| Git 远端 | `origin` 指向 `https://github.com/curious-heart/tarsier-linux.git`，本地开发分支为 `master` |
| Qt Creator Kit | Desktop Qt 5.15.2 GCC 64bit |
| Qt 目录 | `$HOME/Qt/5.15.2/gcc_64` |
| Qt 工具 | qmake 3.1，规格 `linux-g++`，moc / uic / rcc 5.15.2 |
| Qt 模块 | Core、Gui、Widgets、SerialBus、SerialPort、Xml、Network、WebSockets |
| 插件 | 已找到虚拟键盘、TIFF 和 XCB 平台插件 |
| OpenGL | 已安装 `libglvnd-devel-1.7.0-8.fc43.x86_64`，独立 Qt 5 + OpenGL 编译与链接测试通过 |
| 主工程 | `tarsier/tarsier.pro`，C++11 |
| PZM SDK | `tarsier/pzm/sdk_4.4.1/`，含 `PCConfig.ini`、`ComApi/NetCom.h`、`ComApi/x64/libComApi.so.1` |

本机还装有 Qt 6.5.3。当前终端的 `PATH` 中没有 `qmake`。直接指定 Qt 5 工具路径即可，无须修改全局配置。源码树内已有 Qt Creator 生成的 `tarsier/build/`，命令行构建另用仓库根目录下的 `build/`。

## 手动构建后的运行环境

用户在 `fd52800` 上通过 Qt Creator 构建并启动了 `tarsier/build/Desktop_Qt_5_15_2_GCC_64bit-Debug/tarsier`，已手动复制 `data/`。保留此目录和其中的运行配置。阶段 3.1 的独立构建及测试命令见文末。

独立加载测试可从仓库根目录定位 `tarsier/pzm/sdk_4.4.1/ComApi/x64/libComApi.so.1`。阶段 3.3 前的 Qt Creator 运行目录没有 SDK 副本。重新运行 qmake 并构建后自动补齐，详见文末。阶段 3.1.1 已移除主机网络配置操作，阶段 4 已移除关机和休眠操作。选择“无”仍可连接下位机，离线验证需要单独隔离设备。

## 远端同步

2026-12-15 首次推送前，`git ls-remote --heads origin` 确认远端可读，未发现分支。阶段 2 工程提交为 `d96dac7`，交接文档单独提交。首次同步使用 `git push -u origin master` 建立跟踪关系。同步后用 `git ls-remote --heads origin master` 与 `git rev-parse HEAD` 对照，确认两端提交一致。

## 快速核对

在仓库根目录使用 Bash。以下命令只查询环境和 SDK 文件信息。

```bash
qt="$HOME/Qt/5.15.2/gcc_64"
"$qt/bin/qmake" -v
"$qt/bin/qmake" -query QMAKE_SPEC
g++ --version | head -n 1
make --version | head -n 1
rpm -q libglvnd-devel
file tarsier/pzm/sdk_4.4.1/ComApi/x64/libComApi.so.1
```

## 目录外构建

下列命令用于计划中的首次编译，只生成构建文件和日志，不启动程序。首次取证使用 `qt5-baseline`，修改源码后改用 `qt5-debug`，保留首次日志供对照。两个目录均位于已忽略的 `build/` 下。

```bash
(
  set -e -o pipefail
  root="$(git rev-parse --show-toplevel)"
  qmake="$HOME/Qt/5.15.2/gcc_64/bin/qmake"
  build="$root/build/qt5-baseline"
  test "$("$qmake" -query QT_VERSION)" = 5.15.2
  mkdir -p "$build"
  cd "$build"
  "$qmake" "$root/tarsier/tarsier.pro" -spec linux-g++ CONFIG+=debug 2>&1 | tee qmake.log
  make -k -j2 2>&1 | tee make.log
)
```

`make -k` 会继续编译互不依赖的目标，便于一次收集多类错误。结合退出状态和日志判断结果。将首个根因、受影响文件和未解决项摘要写入 [进度记录](03-progress.md)。

运行前另行核对工作目录。基线代码按相对路径读取 `data/base.xml`、读写 `data/settingCfg.ini`，还依赖 SDK 配置、动态库和图像资源。离线验证用独立的可写配置副本，避免改写源码目录里的默认配置。

## 阶段 2.1、2.2 离线回归

2026-12-15 在仓库根目录使用 Qt 5.15.2 运行下列命令。两个测试均在临时目录读写配置。主窗口测试链接模拟控制器、PZM 和平台函数，通过测试专用头文件隔离旧 SDK Windows 声明及休眠调用，用链接器拦截 `system()`，并通过 `TARSIER_OFFLINE_TEST` 禁止启动 WebSocket 监听。该宏仅关闭监听，不能单独用于隔离正式程序。

阶段 2.2 的主工程构建沿用上节命令，将构建目录改为 `build/qt5-stage2.2/`。下列命令使用本轮测试目录。阶段 2.1 原构建目录 `build/fpdsettings-stage2.1/`、`build/mainwindow-stage2.1/`、`build/mainwindow-ubsan/` 保留供对照。测试会枚举本机串口，使用模拟接口和临时配置，不会打开串口或连接真实下位机。

```bash
(
  set -e
  root="$(git rev-parse --show-toplevel)"
  qt="$HOME/Qt/5.15.2/gcc_64/bin/qmake"
  test "$("$qt" -query QT_VERSION)" = 5.15.2
  for suite in fpdsettings mainwindow; do
    mkdir -p "$root/build/$suite-stage2.2"
    cd "$root/build/$suite-stage2.2"
    "$qt" "$root/tests/$suite/$suite.pro" -spec linux-g++ CONFIG+=debug
    make -j2
    QT_QPA_PLATFORM=offscreen "./tst_$suite"
  done
)
```

主窗口还使用 GCC 的 UBSan 陷阱模式复测。该方式关闭 vptr 检查，命中其余已启用的未定义行为检查时会中断程序。

```bash
(
  set -e
  root="$(git rev-parse --show-toplevel)"
  mkdir -p "$root/build/mainwindow-ubsan-stage2.2"
  cd "$root/build/mainwindow-ubsan-stage2.2"
  "$HOME/Qt/5.15.2/gcc_64/bin/qmake" "$root/tests/mainwindow/mainwindow.pro" \
    -spec linux-g++ CONFIG+=debug \
    'QMAKE_CXXFLAGS+=-fsanitize=undefined -fno-sanitize=vptr -fsanitize-undefined-trap-on-error'
  make -j2
  QT_QPA_PLATFORM=offscreen ./tst_mainwindow
)
```

本机 x86_64 ASan 构建在链接阶段失败。GCC 的链接脚本指向缺失的 `/usr/lib64/libasan.so.8.0.0`，也未找到 64 位静态 `libasan.a`。未安装软件包或更改系统设置。后续具备运行库后在独立构建目录用 `QMAKE_CXXFLAGS+=-fsanitize=address -fno-omit-frame-pointer` 和 `QMAKE_LFLAGS+=-fsanitize=address` 重新生成 Makefile，复测两套离屏程序。UBSan 结果不能代替内存泄漏和释放后访问检测。

## 阶段 2.3 离线回归

主工程沿用上文目录外构建命令，目录为 `build/qt5-stage2.3/`，使用 `make -k -j3`。测试在仓库根目录运行。新增的 `mycontroller` 套件编译正式控制器，仅监听 IPv4 回环临时端口并创建 Linux 伪终端。运行环境需允许回环通信和访问自建的 `/dev/pts` 从端。其余套件沿用阶段 2.2 的隔离方式。主窗口 UBSan 仍关闭 vptr 检查。

```bash
(
  set -e
  root="$(git rev-parse --show-toplevel)"
  qt="$HOME/Qt/5.15.2/gcc_64/bin/qmake"
  test "$("$qt" -query QT_VERSION)" = 5.15.2
  for name in fpdsettings mainwindow mainwindow-ubsan mycontroller; do
    suite="${name%-ubsan}"
    flags=()
    if test "$name" = mainwindow-ubsan; then
      flags+=('QMAKE_CXXFLAGS+=-fsanitize=undefined -fno-sanitize=vptr -fsanitize-undefined-trap-on-error')
    fi
    mkdir -p "$root/build/$name-stage2.3"
    cd "$root/build/$name-stage2.3"
    "$qt" "$root/tests/$suite/$suite.pro" -spec linux-g++ CONFIG+=debug "${flags[@]}"
    make -j3
    QT_QPA_PLATFORM=offscreen timeout 60 "./tst_$suite" >test.log 2>&1
    grep 'Totals:' test.log
  done
)
```

## 阶段 2.3.1 和 2.3.2 离线回归

阶段 2.3.1 的构建和测试目录保留供对照。以下命令使用 2.3.2 目录。保存失败通过临时目录中的替身模拟，另存、重试与放弃使用实际界面逻辑。

主工程构建目录改为 `build/qt5-stage2.3.2/`，沿用 Qt 5.15.2 和 `make -k -j3`。以下命令从仓库根目录运行。主窗口套件需要 Qt 的 TIFF 插件，模拟图像与未完成记录只写入临时目录。`mainwindowcontroller` 在临时配置中指定 127.0.0.1 的回环服务，编译正式主窗口业务代码与 MyController，沿用主窗口套件的 PZM、网络配置及电源操作隔离，关闭正式 WebSocket 监听。最后两个套件需要本机回环监听权限，`mycontroller` 还需要自建伪终端。

```bash
(
  set -e
  root="$(git rev-parse --show-toplevel)"
  qt="$HOME/Qt/5.15.2/gcc_64/bin/qmake"
  test "$("$qt" -query QT_VERSION)" = 5.15.2
  for name in fpdsettings mainwindow mainwindow-ubsan mycontroller mainwindowcontroller; do
    suite="${name%-ubsan}"
    flags=()
    if test "$name" = mainwindow-ubsan; then
      flags+=('QMAKE_CXXFLAGS+=-fsanitize=undefined -fno-sanitize=vptr -fsanitize-undefined-trap-on-error')
    fi
    mkdir -p "$root/build/$name-stage2.3.2"
    cd "$root/build/$name-stage2.3.2"
    "$qt" "$root/tests/$suite/$suite.pro" -spec linux-g++ CONFIG+=debug "${flags[@]}"
    make -j3
    QT_QPA_PLATFORM=offscreen timeout 60 "./tst_$suite" >test.log 2>&1
    grep 'Totals:' test.log
  done
)
```

## 阶段 3.1 独立构建与离线验证

从仓库根目录执行。首次使用全新的 `build/stage3.1/`。复验干净构建时另选空目录。两个控制器套件需要允许监听 localhost。独立加载测试从源码目录读取 SDK，主程序仍按工作目录查找 `pzm/sdk_4.4.1/`。

```bash
(
  set -e
  root="$PWD"
  out="$root/build/stage3.1"
  qmake="$HOME/Qt/5.15.2/gcc_64/bin/qmake"
  test "$("$qmake" -query QT_VERSION)" = 5.15.2
  for suite in tarsier fpdsettings mainwindow mycontroller mainwindowcontroller pzmapi; do
    project="$root/tests/$suite"
    if test "$suite" = tarsier; then project="$root/tarsier"; fi
    mkdir -p "$out/$suite"
    cd "$out/$suite"
    "$qmake" "$project/$suite.pro" -spec linux-g++ CONFIG+=debug >qmake.log 2>&1
    make -j6 >make.log 2>&1
    if test "$suite" = tarsier; then continue; fi
    QT_QPA_PLATFORM=offscreen timeout 60 "./tst_$suite" >test.log 2>&1
    grep 'Totals:' test.log
  done
)
```

## 阶段 3.1.1 探测器网络配置

使用前请在操作系统中启用目标网卡，接通网线或连到正确的 Wi-Fi，手动设置静态 IPv4 地址。地址取自运行目录 `data/base.xml` 中对应型号的 `host_ip`，两款 PZM 当前均为 `192.168.11.252`，这是本机地址。程序不配置 IP、DHCP、路由或无线连接。

在运行目录 `data/settingCfg.ini` 的现有 `[Fpd]` 组内设置，例如：

```ini
[Fpd]
connectMedia=Ethernet
interfaceName=enp3s0
```

- 将示例接口名换为 Linux 实际设备名。无线使用 `connectMedia=Wi-Fi`。配置文件在启动时读取。
- `interfaceName` 可留空或省略。连接时自动查找唯一符合介质、启用、链路运行且具有目标 IPv4 的非回环接口。多张匹配时需要指定名称。指定后只检查该网卡。
- 校验失败时按状态栏提示修正系统网络，再点击连接即可。界面 IP 显示最近一次连接前匹配的地址，未匹配时显示 `IP:--`。软件不判断地址分配方式，不检测探测器可达性，也不强制绑定 SDK 套接字。
- 复验沿用上节构建及测试命令，将 `out` 改为 `$root/build/stage3.1.1`。主窗口测试以模拟网卡快照替代系统枚举，编译正式校验代码。

## 阶段 3.2 回调和生命周期验证

沿用阶段 3.1 的独立构建命令，将 `out` 改为 `$root/build/stage3.2`，在套件列表末尾追加 `pzmlifecycle`。主程序只构建。两个控制器测试需要回环监听权限。

- `pzmapi` 只对真实库做动态加载、符号解析和卸载。
- `pzmlifecycle` 编译正式 `pzm_fpd.cpp`，qmake 在构建目录生成 `libMockComApi.so`，测试只指定该模拟库的绝对路径。网卡检查和模板目录创建由替身隔离。使用 Linux `RTLD_NOLOAD` 验证库驻留状态，清理失败场景在独立子进程内运行。

在仓库根目录进行 UBSan 陷阱模式复测，关闭 vptr 检查：

```bash
(
  set -e
  root="$PWD"
  mkdir -p build/stage3.2/pzmlifecycle-ubsan
  cd build/stage3.2/pzmlifecycle-ubsan
  "$HOME/Qt/5.15.2/gcc_64/bin/qmake" "$root/tests/pzmlifecycle/pzmlifecycle.pro" \
    -spec linux-g++ CONFIG+=debug \
    'QMAKE_CXXFLAGS+=-fsanitize=undefined -fno-sanitize=vptr -fsanitize-undefined-trap-on-error'
  make -j4
  timeout 45 ./tst_pzmlifecycle
)
```

## 阶段 3.3 构建目录自动部署

运行根目录固定为 `tarsier` 可执行文件所在目录，默认是目录外构建目录，有 `DESTDIR` 时为该输出目录。正式程序在日志线程、主窗口和配置初始化前切换到这里。请使用普通用户可写的目录。若此前另设了工作目录，请先核对旧目录中的配置和未完成记录，避免遗漏。构建不会从其他目录迁移用户数据。

Qt Creator 使用 Desktop Qt 5.15.2 GCC 64bit，重新运行 qmake 并构建即可，无须手工复制文件。已有 INI 保留原内容，缺少 `interfaceName` 时仍自动匹配。命令行在仓库根目录执行：

```bash
(
  set -e
  root="$PWD"
  mkdir -p build/stage3.3/tarsier
  cd build/stage3.3/tarsier
  "$HOME/Qt/5.15.2/gcc_64/bin/qmake" "$root/tarsier/tarsier.pro" -spec linux-g++ CONFIG+=debug
  make -j6
)
```

| 相对路径 | 用途及更新方式 |
| --- | --- |
| `data/base.xml`、`data/settingCfg.ini`、`pzm/sdk_4.4.1/PCConfig.ini` | 从源码补齐缺失文件。保留已有配置，不自动合并默认项。 |
| `pzm/sdk_4.4.1/ComApi/x64/libComApi.so.1` | 与源码版本按内容比较，缺失或不同时通过同目录临时文件替换。 |
| `data/.exposure-pending`、`captures/` | 恢复记录和采集数据由业务管理。构建不复制、不清理。 |
| `pzm/tpl_path/`、`pzm/img_path/`、`tarsier_log/pzm_sdk_log/`、`work_dir/PZM4343Z/`、`work_dir/PZM3543Z/` | 预建可写目录，保留模板、图像、日志及型号工作文件。 |

可在已生成 Makefile 的主工程目录执行 `make deploy-runtime` 单独补齐文件。每次构建都会执行一次部署检查，未改源码时不会因此重新链接。由于该检查依赖 FORCE，主工程的 `make -q` 即使无需重新链接也会返回 1，可用 `make -n` 查看待执行命令。普通 `make clean` 保留运行文件，删除整个构建目录会删除其中的运行数据，清理前请备份。系统级安装和 Qt 依赖打包留到阶段 8。

从仓库根目录运行 `bash tests/pzmapi/test-deployment.sh`。脚本在 `build/` 下新建并清理专用临时目录，验证自定义 DESTDIR、首次及重复构建、缺失配置补齐、库更新、清理重建、跨目录启动及部署副本的加载和卸载。只运行测试程序，不启动正式应用或调用真实 SDK 函数。

## 阶段 4 Linux 电源功能边界及复测

- 退出确认只关闭 Tarsier，仍受未保存原图保护。需要关机或休眠时请使用操作系统功能。系统设置两项时间均禁用并显示“暂不支持”，旧 INI 的 `System/sleepTime`、`System/shutdownTime` 不再读取或改写。
- 原 `RtuSerial/isAutoOff=1` 仅控制收到电池电压数据时的提醒，默认 0。普通轮询读取电量百分比（寄存器 14），不额外请求电压（寄存器 15）。百分比仍按原规则显示颜色。收到电压时沿用原有阈值，低电压提示可延后十分钟；更低一级立即提示。电压恢复或控制器断开后清除提醒。
- 采用阶段 3.1 的目录外构建命令，将输出目录改为 `build/stage4`，套件列表为 `tarsier fpdsettings mainwindow mycontroller mainwindowcontroller pzmapi pzmlifecycle`，主程序仅构建。两个控制器套件需要回环监听权限。可在主窗口测试目录执行 `QT_QPA_PLATFORM=offscreen ./tst_mainwindow exitOnlyClosesApplication lowBatteryOnlyWarns`，在设置测试目录执行 `QT_QPA_PLATFORM=offscreen ./tst_fpdsettings unsupportedPowerOptions`。
