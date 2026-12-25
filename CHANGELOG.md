# Changelog

本文件记录版本级的变更，格式参照 Keep a Changelog。

## [Unreleased]

### Changed

- 仓库迁到 `turlamai-labs` 组织并公开（Apache-2.0），文档与 CI 里的仓库地址同步更新。
- 许可改为 Apache-2.0：`LICENSE` 为许可全文，文件头的版权行改为许可声明，README 的许可说明同步修改。

### Added

- `ExecDet`：确定性执行——进程内的周期激活（注册服务、服务发现、初始化、kRun、终止），kRun 落在不漂移的时间栅格上，时间戳取名义时刻；上一周期超限返回 `CORE_E_TIMEOUT`、激活照常；随机数（SplitMix64）与工作线程池保证数据确定性（每个元素的随机数只取决于种子、周期号和序号）；`ExecDetMaster` 以 M-of-N 同步多个客户端的激活时刻，首个 kRun 对齐全局时间。对齐 AP 的 DeterministicClient。
- `Bridge
- `Gw`：`Sm` 各绑定之间的服务网关——静态路由表（来源绑定、服务号 → 目标绑定），`Sm` 新增可选的未路由钩子（`Sm_BindingSetUnrouted`）和 `Sm_BindingForward`；没有端点处理的报文先交网关，网关查表后经目标绑定原样转发，请求、应答和事件通知同样路由；没有路由时期待应答的请求照旧回 `E_UNKNOWN_SERVICE`。DDS 参与者由此可以调用 MCU（`Bridge` 绑定）上的服务并收到事件。
- `Dds`：`Sm` 的 DDS 绑定——RTPS 2.3 over UDP 的最小子集（静态发现、DATA/HEARTBEAT/ACKNACK/GAP、reliability/durability/deadline、历史重传），负载为序列化的 SOME/IP 报文；`Dds_BindingInit` + `Dds_ForwardToBinding` 接入 Sm。`：与同一 ECU 内 MCU（chassis）之间的片间链路，SoC 端。统一信封（起点 `B5 5A C3 3C`、版本、标志、通道、长度、序号、同步时间戳、CRC32 IEEE 802.3），整条 SOME/IP 报文或原始数据块作为负载；链路本身是一个 Sm 绑定，MCU 提供的服务在本端的代理注册在它上面，MCU 发给本 SoC 的请求交给配置里的本地绑定；静态路由表；接收环按字节重新同步，坏帧只丢一个字节；序号只计数不丢帧；可选 E2E 钩子；七类计数。`ports/host/Bridge_Udp.c` 为开发主机上的 UDP 参考传输。与 chassis 的 `Bridge`（#23）共用信封和 `Bridge_Types.h`，两仓以同一条黄金帧验证。E2E 模块与本模块钩子的适配属于项目层（见 architecture.md）。Closes #54。- `Dds`：`Sm` 的 DDS 绑定——RTPS 2.3 over UDP 的最小子集，用于与第三方参与者（他厂 SoC 上的 AP 应用、SOME/IP over DDS 实现、记录工具）互通，与负责 MCU 片间链路的 `Bridge` 并存。静态发现（无 SPDP/SEDP），DATA/HEARTBEAT/ACKNACK/GAP，QoS 子集（reliability、durability、deadline），可靠写者保留历史并按 ACKNACK 重传，读者只跟踪期望序号、不做乱序缓存；负载为序列化的 SOME/IP 报文。`Dds_BindingInit` 创建经指定写者的 Sm 绑定，`Dds_ForwardToBinding` 为读者侧监听器。`ports/host/Dds_Udp.c` 为主机参考传输。与 AP 的完整互操作（动态发现、XTYPES）另立。Closes #55。
- `Rdiag`：远程诊断会话的车端（dispatch 契约第 4 节）——`open-session`/`close-session`/`sovd-request` 指令，`session-opened`/`session-closed`/`sovd-response` 事件；路径按资源前缀授权，只读会话只接受 GET，读写会话需配置 `allowReadWrite`；请求以会话模式经 `Sovd_Handle` 执行并恢复原模式；事件在通道忙时排队，由主函数补发（`SRS_Rdiag_00001`–`SRS_Rdiag_00006`）。测试注册表里重复的 `test_ota` 条目同时去掉。
- `Json_FindLast`：取同名成员最后一次出现的原始 token（`SRS_Json_00003`）；`Json_Find` 遇到只是长得像键、后面没有冒号的文本时继续向后找，不再原地循环。

- 仓库基础：专有许可、编码与注释规范、注释规范自动检查、CI（gcc 和 clang 两种编译器编译并运行单元测试）。
- `Core_Error`：全模块共用的错误码和名称转换。
- `Osal`：线程、互斥、条件变量、单调时钟的抽象层和 POSIX 移植，对象由调用方静态分配。
- `Exec`：运行管理——机器状态（Startup、Running、Restart、Shutdown）、功能组状态机、配置生成的切换表、项目回调。
- `Log`：分级日志——六个等级、按模块过滤、单调时钟时间戳、项目提供的 sink，线程安全。
- `Osal`：新增原子读写和命名共享内存。
- `Ipc`：本机进程间消息通道——共享内存里的固定槽位环，无锁，线程和进程两种测试。
- `SomeIp`：SOME/IP 报文头与负载序列化——所有基础类型、字符串、字节字段、向量，大端，边界检查；整条消息的序列化与解析。
- `Sm`：SOME/IP 服务运行时——一个绑定挂一个传输，代理发调用/收响应/收通知，骨架收请求/发响应/按客户端发通知；按 tick 超时，全部静态分配。
- `SomeIpSd`：SOME/IP 服务发现——一个代理同时做服务端和客户端，Offer/Find/Subscribe/Ack 四种报文、初始等待/重复/主阶段、按已知客户端地址授权订阅、组播回调；全部静态分配，测试用两个代理和一条虚拟网络对通。
- `Crypto`：密码服务——密钥槽（用途位、代数）、AES-128-CBC/CMAC/GCM、SHA-256（一次与多段）、HMAC-SHA-256、随机数；算法由一次绑定的引擎表提供，栈内不实现算法。主机参考引擎 `ports/crypto/Crypto_OpenSsl.c` 在安装了 OpenSSL 时编译并用公开向量测试；逻辑测试用桩引擎。
- `SecOC`：以太网报文保护——整条 SOME/IP 报文后追加 4 字节新鲜值和截断 AES-CMAC，经 `Crypto` 计算；接收端校验 CMAC 并拒绝重放（新鲜值必须更新），拒绝计数可读。`Sm` 绑定新增成对的保护/校验钩子（`Sm_BindingSetSecurity`），`SecOC_Bind` 一步安装。
- `KeyM`：密钥管理——密钥槽的属主、用途与状态（EMPTY/READY/STAGED）；产线导入、HMAC-SHA-256 派生（不授予 EXPORT）、GCM 解包暂存与提交的两步更新、权限检查（供 Iam）、SHA-256 信任锚的安装与校验。
- `SecBoot`：安全启动——镜像清单（证书经 KeyM 信任锚、签名经项目移植回调）、分块 SHA-256 与长度比对、A/B 槽的 TRIAL/VALID/BAD 状态与尝试回退、记录持久化接口。
- `IdsM`：本地入侵检测——上报事件与轮询计数两类传感器，窗口阈值触发一次告警（严重度、增量），四分之一阈值解除，告警计数可读。
- `Iam`：访问控制——进程对资源的权限规则表（初始化安装、运行时授权与撤销、拒绝计数）；`Sm` 绑定新增访问钩子和属主进程号（`Sm_BindingSetAccess`、`Sm_BindingSetProcess`），发送与分发前经 `Iam_SmAccess` 检查。
- `Persistency`：掉电安全的键值存储——分块记录（头 + CRC-32），写前日志（新记录 flush 后才释放旧块），打开时按序号恢复并忽略损坏记录，无空闲块时擦除非最新记录的块；后端是移植接口，主机参考实现 `ports/persistence/Persistency_File.c` 用文件保存区域。
- `Ucm`：更新管理——验签的软件包（头 + 清单 + 证书 + 签名，走 SecBoot 同一条验签路径），分块写入并哈希镜像、按清单校验，全部通过后激活 A/B 槽，状态经 Persistency 保存；启动正常 `Ucm_Confirm`，失败 `Ucm_Rollback`。
- `Osal`：新增纳秒单调时钟 `Osal_ClockGetNs` 和绝对等待 `Osal_SleepUntilNs`（已过时刻立即返回，信号不打断），作为 TimeSync 和确定性调度的时钟基础；修复 Osal.h 后半部分丢失的 Doxygen 标记，头文件检查器支持 `Type *name` 形式的指针参数。
- `TimeSync`：全局时间基准——同步时间 = 单调时钟 + 偏移 + 速率修正的漂移；样本刷新偏移并计跳变，频差以 ppb 修正且时间连续；超时无样本进入 HOLDOVER；`ToMonotonic` 把截止时刻换算到单调时钟供绝对等待，确定性调度和 TimeSync 的记录打时间戳都基于它。
- `Sched`：确定性调度——静态调度表按偏移顺序执行，每条目用 `Osal_SleepUntilNs` 等到单调时钟上的绝对时刻，超周期起点由项目经 TimeSync 从全局时间换算；迟到和 WCET 超限只计数并报告给监控回调，不跳过、不修复；全局时间纠正后 `ReAnchor` 在下一个超周期生效。
- `Crc`：AUTOSAR CRC 库的五个例程（CRC-8 SAE J1850、CRC-8 H2F、CRC-16 CCITT-FALSE、CRC-32、CRC-32 P4），按位计算、可续算，公开校验值测试；Persistency 的记录校验改走它。
- `E2E`：端到端保护——AUTOSAR Profile 1/2/4/5 的 Protect/Check（计数器、Data ID、CRC，状态 OK/OKSOMELOST/REPEATED/WRONGCRC/SYNCERR），与其他 AUTOSAR E2E 实现互通。
- `Phm`：进程健康监控——Alive、Deadline、逻辑三类监督按检查点上报，首次违规调用反应回调并把实体置为 FAILED（之后检查点忽略），项目重启后 `Restart` 重新开始；状态与失败数可读。
- `Dm`：SoC 侧诊断——UDS 服务器（会话、安全访问 seed/key 与锁定、读写 DID、例程控制、DTC 读取与清除、复位）经 DoIP 收发，DID/例程可按目标转发到 chassis 的 Dcm；S3 超时回默认会话。
- `Net`：套接字抽象——固定池的 TCP/UDP 套接字，监听/接受/连接都带等待上界，收发超时、选项、poll 多路复用与回调登记；POSIX 后端用 BSD 套接字。
- `Sovd`：车辆诊断服务（ISO 17978）——HTTP 请求行解析、/vehicle 资源树（应用、故障、数据、配置、日志、更新、诊断入口）的 JSON 编解码与状态码、只读/读写访问模式、WebSocket 帧编解码；传输由项目或 Connectivity 提供。
- `Json`：core 的极小 JSON 编解码——游标式写入器（可只测长度、溢出不越界）、按键取值与类型化解析（含 `\uXXXX` 解码）；Sovd 改为复用它，Connectivity 与 Ota 后续共用。
- `Conn`（Connectivity）：到 dispatch 的出站会话——换行分帧的 JSON 契约（hello/welcome、ack、指令验签与严格递增序号）、事件重发与超时丢弃、断线重连；传输与 TLS 由端口提供。Closes #23
- `Ota`（Update）：更新代理——软件清单、包签名与逐组件 SHA-256 校验的下载、安装结果回报、重启续报与 confirm；一条待发事件跟随 Conn 的单待确认位。Closes #24
- 清理误提交的 `build-asan/` 构建产物，`build-asan/` 与 `build-clang/` 加入 `.gitignore`。
- 文档：架构（含与 `chassis` 的分工、信息安全的两半设计、SOVD 与 OTA 的完整链路、产品线划分）、路线（含信息安全、SOVD、更新与远程诊断阶段）、需求、agent 约定。

### Fixed

- `Conn` 的签名规则：指令的 `signature` 必须是最后一个成员，签名对象是去掉结尾的 `signature` 成员后的原文；payload 里的 `signature`（如 `download` 携带的清单签名）原样参与签名，`signature`、`sequence` 两成员按最后一次出现读取。对应 dispatch PR #14 的契约修订。
