# BUPT Talk · 通信与媒体

两台 Windows x64 电脑通过局域网 IPv4 地址直接发起 SIP 呼叫。`bupt_core` 是供 Qt 调用的 C++17 库，`bupt-call.exe` 是可以独立联调的命令行客户端，附双画面监视窗口。正式 Qt 拨号页、联系人、通话记录及最终打包由 B 整合。

**已解压测试包**时，双击 `start.cmd`，选择并输入本机局域网 IPv4。另一台电脑同样启动后，按下文互拨。要在一台电脑上自动自测，可双击 `selftest.cmd`，需要 Python 3.7 或以上版本。测试包中不包含编译器。源代码仓库中的两个启动脚本位于 `scripts` 子目录。

## 先跑一次本机测试

在仓库根目录打开 PowerShell。已有编译产物时可直接执行第二条命令。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1
python .\tests\core\loopback.py
```

第一条命令在项目目录内下载校验依赖、编译并运行单元测试。第二条命令需要 Python 3.7+，只连接本机的两个进程，用空声卡和色条代替真人音视频。通过时输出 7 个场景的 `PASS` 和 `PASS clean shutdown`。查看设备可运行 `.\build-win\bin\bupt-call.exe --devices`。

## 在两台电脑上互拨

把 `build-win/bin` 中的 `bupt-call.exe` 和旁边的五个 DLL 放进同一文件夹，复制到另一台 Windows x64 电脑。也可使用本地生成的测试压缩包。双方在该文件夹打开 PowerShell，分别填入自己在同一个局域网中的实际 IPv4。示例中甲机为 `192.168.1.100`，乙机为 `192.168.1.101`。

```powershell
# 甲机
.\bupt-call.exe --bind 192.168.1.100 --panel
# 乙机
.\bupt-call.exe --bind 192.168.1.101 --panel
```

看到 `READY` 后，在甲机的程序里输入 `video sip:192.168.1.101:5060`，乙机看到 `Incoming` 后输入 `answer`。接通后双方分别说话、做动作。任意一方输入 `hangup`，等两端出现 `Idle` 后交换方向，再试一次 `voice`。不指定 `--bind` 时只监听本机回环地址。

| 输入 | 作用 |
|---|---|
| `voice sip:对端IP:5060` 或 `video sip:对端IP:5060` | 呼出语音或视频，支持 `sip:用户名@IP:端口` |
| `answer`、`reject` | 接听或拒绝来电 |
| `cancel`、`hangup` | 主叫取消未接通的呼叫，或任一端挂断已接通的通话 |
| `mute`、`unmute` | 关闭或恢复本端麦克风发送 |
| `camera-off`、`camera-on` | 暂停或恢复本端视频采集和发送 |
| `devices`、`select 1 3 0` | 先列举设备，空闲时按麦克风、扬声器、摄像头的顺序选择 ID，-1 为默认值 |
| `status`、`quit` | 查看状态或退出 |

当前版本仅供可信实验局域网使用。SIP 与媒体通过 UDP 明文传输，没有服务器注册、身份验证和公网穿透。请勿把端口映射到公网。默认信令端口为 UDP 5060，媒体使用从 UDP 4000 开始的端口段，联调时两台机器都需允许该程序在相应的实验网络通信。

## 项目资料

- [环境、构建、依赖来源与问题定位](docs/build.md)
- [供 B 使用的接口及线程约定](docs/integration.md)
- [A 部分报告草稿与实测包号](docs/report/sip-sdp.md)
- [双机抓包操作、验收清单与答辩](docs/acceptance.md)

原始抓包、设备日志、依赖及编译产物保留在本机，不随仓库公开。请用本组实际的双机测试结果完成报告。
