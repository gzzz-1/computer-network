# 双机联调和当面验收

## 开始前

1. 两台电脑记录 `git rev-parse --short HEAD` 或测试包版本，确认使用同一提交。用 `ipconfig` 找到同一实验局域网中的 IPv4。两人各戴耳机，避免扬声器回授。
2. 输入 `bupt-call.exe --devices` 或在正式 UI 中检查设备，确认麦克风、扬声器与摄像头的选择。参考 [启动方法](../README.md) 用实际网卡地址运行两端客户端。
3. 在 Wireshark 选择对应物理网卡。只截取双方同意的实验流量，例如甲端抓包过滤器可填 `udp and host 192.168.1.101 and (port 5060 or portrange 4000-4033)`，替换为乙的实际地址。若调整端口，同步更改过滤器。
4. 抓包从拨号前开始，等挂断收到响应再停止。每轮单独保存原始 pcapng，在记录表中注明抓包端和文件名。文件放在双方的受限共享目录。仓库中忽略 `captures/`、日志、pcap 和 pcapng。

## 双机记录表

下表是现场待填项目。记录时间、提交号、两端 IP、操作系统和设备后，逐行填写文件名、Call-ID、关键包号与实测现象。

| 场景 | 动作与检查 | 抓包索引及结果 |
|---|---|---|
| 语音 | 甲呼叫，乙接听。双方各说一句不同的话。甲静音、解除，乙挂断 | 待双机实测 |
| 视频 | 乙呼叫，甲接听。双方各做一个可辨认动作。乙关、开摄像头，甲挂断 | 待双机实测 |
| 拒接 | 甲呼叫，乙拒接。记录最终状态码和 ACK，确认两端能再拨号 | 待双机实测 |
| 取消 | 乙呼叫，振铃后取消。核对 CANCEL 与 INVITE 的两条响应及来电框关闭 | 待双机实测 |
| 换机运行 | 在另一台电脑仅解压运行包，交换角色连续呼叫，确认挂断后摄像头可再次打开 | 待双机实测 |

## 包号核对

- Wireshark 显示过滤器使用 `sip || sdp || rtp || rtcp`。如果非默认信令端口未识别，使用“解码为”将对应 UDP 端口指定为 SIP。A 使用抓包驱动记录的回环样例可先用 `udp.port == 15060 || udp.port == 15062`。B 的 Upper PDU 样例直接按 `sip`、`rtp.ssrc` 或帧号筛选。
- 复制客户端日志中的 Call-ID，用 `sip.Call-ID == "实际值"` 定位一次呼叫。先对照 INVITE、实际临时响应、最终响应和 ACK，再检查 BYE 或 CANCEL。截图中保留帧号、源和目的地址、CSeq 和消息摘要，必要时脱敏。
- 对照提议和应答的 `c=`、`m=`、`a=rtpmap`、`a=rtcp` 和媒体方向。再用实际端口查看两个方向的媒体包。B 统计带宽时取等长的稳定通话区间，注明是 RTP 负载还是链路总字节、方向和时间单位。
- 脚本支持常见 pcap/pcapng 内的 Ethernet 或回环 IPv4/UDP，跳过 IP 分片。它按 SDP 端口与负载类型列出 RTP 候选流，整份文件累计。复用端口时要在 Wireshark 中按时间和 SSRC 进一步区分。

```powershell
# 双机测试后提取摘要。若构建使用内置 Python，可将 python 换成 .\.deps\python\python.exe
python .\tools\analyze.py .\captures\video.pcapng -o .\captures\video.txt
# 可选。需要现有的 Npcap 回环支持，只抓脚本自己的本机测试端口
python .\tests\core\capture.py
```

## 两次呼叫如何比较

在接通后的前 15 秒保持正常说话和动作，等到 15 秒后再验证静音和摄像头控制。挂断后导出本次“网络质量”CSV，核对 Call-ID、主被叫和媒体方向。每次呼叫用一套文件名保存 pcapng、信令 CSV、媒体 CSV 和截图，再开始下一通。以下示例以完整采集的两份文件为输入，前缀从各自的信令日志读取。

```powershell
python .\tools\media_summary.py .\captures\voice.pcapng <语音Call-ID前缀> -o .\captures\voice-window.csv
python .\tools\media_summary.py .\captures\video.pcapng <视频Call-ID前缀> -o .\captures\video-window.csv
```

执行前把尖括号连同内容换成实际值。比较同一物理方向时，若交换主叫，语音的 caller→callee 要与视频的 callee→caller 对照。分别记录传输方向、媒体类型、窗口起止时间和有效载荷字节数。详见[数据口径](report/media-tests.md)。

## 答辩自查

1. **为什么 SIP 正常仍可能听不到声音？** SIP 成功表明呼叫已接通，还要检查 SDP 地址与媒体端口、声卡连接和双向 RTP 计数。
2. **如何区分取消和挂断？** 振铃时主叫发送 CANCEL 撤销尚未完成的 INVITE。接通后任一方可以发送 BYE。
3. **为什么取消时能同时看到 200 和 487？** 看 CSeq 方法。200 回复 CANCEL，487 结束原 INVITE。
4. **本组自己做了哪些内容？** 展示会话状态管理、通信接口、媒体设备连接、窗口绑定、统计及实测分析，并说明 PJSIP 与 libvpx 提供的能力。
5. **第 18 周展示什么？** 两人轮流拨号、接听、拒绝、取消、展示双向音视频，结合本组抓包解释建立与释放过程。第 19 周由 B 统筹提交，A 复核同版源码、EXE、运行库、说明、报告和提交状态。
