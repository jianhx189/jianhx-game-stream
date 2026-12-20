# MiniStream 被控端控制台

Qt 6 Widgets 原生 Windows 程序。本机自检通过 GetExtendedTcpTable 等接口读取监听状态。用户发起的网络检测会发送直连 HTTPS、STUN 和局域网 UPnP、NAT-PMP 查询。

- 退出时在侧栏或托盘选择「退出并停止服务」。控制台收到脚本成功退出码后才会退出。关闭窗口只收起到托盘。
- 概览：Sunshine HTTP / mslink TCP 监听状态。
- 管理：启动、停止、重启限定安装目录内的服务；通过 gui-action.ps1 申请 UAC，停止或重启前提示中断风险。
- 设置：保存隧道端口和 Sunshine ping_timeout，保留其他配置并备份原文件；保存后需手动重启与同步网络配置。
- 诊断：截取日志末尾并隐藏凭据行及 IPv4，可导出状态和脱敏日志。

运行 `MiniStreamHost.exe --root <已安装被控端目录>`。root 必须包含 mslink.exe、sunshine/sunshine.exe 与 _internal/gui-action.ps1；独立打开控制台只能查看本机端口。运行日志可能包含设备信息，分享前仍需人工检查。

使用 Qt 6.9.3 / MSVC 2022，qmake host-console.pro 后 nmake。中文路径下 Windows RC 需 code_page(65001)，或使用 ASCII 构建目录。需要与编译工具链匹配的 VC143 CRT。

不替用户自动修改防火墙，不扫描公网，不重置配对，不展示密码；高级 Sunshine 配置由侧栏打开本机管理页面。


第二轮已加入现代 IT 工作台、真实认证客户端与性能遥测；详见仓库 `docs/UI改版与被控端控制台.md`。状态文件为同目录 `mslink-status.json`，要求配套新版隧道，5 秒后标记过期。媒体数据由新版主控端开始串流后回传。隧道仍只支持单个认证客户端。Powered by jianhx2026。

## 2.3.7 线路检测

- 默认只读检测。勾选临时映射后，只有外网服务明确返回端口未通过时才尝试申请。优先使用能核对当前规则的 UPnP，未发现匹配的 UPnP 服务且 NAT-PMP 返回的 WAN 地址与直连出口一致时使用 NAT-PMP。用户仍可手动选择。
- NAT-PMP 请求两个同端口临时租约，申请时长为 300 秒，根据较短的租期安排续租。停止续租会等待网关回收规则。协议格式见 [RFC 6886](https://www.rfc-editor.org/rfc/rfc6886.html#section-3.3)。
- 仅在本机监听有效时附带 IPv6。公网 IPv4 邀请可携带同端口的 IPv6 地址，FRP 邀请可单独勾选附带本机 IPv6 和本地端口。开启此项会向接收方提供本机公网 IPv6 地址。
- 主控端比较 TCP 握手与三次带认证的 UDP 往返。两条线路均可用时先比回包数，再比往返中位数。延迟相差 3 毫秒以内优先 IPv6。已连接线路优先保留。小包结果不能推算视频吞吐或丢帧率。
- “我的设备”支持重新选线。重新检查当前设备前会提示断开。保存线路不保留一次性配对凭证。设备口令继续使用现有的本机加密存储。
- STUN 仅检测映射条件。该版本未增加双方协商式 UDP 打洞。媒体流仍未加密，邀请仅分享给可信设备。

在 Windows 的 Qt 6 / MSVC 开发环境使用 `qmake routes.pro` 和 `nmake` 编译 `源码/tests` 下的测试，再执行 `python run_routes.py <mslink.exe 路径> <routes.exe 路径>`。测试使用本地回环的 TCP 36411、UDP 36412 和模拟网关 UDP 5351。执行 `node invitation_web.cjs` 可离线验证网页交接。
