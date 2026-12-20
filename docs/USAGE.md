# 使用与升级 / User guide

## 被控端连接设置

1. 打开被控端，点击「运行本机自检」。按结果启动 Sunshine 或隧道，必要时修复 Windows 防火墙入站规则。
2. 打开「你要如何连接」，用「自动检测」查询出口 IPv4 和 STUN UDP 响应，或手动选局域网、公网 IPv4、公网 IPv6、FRP。同一网络请选择局域网并确认网卡。STUN 可以发现 NAT 映射，P2P 能否建立还需要双方互测。
3. 公网 IPv4 直连按界面将一个 TCP、一个 UDP 端口映射到被控端。默认是 TCP `14738`、UDP `14739`，以界面显示为准。公网 IPv4 直接位于本机网卡时只需检查防火墙放行。点击「校验端口映射」，两项外网校验都通过后才能分享公网 IPv4 邀请。若运营商或上游路由无法提供端口映射，可使用自己的 FRP。FRP 的公网和本机端口不同时启用自定义映射，复制 TCP / UDP 两个代理段到 frpc 配置。
4. 点「生成并复制邀请链接」，私发给主控端。可以粘贴到「导入邀请」，也可以在浏览器打开链接并允许启动 MiniStream。邀请含隧道口令，改口令后重新生成。可用的一次性授权会自动完成配对，其他情况可使用手动 PIN。
5. 更换口令时先结束正在进行的串流。对运行中的隧道应用新口令会发生短暂重启。主控端需更新口令并重新连接。
6. 关闭窗口时控制台收起到托盘。可由托盘或快捷方式重新打开。若要停服，请在「服务与诊断」主动停止。

本机自检、外网端口校验和真实串流检测各自有独立结果。公网端口通过后，可从另一网络导入邀请并开始串流，核对实际体验。

路由器开启 UPnP 时，可在「自动检测」勾选「外网校验未通过时，自动尝试 UPnP 端口映射」，也可在「公网 IPv4 直连」点击「用 UPnP 自动映射」。被控端确认路由器 WAN 地址与对外检测到的 IPv4 一致，再申请两个临时映射。已有同目标的规则可复用。保持控制台在托盘运行可续租，点击「停止 UPnP 续租」后规则按租约到期。外网的 TCP 和 UDP 校验通过后，才能生成公网 IPv4 邀请。

UPnP 只能设置本机直连路由器上的转发。双层 NAT 或运营商 CGNAT 下，外层映射仍可能不可用。跨网可以使用 FRP。P2P 打洞还需要两端互换候选地址，并对实际通路做验证。

## 公网 IPv6 和双栈邀请

1. 两端升级至 2.3.7。被控端点击「自动检测网络」。公网 IPv4 校验和 STUN 会直接走上联网卡，系统代理和路由保持原样。
2. 如果有公网 IPv6，选择本机地址并点击「启用 IPv6 监听」。确认后只重启隧道，当前会话会断开。可通过「关闭 IPv6 监听」撤销。运营商更换前缀后，请重新检测、启用新地址并重新邀请。
3. 只用 IPv6 时选「手动选择 → 公网 IPv6 直连」。要同时提供两种公网线路，先确认 IPv6 已监听，再通过 IPv4 外网校验，保留「邀请中同时提供 IPv6」勾选并生成邀请。
4. 主控端收到邀请后直接测试被控端的两个 IPv6 端口。TCP 握手和带认证的 UDP 回包都通过才可选择 IPv6。双栈邀请仍可选择公网 IPv4。若被控端已有另一条已认证会话，请先结束该会话。
5. 公网 IPv6 通常无需端口映射，仍需允许对应 TCP、UDP 入站。只有链路本地 IPv6、运营商过滤或路由器阻止入站时可使用 IPv4 或 FRP。此功能检测直接可达性，不会修改路由器 IPv6 防火墙。媒体未加密，邀请请仅私发。

## 两端角色与安装

Host 安装在实际运行游戏/桌面的 Windows x64 主机，Client 安装在操作电脑。获取同一正式 Release 的两份安装包，按 SHA256SUMS 校验。程序携带匹配的 VC143 运行库；安装器检测并按需运行微软 x64 Redistributable，失败时不继续。当前仍需更多干净 Win10/Win11 环境验证。

被控端安装时设置自己的隧道口令与端口，安装后可在控制台核对和复制。打开桌面「MiniStream 被控端」查看控制台。主控端首次启动时粘贴被控端生成的完整邀请链接。Sunshine 管理密码为可选自动配对信息；没有时使用手动 PIN。

2.1.3 起，新安装的隧道口令要求 12–64 个字母、数字或 `_ . @ -`；升级时已有口令可以原样保留，但建议尽快更换。隧道进程通过标准输入接收口令，任务计划与命令行里不会出现口令；安装日志也不再记录口令。主控端保存口令时使用当前 Windows 用户的 DPAPI（`dpapi:v1:`），旧版明文配置会在载入后原子迁移。2.1.4 修复了 2.1.3 在主控端首次保存配置和 `mslink` 启动失败清理上的回归；2.2.0 沿用这些修复与保护。安装包版本以 v2.3.3 Release 页和同版 `release-manifest.json` 为准；两端应配套升级。

## 连接后调整画质

1. 在主控端「我的设备」中导入邀请并连接。双线路邀请会分别测试 TCP 和 UDP，选择推荐线路或其他可用线路。已保存的设备也可以重新选线。
2. 串流中点击左侧悬浮按钮。若游戏锁定鼠标，按 **F12**。在「偏好设置」可以开关菜单、隐藏按钮或改快捷键。
3. 「画质与帧率」提供 720p、1080p、1440p 和 2160p，帧率从 30 到 240 FPS。可以拖动码率滑块、用加减按钮微调，或点「建议」套用当前分辨率和帧率的参考值。建议值只按视频规格计算，请结合实际网络选择。
4. 点「应用并重连」会短暂中断画面，主控端重新请求原应用。新画面正常渲染后保存设置。切页会保留草稿，点「恢复当前」或关闭浮窗可放弃修改。具体帧率取决于主机、解码器、显示器和网络。
5. 「连接信息」每秒刷新。如果网络丢帧持续上升，可降低码率。如果接收稳定而渲染落后，可检查解码和排队时间，尝试降低分辨率或目标帧率。没有有效视频样本时显示「—」。
6. 在「快捷控制」切换鼠标模式、性能统计或全屏，也可最小化、确认断开。Esc 返回串流。

## 被控端控制台

- 「连接」汇总主机状态、当前设备、自动检测和手动选择。勾选临时映射后，公网 IPv4 校验未通过时优先尝试 UPnP，未发现 UPnP 且网关支持 NAT-PMP 时再尝试后者。生成邀请前仍需外网校验。FRP 邀请也可附带已监听的 IPv6 线路。
- 「串流质量」汇总通道与媒体数据，包括接收和渲染帧率、网络丢帧、解码与排队耗时。
- 「服务与诊断」提供后台服务控制与检查。关闭窗口会收起到托盘。需要停止后台时选「退出并停止服务」。

## 指标口径

| 指标 | 实际含义 | 不要当成 |
| --- | --- | --- |
| 隧道 RTT / 抖动 | 隧道控制面心跳往返及其抖动 | 端到端鼠标/操作延迟 |
| 媒体流 RTT | 媒体层（Moonlight）报告的往返时间 | 隧道心跳 |
| 实际渲染帧率 / 接收帧率 | 主控端真正呈现的帧数 / 到达的帧数 | 编码端帧率上限或 GPU 能力 |
| 视频码率 | Sunshine 编码出的媒体平均码率 | 隧道重压缩后的码率；隧道不重压缩 |
| 网络丢帧 / 呈现丢帧 | 最终无法恢复的帧比例 / 呈现节奏丢弃的帧比例 | IP 丢包率 |
| 解码 / 帧排队 / 渲染 / 主机处理 | 主控端每帧各环节的平均耗时 | 网络延迟或服务器性能结论 |
| 发送队列 | 隧道内存排队字节，硬上限 4 MiB | 带宽或链路容量 |
| 主机发送速率 | 隧道 TCP + UDP 有效字节的差分 | 物理 UDP 是否可用 |
| UDP 探测 / 应答、认证拒绝 / 回包错误 | 隧道探测与拒绝计数 | 媒体质量评分 |
| 本地丢弃 | 未就绪、超限或重放拒绝导致的丢弃 | 网络丢包 |

判断顺序建议：先看通道是不是 `TCP · 兼容通道`，再看网络丢帧与 RTT，最后看解码与排队。解码正常而排队升高，优先检查呈现节奏与显示刷新率。

## 趋势、事件与新鲜度

- 趋势只保存最近 **300 个约 1 秒采样点**（约 5 分钟），页面可切换 60 秒或 300 秒窗口；被控端的趋势读取本机状态文件的尾部 300 行。
- 刚开始连接、断线期间或后台未更新时曲线是空的；超过 5 秒没有新报告，媒体指标显示“—”。这是设计行为，不是故障。
- 事件最多 **100 条**，同类别同文案 1 秒内只记一次，单条超长会被截断；主控端展示最近 6 条，被控端可按级别筛选。
- 历史与事件只驻留内存，重启程序即清空；需要留档请用“导出脱敏诊断”，并人工复核内容。

## 提示阈值

发送队列 > 1 MiB、媒体网络丢帧 > 2%、帧排队 > 30 ms、解码 > 16 ms 会给出文字提示；被控端在已有媒体采样时，另用 RTT > 100 ms、网络丢帧 > 2% 或排队 > 30 ms 判定“连接需关注”。这些阈值用于**定位问题**，不是体验评分或通过标准；未触发时页面会明确说明“当前采样未触发提示阈值”。

## 网络

连接地址和端口在被控端配置，并通过邀请发给主控端。公网 IPv4 直连使用界面列出的端口映射。FRP 的公网端口可以与本机不同，被控端会把公网端口写入邀请。

不要把 Sunshine 管理页面作为日常公网串流入口。自定义隧道不替代加密 VPN，请阅读 SECURITY。FRP 的 UDP 类型也可能由其他底层传输承载，实际延迟需实测。

## 连接与串流

测试连接后确认已配对，再打开应用或桌面。隧道连接不代表媒体已开始。控制台每秒显示实际后台上报；旧后台、错误根目录或过期采样不会显示伪造数据。媒体指标需要新版主控端正在串流且持续上报，两端版本过旧时对应项目保持“—”。

显示 TCP 兼容通道时媒体仍可能可用，但可能受队头阻塞影响。UDP 字节数包含逻辑媒体搬运（回退时走 TCP），不能单独证明物理 UDP 可用。游戏通常使用相对鼠标，桌面按需使用绝对鼠标。遇到输入异常先记录焦点、菜单、模式、画面/声音状态和时间。

## 升级与回退

结束串流后保存自己的配置与安装信息。Host 在已有目录覆盖升级，安装器会尝试识别旧 x86/x64 路径并保留隧道配置、Sunshine 配对与账号。不要只打开新 GUI 而继续运行旧 mslink；用状态文件 PID 对照实际后台。旧 Client 配置可能需要在新版向导重新填写。

2.1.3 首次载入旧主控端配置时，会把明文口令迁移为当前 Windows 用户的 `dpapi:v1:` 密文。迁移只影响本机文件：口令在内存中仍是明文，同一 Windows 用户可解密，网络传输也没有加密。回退到 2.1.2 或更早版本时旧程序读不到密文，需要重新填写口令；更换 Windows 用户或重装系统后同样需要重填。

如果正在使用 2.1.3：首次连接时保存总是失败、之后每次都要重填，或启动失败后首次连接卡住，属于 2.1.3 的已知回归，覆盖升级到 2.1.4 或更新版本即可，配置、口令和配对会保留。**全新安装不要使用 2.1.3。** 直接安装最新正式版，并让两端同时升级，才能使用新增的体验监测页面与历史/事件。

升级后核对两端版本、实际 EXE 路径、状态更新时间、认证设备和传输模式，再启动媒体。回退前同样结束连接并保留配置，避免不同版本组件混装。

## English quick start

Install Host on the PC running your game, and Client on the PC you operate. Use matching releases and verify SHA-256. On LAN enter the host's LAN IP; with FRP configure separate public TCP and UDP mappings and enter the real public ports. Keep your credentials private, complete pairing and launch a desktop/application. Telemetry appears only when the corresponding background process and media reports are current.

The controller's dark workspace has My Devices, Experience, Connection, Streaming Preferences and Guide entries; the Experience page shows the transport badge, tunnel RTT/jitter, rendered and received frame rate, bitrate, send queue, 60/300-second trends, media drop/pacing details, decode/queue/render/host timings, link counters and recent events. The host console has Overview, Connection Quality, Media Session and Services & Diagnostics pages with an event level filter. History holds at most 300 one-second samples and 100 events in memory; a 60-second or 300-second window can be selected, samples older than five seconds render as a dash, and no demo curves are generated. Queue above 1 MiB, media drop above 2%, queueing above 30 ms and decode above 16 ms only raise diagnostic hints, not a score. Tunnel RTT is not end-to-end input latency and media frame loss is not IP packet loss. End sessions before upgrading over the existing host directory and upgrade both ends together.
