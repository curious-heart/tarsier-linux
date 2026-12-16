# Tarsier Linux 参考 Demo

面向合作方二次开发的 Linux x86_64 桌面工程。Demo 演示通过 Modbus RTU 与 DR 下位机通信，以及通过有线以太网接收 PZM 4343Z、3543Z 图像。项目保留 Modbus TCP、Wi-Fi 和“无探测器”模式。

[二次开发指南](docs/developer-guide.md)提供配置说明、源码入口、模块复用方法、离线回归命令和故障排查。

## 开发环境

- Qt **5.15.2 Desktop GCC 64bit**，使用 qmake、C++11、G++ 和 GNU Make。
- Qt 模块包括 Core、Gui、Widgets、SerialBus、SerialPort、Network、Xml 和 WebSockets。桌面运行需要相应的 Qt 平台插件，TIFF 读写需要 Qt TIFF 插件。触控输入可使用 Qt Virtual Keyboard。
- 源码包含 PZM SDK 4.4.1 的 Linux x86_64 头文件、动态库和配置模板。验证环境为 Fedora Linux 43 x86_64，其他发行版的兼容性需在目标环境确认。参见[环境记录](00.proj-works/01-environment.md)。

## 从干净目录构建

在仓库根目录用 Bash 执行。Qt 安装位置不同可设置 `TARSIER_QT_ROOT`。下列命令使用 `build/demo2.8/full/tarsier`，与隔离启动脚本的参数对应。

```bash
(
  set -e
  root="$PWD"
  qt="${TARSIER_QT_ROOT:-$HOME/Qt/5.15.2/gcc_64}"
  test "$("$qt/bin/qmake" -query QT_VERSION)" = 5.15.2
  mkdir -p build/demo2.8/full/tarsier
  cd build/demo2.8/full/tarsier
  "$qt/bin/qmake" "$root/tarsier/tarsier.pro" -spec linux-g++ CONFIG+=debug
  make -j8
  test -x ./tarsier
  test -r data/base.xml
  test -r data/settingCfg.ini
  test -r pzm/sdk_4.4.1/PCConfig.ini
  test -r pzm/sdk_4.4.1/ComApi/x64/libComApi.so.1
)
```

Qt Creator 可打开 [tarsier.pro](tarsier/tarsier.pro)，选择 **Desktop Qt 5.15.2 GCC 64bit**，启用目录外构建后运行 qmake 和构建。

程序以可执行文件所在目录作为运行根目录，因此该目录应由普通用户读写。构建补齐缺失的配置和 SDK 文件，保留已存在的配置。运行数据和恢复记录也保存在该目录。换用其他目录前请核对已有数据和未完成记录。

## 首次离线验证

构建后从仓库根目录执行以下命令。脚本同样支持 `TARSIER_QT_ROOT`，依赖 Bash、GNU timeout、bubblewrap 和创建隔离命名空间的权限。

```bash
bash tests/startup/test-startup.sh demo2.8
```

预期得到 `PASS initial`、`PASS restart`、`PASS missing` 和 `PASS broken`。脚本用正式程序的临时副本验证启动、配置保存及回显、错误提示和退出。副本使用独立网络、设备目录及离屏插件。“无探测器”模式仍可连接下位机，离线演示请使用上述隔离流程。

## 现场配置入口

交付源码时，开发者可按[部署与验收步骤](docs/developer-guide.md#release-部署与验收)在装有 Qt 5.15.2 的电脑上构建。交付给未安装 Qt 的 Linux x86_64 工作电脑时，使用 [deploy_tarsier.sh](deploy_tarsier.sh) 生成运行目录和压缩包。参见[打包到未安装 Qt 的工作电脑](docs/developer-guide.md#打包到未安装-qt-的工作电脑)。

在部署环境启动前，按开发指南核对运行目录中的配置和系统权限。通过系统设置明确选择探测器及下位机接口，空配置和旧型号保留待选择状态。使用有线 PZM 时，由操作系统预先配置本机静态 IPv4，应用只读校验。现场程序还会监听 WebSocket 端口 65432，应按部署网络的访问边界配置。

已验证的离线路径及实机待验证事项见[设备交互核对](00.proj-works/04-device-interaction-audit.md)。
