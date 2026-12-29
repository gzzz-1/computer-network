# Qt 客户端与通信核心

[应用入口](../src/ui/main.cpp) 使用 Qt 6 Widgets，在同一套 CMake 工程内把 `bupt_gui` 链接到 `bupt_ui` 和 `bupt_core`。两种启动模式都调用 [ICallService](../src/api/ICallService.h) 的实际实现。空声卡与彩条仅用于回环测试源。

## 一次视频通话的数据流

1. `MainWindow` 校验地址、当前状态与可用摄像头。`CallPane` 为本次通话分别创建本地和远端帧缓存，放入 `Windows`。
2. `CallWorker` 属于独立的 QThread。它在同一线程中创建、使用并销毁服务，每 10 毫秒通过 QTimer 调用 `poll(0)`。命令通过 Qt 队列到达，工作线程先绑定视频输出，再发起或应答呼叫。呼入、挂断或其他状态变化以值类型批量返回。
3. `CallService` 处理 SIP/SDP，接通后 `Media` 建立声卡与编解码流之间的连接。VP8 编解码由 libvpx 完成。桌面端注册两个 PJMEDIA 被动渲染设备，分别接收本地预览和远端解码的 BGRA 帧。每路只保留最新一帧，Qt 在主线程按当前控件大小等比绘制。跨屏、缩放或恢复窗口时无需重新绑定 HWND。
4. `Session` 刷新按钮与计时。`Signal` 进入本地 SQLite 与信令视图。`Stats` 按媒体类型分流，网络质量页计算相邻采样的字节差分并绘图。`Failure` 保留错误提示。
5. 挂断后先处理 `Ended` 并落库，再接收 `Idle`。窗口关闭时工作线程请求终止通话并继续轮询，等服务释放后才关闭视频控件。下一次呼叫使用独立的帧缓存。

## 数据、身份和恢复

`Session.id` 供本进程路由命令，`sipId` 供两端和 Wireshark 核对。来电回拨优先解析 SIP Contact，避免从 From 取不到非默认端口。SQLite 的 `contacts`、`calls` 和 `messages` 分别保存联系人、通话和信令摘要，桌面端读取最近 5,000 条摘要。QSettings 保存已应用的网卡、端口和设备。自测 A、自测 B 和普通客户端各自使用独立目录及进程锁。

服务启动失败时进入设置页。重新应用会在工作线程销毁旧服务，并按新网卡与端口重新初始化。只有初始化成功后才保存新配置。详见 [MainWindow](../src/ui/MainWindow.cpp)、[CallWorker](../src/ui/CallWorker.cpp) 和 [Store](../src/storage/Store.cpp)。

## 事件与按钮

| 状态 | 可用操作 |
|---|---|
| Idle | `devices()`、`selectDevices(mic,speaker,camera)`、拨号 |
| Dialing / Ringing | `cancel(id)` |
| Incoming | 显示 `peer` 和 `mode`，接听 `answer(id)` 或拒绝 `reject(id)` |
| Connecting / Ending | 暂停重复点击，等待后续事件 |
| Connected | `mute(id,bool)`、视频时 `camera(id,bool)`、`hangup(id)` |
| Ended | 保存记录，解除窗口使用后回到 Idle |

- 视频呼出前或视频来电接听前调用 `bindWindows`。桌面端启用 `Config::frameVideo`，传入 `localFrames` 和 `remoteFrames`。渲染回调在返回前复制像素，界面隐藏时停止刷新。命令行面板仍传入两个 SDL 原生句柄，填零时由 SDL 建立窗口。每次通话结束后清空绑定，下次重新传入。UI 退出时应先停止服务，再销毁窗口。
- `Session.id` 是本机递增的通话编号。命令使用此 ID，过期命令会抛出异常。`sipId` 为 SIP Call-ID，供双方日志和抓包关联。拨号初始事件中它可能为空。`started`、`connected`、`ended` 均为 Unix 毫秒，0 表示还未发生。按 `incoming`、`connected` 和 `reason` 区分未接、拒接和通话结束。相同状态可以再次上报，用最新快照刷新即可。
- `Signal` 只包含时间、收发方向、首行、Call-ID 和 CSeq。对同一会话的响应要用 CSeq 方法匹配。`Stats` 每条活动流约每秒上报一次，含方向、编码、双向累计包数、负载字节数、本端接收丢包和平均抖动。丢包估计为 `100 × rxLost / (rxPackets + rxLost)`，抖动从微秒换算为毫秒。缺测时界面显示横线，导出字段留空。RTCP 往返时延、乱序与重复包计数保存在分流样本中。发送端字节差分不能直接等同于包含包头的链路速率。
- 捕获命令的 `std::exception`。异步错误通过 `Failure` 上报，媒体失败时同步检查当前会话状态。WMME 设备名使用 Windows 本地代码页，可用 `QString::fromLocal8Bit` 转换。程序只支持一条活动会话，额外来电返回 486。
