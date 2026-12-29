# BUPT Talk

在同一局域网内，两台 Windows x64 电脑可以直接用 SIP 地址互拨语音或视频。桌面客户端提供双画面、静音与摄像头控制、设备选择、联系人、通话记录、SIP 消息筛选，以及音视频分流统计与 CSV 导出。

## 运行客户端

完整解压 `BUPT-Talk-1.0.0-Windows-x64.zip`，保留全部子目录。运行包自带 Qt、SQLite 插件和媒体运行库。

- **一台电脑**　双击 `双窗口自测.cmd`。等两个窗口都显示就绪，在 A 端点“视频通话”，在 B 端点“接听”。两边的本地预览和远端画面都应出现色条。打开“网络质量”，等十几秒再导出数据。自测使用空声卡和测试视频源。
- **两台电脑**　分别运行 `BUPT-Talk.exe`，在“设置”选择互通的局域网 IPv4、麦克风、扬声器和摄像头。复制首页紫色区域的本机 SIP 地址给对方。在输入框填入对方地址，例如 `sip:192.168.1.101:5060`，选择语音或视频。接通后互相确认声音和实时动作，再换方向拨打。

客户端同时管理一通电话，采用 IPv4 UDP 直连。默认 SIP 端口 5060，媒体从 4000 开始。请使用可信且允许设备互访的实验网。当前版本不含注册服务器、加密传输或跨 NAT 穿透。

## 从源码构建

双击根目录的 `build-gui.cmd`，或在工程根目录打开 PowerShell 执行以下命令。第一次联网构建会校验并解压固定版本的依赖。已有离线依赖包时，先把里面的 `.deps` 解压到与 `CMakeLists.txt` 同级，再加 `-Offline`。

```powershell
.\build-gui.cmd -UiTest -Loopback
```

该命令编译桌面与命令行程序，执行协议、界面、分析脚本和双进程联调测试，生成 `out/BUPT-Talk-1.0.0-Windows-x64.zip`。开发版主程序位于 `build-win/gui/BUPT-Talk.exe`。图形测试需要已登录的 Windows 桌面，运行前请退出两个自测窗口。

## 工程与实验材料

| 任务 | 入口 |
|---|---|
| 启动、设备配置、记录和 CSV 导出 | [客户端使用说明](docs/usage.md) |
| 工具链、依赖、离线构建、打包和换机检查 | [构建说明](docs/build.md) |
| Qt 界面、异步调用与持久化 | [架构和接口](docs/integration.md) |
| 使用 A 的命令行程序与开发版联调 | [命令行参考](docs/console.md) |
| 核心版回环抓包、SIP 与 SDP | [组员 A 的独立实验记录](docs/report/sip-sdp.md) |
| 集成版界面验证、RTP、RTCP 和等时长对比 | [组员 B 的实测记录](docs/report/media-tests.md) |
| 双机演示顺序、抓包和结果登记 | [现场验收清单](docs/acceptance.md) |

`src/core` 与 `src/media` 封装 PJPROJECT。`src/ui` 在独立线程调用 `ICallService`，并在 Qt 主线程刷新控件。`src/storage` 使用本地 SQLite。`tests/ui` 和 `tests/core` 覆盖真实核心以及打包后的双窗口互拨。`packaging` 收集运行库与第三方许可。

原始实验数据和依赖包由组内单独保存。Git 仓库仅跟踪源码、构建清单、测试程序和分析文档。
