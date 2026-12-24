# B 的 Qt 对接入口

接口位于 [ICallService.h](../src/api/ICallService.h)。当前提交提供可直接调用的实现，双方仍需确认此接口和 Qt 工程配置。Qt 端可先实现同一接口的模拟服务。真实实现入口为 `bupt::createCallService`。

## 构建和线程

选择与核心相容的 Windows x64 MinGW Qt 套件，在根项目添加 Qt 应用目标。MSVC 生成的二进制不能直接链接本构建的 GCC C++ 库。以下为 B 创建目标后的接法。

```cmake
target_link_libraries(bupt_gui PRIVATE bupt_core Qt6::Widgets)
```

每个进程只创建一个服务。建议在专用 QObject 工作线程中完成服务的创建、命令执行、定时轮询和销毁。Qt 主线程持有两个原生 QWidget，保持事件循环运行，不同步等待工作线程。用队列连接把命令发往工作线程，反向将事件值传回 UI。跨线程传递自定义类型时按 Qt 要求注册类型。

```cpp
#include "api/ICallService.h"
// 以下调用均在服务所属线程完成，localIp 来自用户选中的网卡。
bupt::Config cfg;
cfg.localIp = localIp;
auto service = bupt::createCallService(cfg);
// previewId 与 remoteId 在 GUI 线程由 QWidget::winId() 取得。
service->bindWindows({previewId, remoteId});
auto id = service->dial("sip:192.168.1.101:5060", bupt::Mode::Video);
// 工作线程的 QTimer 每 10 ms 调用一次，不在事件回调中嵌套 poll。
for (const auto& event : service->poll()) {
    std::visit([&](const auto& value) { dispatchToUi(value); }, event);
}
```

上面仅展示核心调用顺序，`dispatchToUi` 由 B 映射成 Qt 信号。完整命令与轮询示例见 [console.cpp](../tools/console.cpp)，原生窗口的生命周期参考 [VideoPanel.h](../tools/VideoPanel.h)。

## 事件与按钮

| 状态 | 可用操作 |
|---|---|
| Idle | `devices()`、`selectDevices(mic,speaker,camera)`、拨号 |
| Dialing / Ringing | `cancel(id)` |
| Incoming | 显示 `peer` 和 `mode`，接听 `answer(id)` 或拒绝 `reject(id)` |
| Connecting / Ending | 暂停重复点击，等待后续事件 |
| Connected | `mute(id,bool)`、视频时 `camera(id,bool)`、`hangup(id)` |
| Ended | 保存记录，解除窗口使用后回到 Idle |

- 视频呼出前或视频来电接听前调用 `bindWindows`。两个参数分别为本地和远端原生句柄的 `std::uintptr_t` 值。填零时 SDL 自建独立窗口。收到 Ended 前须保留控件。每次通话结束后清空绑定，下次重新传入。UI 退出时应先停止服务，再销毁窗口。
- `Session.id` 是本机递增的通话编号。命令使用此 ID，过期命令会抛出异常。`sipId` 为 SIP Call-ID，供双方日志和抓包关联。拨号初始事件中它可能为空。`started`、`connected`、`ended` 均为 Unix 毫秒，0 表示还未发生。按 `incoming`、`connected` 和 `reason` 区分未接、拒接和通话结束。相同状态可以再次上报，用最新快照刷新即可。
- `Signal` 只包含时间、收发方向、首行、Call-ID 和 CSeq。对同一会话的响应要用 CSeq 方法匹配。`Stats` 每条活动流约每秒上报一次，含方向、编码、双向累计包数、负载字节数、本端接收丢包和平均抖动。丢包估计为 `100 × rxLost / (rxPackets + rxLost)`，抖动从微秒换算为毫秒。缺数据的 `optional` 显示“暂无数据”。发送端字节差分不能直接等同于包含包头的链路速率。
- 捕获命令的 `std::exception`。异步错误通过 `Failure` 上报，媒体失败时同步检查当前会话状态。WMME 设备名使用 Windows 本地代码页，可用 `QString::fromLocal8Bit` 转换。程序只支持一条活动会话，额外来电返回 486。
