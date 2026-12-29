# Windows x64 环境与构建

本版本使用 C++17、MinGW-w64 UCRT 及 CMake。构建入口为 [scripts/build.ps1](../scripts/build.ps1)，可以在包含中文的路径运行。所有依赖解压到 `.deps`。脚本不会安装系统服务，也不修改全局 PATH。

## 依赖

| 组件 | 固定版本与来源 | 用途 |
|---|---|---|
| PJSIP / PJPROJECT | [2.18 源码](https://github.com/pjsip/pjproject/tree/2.18) | PJSUA2、SIP、SDP、RTP/RTCP、PJMEDIA、DirectShow、WMME |
| MinGW-w64 | [WinLibs GCC 15.2.0、MinGW-w64 13.0.0 UCRT r3](https://github.com/brechtsanders/winlibs_mingw/releases/tag/15.2.0posix-13.0.0-ucrt-r3) | x64 POSIX SEH 编译器，内附 CMake 4.1.2 |
| Ninja | [1.13.1 Windows](https://github.com/ninja-build/ninja/releases/tag/v1.13.1) | 使用支持 UTF-8 路径的官方构建程序 |
| SDL2 | [2.32.10 MinGW](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10) | 命令行视频面板、PJMEDIA 运行依赖 |
| libvpx | [MSYS2 UCRT64 1.17.0-1](https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-libvpx-1.17.0-1-any.pkg.tar.zst) | VP8 视频编解码 |

视频路径采用 DirectShow 采集、PJMEDIA 处理、libvpx 编解码，桌面端由 Qt 直接绘制两路视频。与课件中的 FFmpeg 示例相比，本构建直接启用 PJSIP 的 VPX 后端，关闭 FFmpeg 依赖。音频由 WMME 连接设备，最终格式由 SDP 协商决定。PJSIP、SDL、libvpx 及工具链分别保留各自的许可，随包提供第三方材料时应一并保留相应声明。

## 图形客户端依赖

[Qt 6.12.1](https://www.qt.io/) 使用 MSYS2 的 UCRT64 动态库，包含 Widgets、Network、Sql、SVG 和 Qt Test。`scripts/qt-packages.sha256` 保存每个包的准确文件名和校验值。`scripts/qt_deps.py` 从 [MSYS2 UCRT64](https://repo.msys2.org/mingw/ucrt64/) 及镜像获取并校验文件，再解压到 `.deps/qt`。Qt 库与核心同为 x64 UCRT MinGW ABI。GUI 的运行库和命令行程序分目录存放。

## 从源码构建

在 Windows x64 准备 PowerShell、`curl.exe` 和支持 zstd 的 `tar.exe`，解压源码到可写的本地目录。进入有 `CMakeLists.txt` 的项目根目录。首次联网时需要能访问 GitHub、MSYS2 和 Python 软件源。脚本优先用本机 Python 3.7+，也可通过 `-Python` 指定解释器，缺少 Python 时自动校验并解压 [Python 3.12.10 嵌入发行包](https://www.python.org/ftp/python/3.12.10/python-3.12.10-embed-amd64.zip)。项目脚本只用标准库。

```powershell
# 构建正式客户端并打包
.\build-gui.cmd

# 使用离线依赖，运行界面、核心和数据分析测试并打包
.\build-gui.cmd -Offline -UiTest -Loopback -Jobs 8

# 单独构建 GUI，不运行界面联调也不打包
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Gui

# 只构建核心程序和官方参考客户端
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1
.\build-win\bin\bupt-call.exe --devices
```

`build-gui.cmd` 会传入 `-Package`，无参数双击时结束后等待按键。`-Package` 和 `-UiTest` 均自动启用 `-Gui`。每次构建都会运行 CTest 的协议测试。内存紧张时使用 `-Jobs 4`。

### 离线复现

1. 解压 `BUPT-Talk-1.0.1-source.zip`，进入包含 `build-gui.cmd` 的目录。
2. 在这个目录内直接解压 `BUPT-Talk-1.0.0-dependencies.zip`。确认存在 `.deps/gcc.zip`、`ninja.zip`、`pj.zip`、`sdl.zip`、`vpx.tar.zst`、`python.zip` 和 `.deps/qt-pkgs/` 中的全部文件。不要把依赖额外套一层目录，保留原压缩包。
3. 关闭自测窗口和正在运行的开发版，执行上面的离线命令。`-Offline` 禁止下载，缺失或损坏的包会显示文件名。不要跨机器复用 `build-win`、`.deps/build-drive.txt` 或解压后的工具链。

### 结果与复核

| 产物 | 用途 |
|---|---|
| `build-win/gui/BUPT-Talk.exe` | 开发版图形客户端，构建目录里还有测试依赖 |
| `out/BUPT-Talk-1.0.1-Windows-x64.zip` | 换机使用的独立运行包 |
| `build-win/src/core/libbupt_core.a` | 通信核心静态库 |
| `build-win/bin/bupt-call.exe` | 组内控制台，保留旁边五个 DLL |
| `build-win/bin/pjsua.exe` | 上游参考程序 |
| `build-win/bin/protocol-test.exe` | SIP 地址与信令解析测试 |
| `out/video-motion` | `-Loopback` 的双 720p、720p 对 480p 和连续丢失三个分片后的恢复日志 |
| `out/ui-results.txt` | Qt Test 的逐项结果 |
| `out/gui-test` 或 `out/measurement` | 联调截图、日志和 CSV，后者还包含本机 PDU 记录 |

`packaging/package.py` 从主程序、Windows 平台插件及 SQLite 驱动出发，使用 objdump 递归解析导入库。目标目录包含 36 个 EXE 和 DLL 文件，外加 `qt.conf`、许可、使用说明、自测入口及 `SHA256SUMS.txt`。测试程序与 Qt Test 不进入运行包。

```powershell
# 解压后复测最终包。此例将压缩包解到 out\portable 目录。
Expand-Archive -LiteralPath .\out\BUPT-Talk-1.0.1-Windows-x64.zip -DestinationPath .\out\portable
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tests\ui\portable.ps1 -Folder .\out\portable\BUPT-Talk-1.0.1-Windows-x64
```

`portable.ps1` 使用 Windows UI Automation 操作两个自测窗口，暂时清空本次进程的 SDK 和插件搜索路径，检查语音、视频、媒体按钮、网络质量、记录及信令。执行前需有可交互桌面，测试期间让窗口保持可见。测试会写入自测配置的本地记录。

### 重新采样

先备份 `out/measurement` 中要保留的证据，再执行下列命令。`-Measure` 自动启用 `-UiTest`，延长两通呼叫并记录本机测试进程收发的 PDU。此选项只作用于测试程序。重新运行将得到新的 Call-ID 和帧号。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Gui -Measure -Offline
```

上面的离线选项要求本地已有依赖缓存。数据分析与复核见[媒体实测](report/media-tests.md)。

## 本次排错记录

- 在中文路径下，MinGW 链接器最初找不到 `crt2.o` 和 Windows 系统库。脚本借助 `subst` 临时映射空闲盘符，并给 C 和 C++ 加上 `-no-canonical-prefixes`。结束时撤销本次创建的映射。后续构建复用 `.deps/build-drive.txt` 的盘符。如果该盘符被其他程序占用，先将本工程的 `build-win` 和该文本文件另行改名保留，再运行脚本选择新盘符。
- 首次拨号曾出现 `PJ_ETOOSMALL`，调试日志提示 `min_se >= 90` 断言失败。账户默认配置依赖已初始化的 UA。将 `AccountConfig` 构造移到 `libInit` 之后，回环呼叫恢复正常。
- SDL2 的默认 MinGW 链接参数会把终端客户端变成 GUI 子系统，导致在 PowerShell 中看不到交互输出。CMake 显式启用 `SDL2_NO_MWINDOWS`。
- 单向音视频时先对比双方选择的网卡 IPv4、SDP 中的 `c=` 地址和 `m=` 端口。再检查系统隐私权限、音频设备 ID、摄像头是否被占用及当前网络的防火墙策略。不要通过关闭整个防火墙排错。
