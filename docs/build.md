# Windows x64 环境与构建

本版本使用 C++17、MinGW-w64 UCRT 及 CMake。构建入口为 [scripts/build.ps1](../scripts/build.ps1)，可以在包含中文的路径运行。所有依赖解压到 `.deps`。脚本不会安装系统服务，也不修改全局 PATH。

## 依赖

| 组件 | 固定版本与来源 | 用途 |
|---|---|---|
| PJSIP / PJPROJECT | [2.18 源码](https://github.com/pjsip/pjproject/tree/2.18) | PJSUA2、SIP、SDP、RTP/RTCP、PJMEDIA、DirectShow、WMME |
| MinGW-w64 | [WinLibs GCC 15.2.0、MinGW-w64 13.0.0 UCRT r3](https://github.com/brechtsanders/winlibs_mingw/releases/tag/15.2.0posix-13.0.0-ucrt-r3) | x64 POSIX SEH 编译器，内附 CMake 4.1.2 |
| Ninja | [1.13.1 Windows](https://github.com/ninja-build/ninja/releases/tag/v1.13.1) | 使用支持 UTF-8 路径的官方构建程序 |
| SDL2 | [2.32.10 MinGW](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10) | 本地预览与远端画面 |
| libvpx | [MSYS2 UCRT64 1.17.0-1](https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-libvpx-1.17.0-1-any.pkg.tar.zst) | VP8 视频编解码 |

视频路径采用 DirectShow 采集、PJMEDIA 处理、libvpx 编解码、SDL2 显示。与课件中的 FFmpeg 示例相比，本构建直接启用 PJSIP 的 VPX 后端，关闭 FFmpeg 依赖。音频由 WMME 连接设备，最终格式由 SDP 协商决定。PJSIP、SDL、libvpx 及工具链分别保留各自的许可，随包提供第三方材料时应一并保留相应声明。

## 从源码构建

1. 准备 Windows x64、PowerShell、`curl.exe` 和支持 zstd 的 `tar.exe`。需要运行自动联调时准备 Python 3.7 或以上版本，脚本仅使用标准库。
2. 获取工程源码后，在仓库根目录运行以下命令。依赖包的下载 URL 和 SHA-256 均固定在脚本中。若网络需要代理，请为本次终端设置自己实际使用的 `HTTPS_PROXY`。
3. 等待 `100% tests passed`，再检查 `build-win/bin`。程序和五个 DLL 必须放在一起。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Loopback
.\build-win\bin\bupt-call.exe --devices
```

可用 `-Jobs 4` 降低并行度。已有下载缓存时可用 `-Offline`。离线换机时把 `.deps` 中的 `gcc.zip`、`ninja.zip`、`pj.zip`、`sdl.zip`、`vpx.tar.zst` 复制到新工程的同名目录，运行脚本即可。不要直接复制 CMake 缓存。

| 产物 | 说明 |
|---|---|
| `build-win/src/core/libbupt_core.a` | 通信核心，B 在同一 CMake 构建中链接 `bupt_core` |
| `build-win/bin/bupt-call.exe` | 组内联调程序 |
| `build-win/bin/pjsua.exe` | 官方参考客户端，可用 `--null-audio --bound-addr=127.0.0.1 --local-port=15064 --no-tcp` 启动，输入 `vid dev list` 查看设备，`q` 退出 |
| `build-win/bin/protocol-test.exe` | SIP 地址校验和信令摘要解析测试 |
| `SDL2.dll`、`libvpx-1.dll`、`libstdc++-6.dll`、`libgcc_s_seh-1.dll`、`libwinpthread-1.dll` | 运行时依赖 |

## 本次排错记录

- 在中文路径下，MinGW 链接器最初找不到 `crt2.o` 和 Windows 系统库。脚本借助 `subst` 临时映射空闲盘符，并给 C 和 C++ 加上 `-no-canonical-prefixes`。结束时撤销本次创建的映射。后续构建复用 `.deps/build-drive.txt` 的盘符。如果该盘符被其他程序占用，先将本工程的 `build-win` 和该文本文件另行改名保留，再运行脚本选择新盘符。
- 首次拨号曾出现 `PJ_ETOOSMALL`，调试日志提示 `min_se >= 90` 断言失败。账户默认配置依赖已初始化的 UA。将 `AccountConfig` 构造移到 `libInit` 之后，回环呼叫恢复正常。
- SDL2 的默认 MinGW 链接参数会把终端客户端变成 GUI 子系统，导致在 PowerShell 中看不到交互输出。CMake 显式启用 `SDL2_NO_MWINDOWS`。
- 单向音视频时先对比双方选择的网卡 IPv4、SDP 中的 `c=` 地址和 `m=` 端口。再检查系统隐私权限、音频设备 ID、摄像头是否被占用及当前网络的防火墙策略。不要通过关闭整个防火墙排错。
