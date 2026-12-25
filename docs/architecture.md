### Crypto 接口约定（两仓相同）

- 操作按密钥槽进行，调用方不直接拿密钥参与运算：`AesCbc`（整块，填充由调用方负责）、`AesCmac`（生成或校验，标签可截断到 1..16 字节）、`AesGcm`（加密认证，附加重认证数据）、`Sha256`（一次或分段）、`HmacSha256`、`RandomGenerate`。非对称验签（ECDSA、RSA）由 `KeyM` 之后的扩展项加入同一张引擎表。
- 密钥槽带用途位：加密、解密、MAC 生成、MAC 校验、导出、派生；每次变化递增代数（generation），擦除后代数保留。导入、生成、复制、导出、擦除、查询六个操作两仓同名。
- 返回码：校验失败 `CORE_E_STATE_VIOLATION`（与 chassis 的 `CRYPTO_E_VERIFICATION_FAILED` 对应），槽空 `CORE_E_NOT_FOUND`，用途不符 `CORE_E_NOT_ALLOWED`，引擎缺算法 `CORE_E_NOT_SUPPORTED`，标签比较恒定时间。
- 引擎是一次绑定的函数表（CBC、CMAC、GCM、SHA-256 三步、HMAC、随机数及其上下文大小），算法实现不在栈内：项目移植接芯片安全模块；主机上提供 `ports/crypto/Crypto_OpenSsl.c` 作为参考引擎，只在安装了 OpenSSL 时编译并用公开向量测试。
# 架构

### SecOC（以太网）报文保护

- `Sm` 绑定提供一对可选钩子（`Sm_BindingSetSecurity`，serviceId 0x28）：`protect` 在整条序列化报文后追加认证器，`verify` 在分发前校验并剥离；校验失败的报文不到达代理或骨架，`Sm_BindingReceive` 返回钩子的结果。
- `SecOC` 是这对钩子的实现：保护输出 = 原报文 ‖ 4 字节大端新鲜值（每条递增）‖ 截断 AES-CMAC（覆盖原报文与新鲜值），CMAC 经 `Crypto` 服务计算，栈内不实现算法。
- 接收端只接受新鲜值严格更新的报文：篡改、重放、长度不足均拒绝并计数（`SecOC_GetDropCount`），返回 `CORE_E_STATE_VIOLATION`。发送端复位或计数回绕后由 `SecOC_SetReceiveFreshness` 下调基线。每条绑定可装不同实例、不同密钥；网关转发时按出口绑定重新保护。
- 与 chassis 的 CAN/LIN SecOC 的差别：那边按 PduId 配置新鲜值与数据 ID，这边对整条 SOME/IP 报文做认证，服务 ID、方法 ID 都在认证范围内，不需要额外的数据 ID。

### KeyM 密钥管理

- 密钥材料只在 `Crypto` 的槽里，`KeyM` 按密钥号记录状态、属主和用途：EMPTY → READY，更新时经 STAGED 再回到 READY。
- 更新分两步：`KeyM_KeyStage` 用 KEK 以 GCM 解包 Ucm 下发的密钥到暂存区（旧密钥继续服务），`KeyM_KeyCommit` 先擦除旧密钥再导入，代数随之前进，失败不会留下旧密钥；`KeyM_KeyAbort` 丢弃暂存密钥。
- 派生密钥取 HMAC-SHA-256(主密钥, info) 的前 16 字节，主密钥需 DERIVE 用途，派生密钥永不授予 EXPORT。
- `KeyM_KeyCheckPermission` 是 Iam 的入口：属主（进程号或 ANY）与用途位都要匹配。
- 信任锚是证书的 SHA-256 指纹；`SecBoot` 和 `Ucm` 用 `KeyM_TrustAnchorVerify` 确认证书链根。非对称验签（ECDSA、RSA）加入 Crypto 引擎表后，在这里补签名验证。

### SecBoot 安全启动

- 清单 = 52 字节头部（魔数、清单长度、镜像长度、镜像 SHA-256、证书长度、签名长度）+ 证书 + 签名；签名覆盖头部。
- ABL 调用顺序：`SecBoot_Start`（证书对 KeyM 信任锚、签名交项目移植的回调验证、开始哈希）→ `SecBoot_Update` 分块喂镜像 → `SecBoot_Finish` 比对哈希与长度 → `SecBoot_SlotSetTrial` → 跳转；应用起来后 Exec 调 `SecBoot_SlotConfirm`。
- 验签（ECDSA、RSA）不在栈内实现：`SecBoot_PortType.verifySignature` 由项目接 SoC 安全模块；主机测试用桩。
- 两个槽 A/B：TRIAL 槽每次被选择计一次尝试，超过 `SECBOOT_TRIAL_MAX` 回退到 VALID 槽；`SecBoot_SlotSet/Get` 让移植层把记录持久化。与 chassis 的 FBL 安全启动（issue #4）分工：那边校验 MCU 应用的签名，这边校验 SoC 镜像。

### Persistency 键值存储

- 存储区由项目提供（`Persistency_PortType`：读、写、擦除、flush），可以是文件、Flash 分区或 RAM；区域按 `PERSISTENCY_BLOCK_SIZE` 分块，一块一条记录：20 字节头（魔数、键号、长度、序号、CRC-32）加值。
- 写入是写前日志：新记录写进空闲块并 flush，成功后才清除旧块的魔数。掉电时旧记录或新记录必有一个完整，打开时同键取序号最高的完整记录，CRC 不符的记录忽略并计数。
- 清除魔数的块要擦除后才能重写（Flash 不能就地覆盖）；没有空闲块时先擦除所有不是最新记录的块。记录数和损坏数可读，供磨损评估和 IdsM 使用。
- 主机参考后端 `ports/persistence/Persistency_File.c`（pread/pwrite/fsync），在 POSIX 主机上编译并测试；Ucm 用它保存更新状态。

### Iam 访问控制

- 规则是一条「进程、资源、权限位」；资源号由各模块拼成：Sm 用服务号（高 16 位）与方法或事件号（低 16 位，去掉事件位），Ipc 用通道号，Dm 用数据标识符。权限位分 READ/WRITE/INVOKE/NOTIFY/SEND/RECEIVE。
- `Iam_Check` 要求请求的位被同一规则全部持有，否则 CORE_E_NOT_ALLOWED 并累计拒绝数；项目把 `Iam_GetDeniedCount` 作为 IdsM 的轮询传感器。
- Sm 绑定用 `Sm_BindingSetAccess` 挂上 `Iam_SmAccess` 并用 `Sm_BindingSetProcess` 标明属主进程：发送前和接收分发前各检查一次，被拒的报文不发出、不分发。规则表由 `machining` 从服务清单生成，运行时可用 `Iam_Grant`/`Iam_Revoke` 调整。

### Iam 访问控制

- 规则是一条「进程、资源、权限位」；资源号由各模块拼成：Sm 用服务号（高 16 位）与方法或事件号（低 16 位，去掉事件位），Ipc 用通道号，Dm 用数据标识符。权限位分 READ/WRITE/INVOKE/NOTIFY/SEND/RECEIVE。
- `Iam_Check` 要求请求的位被同一规则全部持有，否则 CORE_E_NOT_ALLOWED 并累计拒绝数；项目把 `Iam_GetDeniedCount` 作为 IdsM 的轮询传感器。
- Sm 绑定用 `Sm_BindingSetAccess` 挂上 `Iam_SmAccess` 并用 `Sm_BindingSetProcess` 标明属主进程：发送前和接收分发前各检查一次，被拒的报文不发出、不分发。规则表由 `machining` 从服务清单生成，运行时可用 `Iam_Grant`/`Iam_Revoke` 调整。

### Ucm 更新管理

- 软件包由 `dispatch` 后端签名：头 + 清单（每个组件的编号、槽位、镜像长度和 SHA-256）+ 证书 + 签名。Ucm 加载时用 KeyM 信任锚核对证书，用项目移植接口验签（与 SecBoot 同一条路径），通过后才接受清单。
- 镜像分块写入：每块先哈希再交给移植接口写到非活动分区；长度超出、写入失败或 SHA-256 不符都判该组件失败并计数（供 IdsM）。Crypto 只有一条哈希流，组件失败或换包时 Ucm 主动释放它。
- 全部组件校验后 `Ucm_Activate` 让移植接口切换启动槽，状态 ACTIVATED 写入 Persistency；下次启动由 Exec 决定：正常则 `Ucm_Confirm`，失败（如 SecBoot 的 TRIAL 次数用尽）则 `Ucm_Rollback`。MCU 的刷写不在这里：Ucm 把 MCU 镜像经 Sm 交给 chassis 的 FBL，走 chassis 的安全刷新流程。

### IdsM 入侵检测

- 传感器两种信号：模块主动上报的事件（`IdsM_Report`，如 SecOC 拒绝、KeyM 权限拒绝、Ucm 验签失败）和轮询的计数器（如 `SecOC_GetDropCount`），每拍把增量写入窗口环。
- 窗口内增量达到阈值触发一次告警回调（严重度 LOW/MEDIUM/HIGH），降到阈值四分之一以下解除；项目把告警经 SOVD 上报后端，HIGH 级可由项目直接处置。

### TimeSync 时间同步

- 全局时间用一个线性模型表示：同步时间 = 单调时钟 + 偏移 + 速率修正累计的漂移。样本（gPTP 的 FollowUp、协处理器的 StbM 回调、后端时间）经 `TimeSync_Update` 刷新偏移，时间源报告的本振频差经 `TimeSync_SetRate` 以 ppb 修正；改速率时先把已累计的漂移折入偏移，时间不跳。
- 截止时刻永远等在单调时钟上：`TimeSync_ToMonotonic` 把同步时间上的时刻换算到单调时钟，再交给 `Osal_SleepUntilNs` 绝对等待，所以同步源跳变时调度不会跳。
- 超过配置的时间没有样本进入 HOLDOVER 并计一次丢失，模型继续自由运行；状态（UNSYNC/SYNC/HOLDOVER）和计数（样本、丢失、跳变）供 SOVD 和 Phm 读取。


### Sched 确定性调度

- 三个支点：全局时间基准（TimeSync）、离线静态调度表（machining 生成：任务、能整除超周期的周期、WCET）、用户态按绝对时间触发执行。运行时不做裁决，表就是调度。
- 执行器按偏移顺序走表：每条目用 `Osal_SleepUntilNs` 等到单调时钟上的绝对时刻再运行任务到结束，等待不累积漂移；超周期起点由项目用 `TimeSync_ToMonotonic` 把同步时间上的下一个超周期边界（加调度相位）换算到单调时钟后交给 `Sched_Start`，这样每个控制器在同一瞬间跑同一张表。
- 监控只上报不修复：迟到量（相对表偏移）超过阈值和运行时间超过 WCET 都计数并调用监控回调（供 Phm、IdsM、SOVD 读取）；迟到的激活照常执行，不跳过。
- 全局时间被大幅纠正时 `Sched_ReAnchor` 给出新起点，当前超周期走完后生效。实时策略（SCHED_FIFO、mlockall、核亲和性）属于项目移植层，不在库里。


### ExecDet 确定性执行

- 与 Sched 的分工：Sched 在线程一级按静态表触发任务（时间确定性由表保证）；ExecDet 在进程一级给应用一个可复现的周期（AP 的 DeterministicClient），供需要数据确定性的算法（软件锁步、仿真复用）使用。两者都以 TimeSync 的全局时间对齐。
- 激活顺序固定（注册服务、服务发现、初始化、kRun、终止），kRun 落在“上次名义时刻 + 周期”的时间栅格上；时间戳返回名义时刻，所以冗余进程读到同一个值。超时只上报不修复：上一周期超限返回 `CORE_E_TIMEOUT`，激活照常、栅格不变。
- 随机数（SplitMix64）和工作线程池保证数据确定性：每个元素的随机数只取决于种子、周期号和序号，线程数和调度不影响结果。
- 同步主机 `ExecDetMaster` 执行 M-of-N：N 个客户端中至少 M 个请求后统一给出下一激活时刻（首个 kRun 取自全局时间，由项目用 `TimeSync_ToMonotonic` 换算），事件触发的客户端每周期都同步。主机本身不加锁，由项目的通道（Ipc、ara::com）串行化访问。


### E2E 端到端保护与 Crc

- 安全相关数据（SOME/IP 负载、共享内存、总线）在序列化后由 E2E 加计数器和 CRC：发送前 `Protect`，接收后 `Check` 得到状态（OK / OKSOMELOST / REPEATED / WRONGCRC / SYNCERR），由调用方决定处置；计数器状态按数据元素由调用方保存。
- 实现 AUTOSAR Profile 1（CRC-8 SAE J1850，4 位计数器，四种 Data ID 模式）、Profile 2（CRC-8 0x2F，按计数器选 Data ID）、Profile 4（CRC-32 0xF4ACFB13，16 位长度与计数器）和 Profile 5（CRC-16 CCITT-FALSE，8 位计数器）；CRC 参数与 AUTOSAR 一致，所以与其他 AUTOSAR E2E 实现互通。
- CRC 由 `Crc` 模块统一提供（AUTOSAR CRC 库的五个例程，支持分段续算）；Persistency 的记录校验也走它，库里不再有第二份 CRC 实现。与 chassis 的 E2E/CRC 接口约定相同，两边的算法与测试向量一致。
### Phm 进程健康监控

- 被监视实体（进程或功能组）运行时上报检查点，三类监督：Alive（每个被监视的检查点必须在其超时内再次到达）、Deadline（起始到结束检查点的时长落在窗口内，太早在上报时判定，太晚在主函数判定）、逻辑监督（检查点先后必须符合配置的允许关系）。
- 首次违规把实体置为 FAILED 并调用一次反应回调（实体号、原因、检查点）；之后该实体的检查点被忽略，直到项目重启进程后调用 `Phm_Restart`（监督重新开始，历史失败数保留）。反应由项目映射到 Exec：重启进程或切换功能组状态。
- 状态与计数可读，供 SOVD 的故障数据和 IdsM 的轮询传感器使用；Sched 的迟到/超限计数也可以接进来作为实体信号。

### Dm 诊断（SoC 侧 UDS over DoIP）

- `Dm` 是 SoC 自己的 UDS 服务器：`Dm_HandleRequest` 同步处理一条请求并给出应答（负应答 0x7F 也是正常返回），`Dm_DoipReceive` 解析 8 字节 DoIP 头（协议版本、负载类型 0x8001、目标逻辑地址）并把应答包装为 0x8002，`Dm_MainFunction` 负责 S3 超时。
- 服务：会话 0x10（默认/扩展/编程，编程需先解锁，回默认会话重新上锁）、安全访问 0x27（seed/key 由端口回调提供，错 key 计次，超过配置次数锁定 0x36）、读 DID 0x22（多 DID）、写 DID 0x2E、例程控制 0x31（启动/停止/结果，回例程状态）、读 DTC 0x19、清 DTC 0x14、ECU 复位 0x11（后三者经端口回调）、TesterPresent 0x3E（抑制位生效）。
- 每个 DID 和例程带目标：`DM_TARGET_LOCAL` 由项目回调处理；`DM_TARGET_CHASSIS` 经端口的 `forward` 同步转发到 chassis 的 Dcm，应答去掉 MCU 的服务号后拼回本机应答。这样 MCU 侧的 DID（含刷写相关）在 SoC 侧是透明的，而 SoC 自己的数据不用在 MCU 上镜像。
- 会话位、安全位按 DID/例程配置：会话不允许 NRC 0x7F，需要安全访问 NRC 0x33，未知标识 NRC 0x31，端口未提供的服务 NRC 0x11。NRC 宏 `DM_NRC_*` 与 ISO 14229 一致，便于和 chassis 的 Dcm 以及 SOVD 的故障数据用同一套语义。



### Net 套接字抽象

- 上层（DoIP、SOME/IP-SD 的 UDP、SOVD 的 HTTP、OTA 的下载）只通过 `Net` 使用网络：固定池里分配 TCP/UDP 套接字，监听、接受、连接、收发、轮询这几个动作；TCP/IP 协议栈本身不重写——POSIX 平台走 BSD 套接字（`src/net/posix`），芯片平台可以换 lwIP 而接口不变。
- 监听套接字一律非阻塞，`Net_TcpAccept` 在连接超时内等待一个挂起连接，接受后把新套接字恢复成阻塞并带默认收发超时；`Net_TcpConnect` 用非阻塞连接加 poll 实现可配置的连接超时。这样所有等待都有上界，不会把调用线程挂死。
- 多路复用有两种用法：`Net_Poll` 对一组套接字等一次并返回每项的事件位；`Net_SetCallback` 加 `Net_MainFunction` 由网络层自己轮询已登记的套接字并回调就绪者，服务模块（Dm 的 DoIP 监听、Sovd 的监听）用后者接进自己的主函数。
- 线上协议的大端字段由各模块自己用移位拼装，`Net` 只做地址换算（`Net_Ipv4`、`Net_Ipv4Byte`，主机序），不在抽象层引入字节序宏。


### Sovd 车辆诊断服务（ISO 17978）

- `Sovd` 是对外的统一诊断入口，只做解析、路由和编码，不含传输：`Sovd_ParseHttp` 解析请求行与正文偏移，`Sovd_Handle` 把"方法 + 路径 + 正文"变成 HTTP 状态和 JSON，`Sovd_BuildHttpResponse` 拼成完整响应。TLS 与连接由 `Connectivity`（远程会话）或项目（本地 HTTPS）提供，远程会话（dispatch 的 `sovd-request`）由 `Rdiag` 调同一个处理器完成，远程诊断语义留在车端。
- 资源树在 `/vehicle` 下：车辆本身、应用列表、单个应用（名称、版本、运行状态），以及每个应用的 `faults`（DTC 记录，来自 Dm/Dem）、`data`（按名称配置的数据项，读写经端口到 Sm/信号）、`configuration`、`logs`、`updates`（代理 Ucm 的状态）和 `diagnostics`（十六进制 UDS 请求经 Dm 执行）。端口里没有的回调一律 501，不在 Sovd 里编造内容。
- JSON 由 core 的 `Json` 完成，Sovd 与后续的 Connectivity、Ota 共用同一实现：写入端是固定缓冲上的游标（也可以只测长度），负责转义与类型输出；读取端按键取一个值（字符串、数字、字面量或原始嵌套对象/数组）并按字面推断类型，不引入第三方库。
- 访问模式分只读和读写：初始化为只读，所有写操作 403 并计数；后端打开远程会话时由项目切到读写。WebSocket 帧只做编解码（服务端不掩码、客户端必须掩码），供需要推送的资源使用。


### Json 编解码

- `Json` 是 core 里的极小 JSON 库，服务层（Sovd、Connectivity、Ota）共用，不引入第三方代码：`Json_Writer` 是一个游标，`Json_Begin/Key/String/Int/Uint/Double/Bool/Raw/End` 顺序追加，`Json_Finish` 补终止符并报告是否溢出；缓冲传 NULL 时只统计长度，便于先测后写。键前的逗号由写入器按上一个字符决定，调用方不手工拼逗号。
- 读取只有两个函数：`Json_Find` 按键取一个原始 token（字符串、数字、字面量，或按括号配平的整个对象/数组），`Json_Value` 把 token 变成类型化值（字符串解转义，含 `\uXXXX` 到 UTF-8，不支持代理对）。不做全文树解析，也不校验重复键。

### Connectivity 云端通道

- `Conn` 只管一条到 dispatch 的出站会话，不做 OTA 或诊断业务：状态机 DISCONNECTED → CONNECTING → HELLO_SENT → CONNECTED，传输失败、hello 超时进入 RECONNECT_WAIT，等 reconnectMs 后重连。传输、TLS 与设备证书、指令验签、时钟都来自 `Conn_PortType`，栈内不实现 TLS；项目用 Net 加 mbedTLS/OpenSSL 之类的后端对接。
- 契约（dispatch `docs/contract.md`，版本 1）：消息是换行分帧的 JSON，每条带 `id`（随机十六进制）、`timestamp`（UTC ISO 8601）和 `type`；hello 带车辆标识、契约版本与软件清单，welcome 带心跳周期（覆盖本地配置）。事件一次只挂一条待确认，按心跳周期重发，重发 retryMax 次后回调 TIMEOUT。
- 指令必须严格递增 `sequence` 且签名有效，`signature` 必须是最后一个成员，签名对象是去掉结尾的 `signature` 成员后的原文（payload 里的 `signature` 成员，如 `download` 携带的清单签名，原样参与签名）；验签回调由项目接后端公钥（`KeyM` 信任锚），通过后 `type` 与 `payload` 原文交给 command 回调，由 Ota、远程会话各自解析。重连后 `lastSequence` 不清零，重放旧指令一律拒绝。

### Ota 软件更新

- `Ota` 实现 dispatch 契约里的更新代理：`check-update` 回软件清单，`download` 按 chunk 拉取并逐组件校验 SHA-256，`install` 调端口安装并回报结果，`confirm` 关闭一次需要重启的安装。指令直接从 `Conn` 的 command 回调进入，模块本身不解析传输层。
- 包签名由端口 `verifyPackage` 验证（信任锚来自 `KeyM`），签名不过回 aborted，一个字节都不拉。组件摘要用 `Crypto` 的 SHA-256 流式计算，到组件边界比对；字节数或摘要不一致回 hash-mismatch，不会进入安装。
- 需要重启的安装把 assignment 交给端口 `persist` 持久化，重启后 `Ota_Init` 通过 `restore` 取回，等会话连上立即补发 `confirmed` 的最终报告，后端据此关闭任务；`confirm` 指令是后端主动关闭任务的另一条路。
- 事件都走 `Conn`，而 `Conn` 一次只挂一条待确认事件，所以 Ota 内部只保留一条待发事件，主函数在 ack 到达后补发。安装、下载与安装之间的存储分区切换由端口 `install` 负责，栈内不做 A/B 分区管理。
- 刷写 MCU 侧 ECU 由端口 `install` 调 `Ucm`/`Dm` 完成，Ota 只看整体结果。

### Rdiag 远程诊断会话

- `Rdiag` 是 dispatch 契约第 4 节的车端：`open-session` 记下会话标识、模式和资源前缀并回 `session-opened`，`sovd-request` 把请求交给项目的 `Sovd` 处理并用 `sovd-response` 回状态码和正文，`close-session` 解绑并回 `session-closed`。指令从 `Conn` 的 command 回调进入，与 `Ota` 并列（`Ota` 对这些类型返回 NOT_SUPPORTED，由项目的路由交给 `Rdiag`）。
- 授权在车端再做一次：路径必须落在会话的资源前缀下（按段匹配，`/vehicle/app` 不覆盖 `/vehicle/apps`），只读会话只接受 GET，否则 403；读写会话只在配置 `allowReadWrite` 打开时接受，否则立即回带 detail 的 `session-closed`。查询串不参与匹配，`Sovd` 也不解释它。
- 请求执行时临时把 `Sovd` 切到会话的模式，结束后恢复，所以本地 HTTPS 服务器的只读/读写状态不受远程会话影响。每条已回答的请求经端口 `audit` 交给项目记录；车端本身不保存请求和回答，记录在后端。
- `Conn` 一次只挂一条待确认事件，`Rdiag` 用一条小队列（`RDIAG_QUEUE_MAX`）缓存待发的回答和会话事件，主函数在 ack 到达后补发；放不进通道行的回答换成简短的 500 回答，不让请求悬空。
- 未知会话的指令不做任何事并返回 OK：车辆离线期间会话可能已在后端关闭。


## 定位

Powertrain 是一套手写的车规 SoC 基础软件栈，覆盖运行管理、面向服务通信、存储、诊断、更新和信息安全。它对应 Adaptive AUTOSAR 的功能集群，但不依赖 AP 的工具链和 ARXML：模块按 AP 的分层和命名组织，接口保持可比对，项目通过配置工具 `machining` 生成配置代码和服务接口代码后直接编译。

它和 `chassis`（CP 端，MCU 上的 C 基础软件栈）是配套的两半：chassis 管控制器和总线，powertrain 管高性能计算、服务和更新。两套栈合起来覆盖一个域控制器或中央控制器从 MCU 到 SoC 的全部基础软件。

好处是替换商业 AP 中间件时，应用层的服务定义不用改；代价是放弃 AP 工具链生态，换来源码完整、可裁剪、可审计、对 agent 友好。

## 关键选择：C99，而不是 C++

商业 AP 用 C++14，本项目用 C99，理由：

- 两套栈（chassis 和 powertrain）用同一种语言、同一套编码规范、同一个注释检查工具，agent 和人都不用切换上下文。
- C99 可以同时跑在 Linux、QNX 和 RTOS（AM261x 上的 FreeRTOS）上，不需要 libstdc++；C++ 应用绑定可以在不改动核心的前提下以后加一层。
- 没有模板和异常，生成代码（服务接口的 proxy 和 skeleton）是所有人一眼能读懂的 C。
- 服务接口的概念（方法、事件、字段）不依赖语言，SOME/IP 序列化、服务发现、状态机都是普通 C 代码能表达清楚的东西。

## 分层

```
 应用（各项目自己写，不在本仓；服务接口代码由 machining 生成）
 ──────────────────────────────────────────────────────────────
 更新与安全    Ucm（OTA 编排）  Crypto  KeyM  SecBoot  Iam  IdsM
 服务          Dm（UDS）  Sovd（车辆 API，ISO 17978）  Phm  Persistency  Log  TimeSync
 云端连接      Ota（OTA 客户端）  Connectivity（到后端的 TLS 通道）
 通信          Sm（服务管理）  SomeIp  SomeIpSd  Ipc（本机 IPC）  Dds（DDS 绑定）  Gw（服务网关）  Net
 基础          Exec（运行管理）  Core（错误码）  Osal（操作系统抽象）
 ──────────────────────────────────────────────────────────────
 操作系统：Linux / QNX（POSIX），AM261x 的 FreeRTOS；lwIP 以源码依赖引入
```

依赖只能向下；同层模块之间只经 `Sm` 转发。上层模块不知道下层跑在哪个 OS 上。

## 目录

```
include/       所有模块的对外头文件（<Module>.h、<Module>_Types.h）
src/
  core/        Core：错误码；Crc：CRC 例程；Json：JSON 编解码
  safety/      E2E：端到端保护
  osal/        Osal 接口；osal/posix、osal/freertos 是两个移植
  exec/        Exec（运行管理：机器状态、功能组状态）、Sched（确定性调度）、ExecDet（确定性执行）
  com/         Sm、SomeIp、SomeIpSd、Ipc、Dds、Gw
  net/         Net（POSIX 后端在 net/posix）
  service/     Log、Persistency、Phm、Dm、Sovd、TimeSync
  security/    Crypto、SecOC、KeyM、SecBoot、Iam、IdsM
  update/      Ucm、Ota
  cloud/       Connectivity（TLS 通道、设备身份）
ports/        主机参考移植（进程启动、服务发现的传输层）
config/        配置工具的输出目录，不入库
examples/      参考配置和参考应用
test/          主机单元测试；test/config 是 machining 输出的样板配置
tools/         检查脚本
docs/          规范、架构、需求、路线、agent 约定
```

## 功能集群

| 模块 | 对应 AP 功能集群 | 做什么 | 不做什么 |
| --- | --- | --- | --- |
| Exec | Execution Management | 机器状态（Startup、Running、Restart、Shutdown）和功能组状态机；进程的启动与停止由项目通过回调实现 | 不实现 AP 的功能组调度、资源报告 |
| Osal | POSIX | 线程、互斥、条件变量、单调时钟、套接字、共享内存 | 不实现调度策略 |
| Sm | Communication Management | 服务提供者/消费者的生命周期、实例可用性、订阅处理 | 不生成代码 |
| SomeIp / SomeIpSd | SOME/IP 绑定 | SOME/IP 序列化与反序列化、服务发现（offer/find/subscribe/eventgroup） | 不做 E2E 保护（另立模块） |
| Ipc | Communication Management（本机绑定） | 同一 SoC 上进程间通信，共享内存加无锁队列 | 不跨 SoC |
| Bridge | Communication Management（片间绑定） | 与 chassis 的 MCU 之间的成帧链路：统一信封、静态路由、逐字节重同步、可选 E2E 钩子；对上是 MCU 服务的 Sm 绑定 | 不做传输驱动（项目给写/读回调）、不做 E2E 与 SOME/IP 的适配（项目做） |
| Gw | Communication Management（服务网关） | `Sm` 各绑定之间的静态路由：DDS ↔ Bridge ↔ 本机绑定；Sm 把没有端点处理的报文交给网关，网关查表后经目标绑定原样转发，请求、应答和事件通知同样路由 | 不做协议转换、不做服务发现代理、不做动态路由 |
| Dds | Communication Management（DDS 绑定） | `Sm` 的 RTPS 2.3 over UDP 绑定：静态发现、DATA/HEARTBEAT/ACKNACK/GAP、reliability/durability/deadline 子集、历史重传；对上是第三方参与者的 Sm 绑定 | 不做动态发现（SPDP/SEDP）、不做 IDL/XTYPES、不做小端、不做加密（项目用 IPsec/TLS 或商业 DDS） |
| Net | — | TCP/UDP 套接字的固定池抽象：监听、接受（带等待上界）、连接超时、收发超时、poll 多路复用与回调登记 | 不重写 TCP/IP 协议栈（POSIX 走 BSD 套接字，芯片走 lwIP） |
| Persistency | Persistency | 键值存储和文件存储，掉电安全 | 不做文件系统 |
| Log | Logging | 分级日志，stdout、文件或网络输出 | 不做日志分析 |
| TimeSync | Time Synchronization | 基于 gPTP 的时间基，给应用一个统一时钟 | 不实现 gPTP 协议栈（用 linuxptp 或芯片 SDK） |
| Sched | — | 确定性调度：静态调度表按绝对时间执行（超周期、WCET、迟到监控），与 CP 侧 OsScheduleTable 同一思路 | 不做运行时裁决、不做调度表设计（machining 生成）、不管 OS 实时策略 |
| ExecDet | Execution Management（确定性执行） | 进程内的周期激活：激活顺序、时间栅格、确定性时间戳与随机数、工作线程池、M-of-N 同步主机，对齐 AP 的 DeterministicClient | 不做软件锁步框架、不做资源预算核算、不管 OS 实时策略 |
| E2E | E2E Protection（Profile 1/2/4/5） | 端到端保护：计数器 + Data ID + CRC，检测重复、丢失、乱序、伪装、损坏；供应用和 Phm 使用 | 不做超时监控（调用方按状态处置） |
| Crc | CRC Supervision | CRC-8 J1850/H2F、CRC-16、CRC-32、CRC-32 P4，AUTOSAR 参数，可续算 | 不做硬件 CRC |
| Dm | Diagnostics | SoC 侧 UDS 服务（经 DoIP），并把 MCU 的诊断转发到 chassis 的 Dcm | 不做刷写 MCU（由 Ucm 经 chassis FBL 完成） |
| Phm | Platform Health Management | 进程健康监控：Alive、Deadline、逻辑监督，故障反应回调（项目映射到 Exec 重启或功能组降级） | 不做重启本身（Exec 与项目做） |
| Crypto / KeyM | Crypto, Key Management | 对称/非对称加密、哈希、签名，密钥存储和生命周期；引擎对接芯片的安全模块（HSE、SE） | 不实现算法库（源码依赖引入） |
| SecBoot | — | SoC 侧安全启动：校验应用镜像的签名，验证链交由项目的 ABL | 不做 Boot ROM |
| Ucm | Update and Configuration Management | 软件包解析、A/B 分区切换、更新状态机、失败回滚；MCU 侧刷写交给 chassis FBL | 不连云端，软件包由 Ota 下载 |
| Ota | — | OTA 客户端：向 `dispatch` 后端登记设备和软件版本、检查任务、分块下载（断点续传、TLS、设备证书）、上报进度和结果；下载完交给 Ucm | 不做任务编排（后端的事） |
| Conn | Connectivity | 到后端的出站会话（设备证书 TLS 由端口提供、hello/welcome、重连、心跳、事件重发、指令验签与序号检查），Ota 和远程诊断共用 | 不做协议业务：指令内容交给回调解析 |
| Ota | Update | 更新代理：软件清单、按组件校验的下载、安装结果回报、重启续报与 confirm，指令来自 Conn 的 command 回调 | 不做分区管理和传输：验签、拉取、写入、安装由端口提供，MCU 侧刷写交给 Ucm/Dm |
| Sovd | Service-Oriented Vehicle Diagnostics（ISO 17978） | 车辆侧 SOVD 服务：REST/JSON over HTTPS 与 WebSocket，资源覆盖车辆、应用、故障（读 DTC、冻结帧）、数据（读写信号和服务）、配置、日志、更新（代理到 Ucm）和远程诊断入口 | 不替代 Dm：MCU 的 UDS 由 Sovd 经 Dm 转发 |
| Iam | Identity and Access Management | 进程权限、对服务和资源的访问控制 | 不做用户管理 |
| IdsM | Intrusion Detection | 本机入侵检测：异常请求、报文速率、服务滥用 | 不做云端 SOC |

## SOVD、远程诊断与 OTA 的完整链路

这一块分三层，车端在本仓，后端单独一个仓库 `dispatch`（见"产品线与仓库划分"）：

```
 工程师 / 浏览器 / agent
        │ HTTPS（dispatch 的 REST API 与 Web 控制台）
        ▼
 dispatch（Racket）：车辆与软件登记、OTA 活动编排、远程诊断会话、软件包签名与分发
        │ 出站 TLS / WebSocket（车辆主动连接，设备证书）
        ▼
 车端 powertrain：Connectivity 通道 ── Ota（下载、上报）── Ucm（安装、回滚）
                                      └─ Sovd（远程诊断入口）── Dm ── chassis Dcm ── MCU
```

链路约定：

- 软件包由 `machining` 打包并签名，`dispatch` 只分发和验签，不生成镜像。
- 车端主动出站连接，后端不主动连车；所有请求经设备证书双向认证。
- 远程诊断在车端以 SOVD 资源暴露，后端只做会话代理和记录；诊断语义在车端，不在云端。
- OTA 任务的进度以车端上报为准，后端只记录状态，不推断。

## 信息安全（与 chassis 共同完成）

一个域控制器的信息安全由两半组成，两仓分工如下，接口约定以本表为准：

| 功能 | chassis（MCU） | powertrain（SoC） |
| --- | --- | --- |
| 安全启动 | FBL 校验应用镜像的签名，验证链从 Boot ROM 或芯片安全模块的信任根开始 | SecBoot 校验 SoC 应用镜像，ABL 由项目移植；MCU 侧由 SoC 经 UCM 触发并校验 |
| 安全刷新 | FBL 的 UDS 安全访问（0x27）、身份认证（0x29）、带签名/CMAC 的下载（0x34、0x36、0x37）、依赖检查（0x31） | Ucm 经 DoIP/CAN 向 MCU 发起刷写；对软件包做签名验证后才下发 |
| 报文安全 | SecOC（CAN、LIN）：生成与校验新鲜值和 MAC | SecOC（以太网）：SOME/IP 报文的认证；网关转发时重新生成 MAC |
| 密钥与算法 | 经 Crypto 接口调用芯片的安全模块（SHE、HSE、SE） | 同一接口约定；引擎对接 SoC 的安全模块或 OpenSSL |
| 入侵检测 | IdsM：总线异常、诊断服务滥用 | IdsM：本机进程和网络异常 |
| 访问控制 | 0x27、0x29 的权限控制 | Iam：进程对服务的访问控制 |

## 可读性规则

- 每个模块的核心逻辑放进一个主文件，任何一个文件控制在几百行内。
- 状态机用显式的状态枚举和一张 `switch` 表达，不把状态藏进标志位的组合里；每个状态在头文件里有一行说明它等的什么、计的哪个时。
- 消息只在相邻两层之间传递一次：接收时从帧拷到上层缓冲区，发送时从上层拷到帧，模块自己不缓存整条报文。
- 时间统一换算成主函数周期数或毫秒数，所有超时都是"计到零"一个模式。
- `machining` 生成的配置代码和接口代码必须像手写的一样可读：每个字段后面带说明注释，用有名字的常量而不是裸数字。

## 参考与重写

所有模块只依据公开标准（SOME/IP、SOME/IP-SD、ISO 21434、AUTOSAR SWS、RFC 5280、RFC 6234 等）实现。其他实现只用来在边界情况下做行为对照，不复制、不改写、不"照着重写"。

## 关键技术选择

| 问题 | 选择 | 理由 |
| --- | --- | --- |
| 操作系统 | `Osal` 适配层，对接 POSIX 和 FreeRTOS | 模块只依赖线程、互斥、时钟几个原语，重写 OS 没有收益 |
| 通信协议 | 本仓实现 SOME/IP 和 SOME/IP-SD | 协议薄、可静态分配；vsomeip 等实现代码量大且依赖 C++ 和动态内存 |
| 本机 IPC | 共享内存加无锁队列 | 零拷贝、确定延迟；不依赖 D-Bus 或 IPC 框架 |
| 密码算法 | 源码依赖引入算法库，经 `Crypto` 接口调用 | 算法实现不自己写；接口自己做，保证可读和与 chassis 一致 |
| 进程模型 | 每个 AA 一个进程，由 Exec 回调启动；本机 IPC 用共享内存 | 符合 AP 的隔离模型，又不需要 AP 的执行管理框架 |
| 配置格式 | 与 `casting` 同一种文本形式，`machining` 读取后生成 C | agent 可读可写、可 diff；不走 ARXML |


## 与 MCU 的片间链路（Bridge）

`Bridge` 把本 SoC 与同一 ECU 内 MCU（跑 chassis）之间的字节管道（共享内存、SPI、UART 或以太网）变成一条可校验的帧链路，与 chassis 的 `Bridge`（MCU 端）成对。一条帧携带一条完整的 SOME/IP 报文或一块原始数据。本端的使用者有三类：

- 作为代理的应用：指向 MCU 服务的代理注册在链路的 Sm 绑定（`Bridge_Type.Binding`）上，`Sm_ProxyRequest` 发出的报文由绑定经链路成帧发出，MCU 的应答按通道回到代理。
- 本 SoC 提供的服务：MCU 发来的请求按路由表交给配置里的本地绑定（`Local`，即 `Ipc` 的绑定），由该服务在本机的骨架处理。
- 原始数据块：`Ucm` 把 MCU 镜像块经 `Bridge_Send` 逐块送到 chassis 的 `Fbl`。

信封（两端共用，版本 1；常量在 `Bridge_Types.h`，与 chassis 保持逐字节一致）：

| 偏移 | 长度 | 字段 |
|---|---|---|
| 0 | 4 | 起点 `B5 5A C3 3C` |
| 4 | 1 | 版本 `0x01` |
| 5 | 1 | 标志：bit0 负载带 E2E 尾部，bit1 原始数据块；其余为 0 |
| 6 | 2 | 通道：SOME/IP 服务号或原始数据通道号，大端 |
| 8 | 2 | 负载长度（1..`BRIDGE_PAYLOAD_MAX`，含 E2E 尾部），大端 |
| 10 | 2 | 序号，每帧加一，0xFFFF 回绕，大端 |
| 12 | 8 | 发送方的同步时间（纳秒，取自 `TimeSync`），无时基为 0，大端 |
| 20 | n | 负载（SOME/IP 报文，或原始数据 + 可选 E2E 尾部） |
| 20+n | 4 | CRC32（IEEE 802.3，反射多项式 0xEDB88320，初值 0xFFFFFFFF，结果取反），覆盖版本到负载末尾，大端 |

CRC 用本仓的 `Crc_CalculateCRC32(data, len, 0xFFFFFFFF, 1)`（IEEE 802.3 变体，与 SOME/IP TP 和以太网一致）；chassis 的 `Crc` 是 AUTOSAR 变体，那一端在 `Bridge.c` 里自带同值的逐位实现。两个仓库的单元测试用同一条“黄金帧”锁定线上的字节：通道 0x8100、负载 `123456789`、时间戳 0x0102030405060708、序号 0，CRC `c9cbce8f`，共 33 字节。

路由是 machining 生成的静态表（`Bridge_RoutesConfig`），每一项是通道号和方向（`Remote`：1 为 MCU 提供，0 为本 SoC 提供）。发送时通道必须在表中，否则 `CORE_E_NOT_FOUND`；接收时不在表中的帧计入 `FramesRejected`、不交付。

接收方把字节放进一个环，从环头解析：帧前不是起点的字节直接丢弃；头部不合法或 CRC 不符的帧只丢掉一个字节，解析器从坏帧起点之后继续寻找，紧随其后的合法帧仍能收到。序号只用来计数（丢失和乱序），不丢弃帧。可选的一对 E2E 钩子由项目安装，尾部跟在负载之后、CRC 之内。

**E2E 的接入方式**：本仓的 `E2E` 模块（Profile 1/2/4/5）是就地写入报文的，而 `Bridge` 的钩子是“负载之后追加尾部”。两者不直接对接：链路上传输的 SOME/IP 报文要带 E2E 时，由项目提供一对适配钩子（`protect`/`check`）调用 `E2E_Protect`/`E2E_Check`，把结果以尾部形式交给 `Bridge`；原始数据块（如镜像）直接用 `Bridge_SetProtection` 安装自己的校验。这个适配器属于项目集成层，不放进本仓。

传输是两个回调：写回调发一帧，读回调由 `Bridge_MainFunction` 轮询；中断驱动的传输直接调用 `Bridge_Receive`。`ports/host/Bridge_Udp.c` 是开发主机上的参考传输（与 chassis 同名文件配对）：两端各绑一个 UDP 端口、向对端端口发数据报，供两仓在同一台主机上联调。

## DDS 绑定（Dds）

`Dds` 是 `Sm` 的第二个绑定：把 SOME/IP 绑定（`Ipc`，本机）和 `Bridge`（同一 ECU 内的 MCU）之外的第三方参与者接进来——他厂 SoC 上的 AP 应用、AP 里的 SOME/IP over DDS 实现、以及调试和记录工具。它实现 RTPS 2.3 over UDP（协议版本 2.3，PSM 为 UDP）的最小子集，负载是 `Sm` 序列化后的整条 SOME/IP 报文，对 `Dds` 不透明。与 `Bridge` 的分工：`Bridge` 负责同一 ECU 内的 MCU–SoC 片间链路（自定义信封，确定性、无发现）；`Dds` 负责与外部 DDS 参与者互通（标准 RTPS）。两者都是 `Sm` 绑定，一个代理注册在哪个绑定上，报文就走哪条路，可以并存。

**范围（有意为之的最小子集）**

| 项 | 实现 |
|---|---|
| 发现 | 静态：参与者、写者、读者和对端的 GUID、定位器都在配置里（machining 生成），没有 SPDP/SEDP，没有内置端点 |
| 子消息 | DATA（0x15，无内联 QoS）、HEARTBEAT（0x07）、ACKNACK（0x06）、GAP（0x08）；其他子消息跳过 |
| 编码 | 只写大端（标志 0x02）；小端子消息整条数据报计入 `Rejected` |
| QoS | reliability（`BEST_EFFORT`/`RELIABLE`）、durability（`VOLATILE`/`TRANSIENT_LOCAL`）、deadline（读者） |
| 类型 | 不做 IDL/XTYPES：负载是不透明的字节串，上限 `DDS_PAYLOAD_MAX` |

**线上格式**（常量在 `Dds_Types.h`）：RTPS 头 20 字节（`"RTPS"`、版本 2/3、厂商 id `0x01 0x00`、12 字节 GUID 前缀）；子消息头 4 字节（种类、标志、长度）；DATA 内联 20 字节（extraFlags 0、octetsToInlineQoS 20、readerId 4、writerId 4、序号 8，高 32 位为 0）之后是负载。HEARTBEAT 体 28 字节（readerId、writerId、firstSN、lastSN、count），ACKNACK 体 28 字节（readerId、writerId、位图基号 8、位数 4、位图 4、count），GAP 体 32 字节（readerId、writerId、gapStart 8、位图基号 8、位数 4、位图 4）。序号从 1 起。

**可靠性与历史**：可靠写者保留最近 `DDS_HISTORY_MAX` 条样例（`TRANSIENT_LOCAL` 写者同样保留，供晚加入的读者按 ACKNACK 索取）。可靠读者只维护“下一个期望序号”：序号小于期望值即重复（计入 `Duplicates`），等于期望值即交付并加一，大于期望值即出现缺口——丢弃该样例、计入 `Gaps`，并发 ACKNACK 向写者索取 `[expected..sn]`；读者不做乱序缓存。写者收到 ACKNACK 按位图从历史重传到 ACKNACK 来源的定位器（计入 `Retransmissions`）。写者每 `HeartbeatTicks` 次 `Dds_MainFunction` 向每个对端发 HEARTBEAT（first/last 为历史范围）；读者据此把过期的期望值推进到 first，并对 `[expected..last]` 发 ACKNACK。GAP 让读者把期望值直接推进到 gapStart。尽力而为读者收到什么交付什么，不发 ACKNACK。

**时间**：读者的 `DeadlineTicks` 大于 0 时，自首个样例或心跳起对每个对端计时，连续 `DeadlineTicks` 次 `Dds_MainFunction` 没有该写者的 DATA 或 HEARTBEAT 即上报一次 `DDS_DEADLINE_MISSED`（来一条样例重新计时）。

**Sm 绑定**：`Dds_BindingInit(binding, dds, writer)` 创建一个发送经指定写者的绑定（上下文是参与者内该写者的链接，一个参与者可有多个绑定）；读者侧把 `Dds_ForwardToBinding` 配成监听器、上下文为对应绑定，收到的样例就进入 `Sm_BindingReceive`。代理注册在绑定上即可请求应答，骨架注册在绑定上即可提供服务；一个绑定的请求与应答走同一个写者（样例负载是完整 SOME/IP 报文，Sm 按 requestId 分发）。

**传输**是两个回调：写回调发一个数据报，读回调由 `Dds_MainFunction` 轮询（读到独立的接收缓冲，避免解析时被发送覆盖）；中断或 socket 线程驱动的传输直接调用 `Dds_Receive`。`ports/host/Dds_Udp.c` 是开发主机上的 UDP 参考传输。

## 服务网关（Gw）

`Gw` 把 `Sm` 的各个绑定接成一张网：`Dds` 绑定上的第三方参与者可以调用注册在 `Bridge` 绑定上的 MCU 服务，MCU 发出的事件也能回到 DDS 代理；一个代理注册在哪个绑定上，报文就先走哪条绑定，路由表决定它接下来去哪。

**未路由钩子**：`Sm` 每收到一条报文先在当前绑定的代理和骨架之间分发；没有任何端点处理它时（`CORE_E_NOT_FOUND`）调用绑定上可选的钩子（`Sm_BindingSetUnrouted`），把整条明文报文交给钩子。钩子返回 `CORE_E_NOT_FOUND` 表示没有路由，此时期待应答的请求照旧回 `E_UNKNOWN_SERVICE`，其他报文静默丢弃；钩子返回其他值即以它为本次接收的结果。

**路由表**：`Gw_ConfigType` 列出若干 `Gw_RouteType{来源绑定, 服务号, 目标绑定}`。`Gw_Init` 校验后对每个不同的来源绑定安装 `Gw_onUnrouted`，钩子解析报文头，按（来源绑定、服务号）查表，命中后调用 `Sm_BindingForward(目标绑定, 报文, 长度)`——目标绑定的访问钩子和保护照常生效，负载不解释、不拷贝到堆上。转发成功按路由计数，另有无路由和转发失败的计数。

**边界**：网关只按服务号路由，不看方法号；`Sm` 的报文头不带实例号，同一服务的不同实例要在配置里用不同的绑定或服务号区分。它不做协议转换：两端都是 `Sm` 的 SOME/IP 报文。

**与 AP 的互操作边界**：与 AP 的 DDS 实现互通要求对方接受静态配置的对端（无发现）和大端数据；需要完整发现、类型系统和 QoS 协商的项目应接入商业或开源 DDS 实现作为 `Sm` 的另一个绑定——本模块的接口（绑定 + 写者/读者配置）保持不变。
## 产品线与仓库划分

| 仓库 | 语言 | 放什么 | 为什么单独一个仓 |
| --- | --- | --- | --- |
| `chassis` | C | MCU 侧基础软件栈、FBL | 跑在 MCU 上，与 SoC 栈的 OS、编译器、测试平台都不同 |
| `casting` | Racket | chassis 的配置工具 | 工具与栈分仓，工具可独立发版 |
| `powertrain` | C | SoC 侧基础软件栈、SOVD 车端服务、OTA 客户端 | 同上 |
| `machining` | Racket | powertrain 的配置与接口代码生成、OTA 软件包打包与签名 | 同上 |
| `dispatch` | Racket | 后端：车辆与软件登记、OTA 活动编排、远程诊断会话、软件包分发、Web 控制台、给 agent 的 REST API | 服务端产品，部署、客户、发版节奏与车端无关；不放在车端仓里，避免车端代码被后端依赖污染 |

判断标准：跑在车上的、受 MISRA 和 ISO 26262 约束的代码进车端仓；在服务器上跑的、用数据库和 Web 技术的进后端仓；构建期用的工具进工具仓。一个功能跨三层时（例如 OTA），每层各有一个模块，接口约定写在本文件里。

### 与 chassis 的分工

| 层面 | chassis（MCU） | powertrain（SoC） |
| --- | --- | --- |
| 通信 | CAN、LIN、Eth 驱动，CanIf、LinIf、EthIf，PduR，Com，NM | SOME/IP、Sm、Ipc、Dds（RTPS，与第三方互通）；TCP/IP 用 lwIP |
| 诊断 | Dcm 服务端（UDS over CanTp / DoIP）和客户端 | Dm：SoC 侧 UDS over DoIP，转发到 MCU 的经 Dcm 客户端；Sovd 是对外的统一诊断入口 |
| 刷写 | FBL：MCU 自己的刷写 | Ucm：解析软件包、验证签名、切换分区；MCU 的刷写由 Ucm 调 chassis 的 Dcm 客户端完成 |
| 存储 | NvM、Fee | Persistency |
| 启动 | FBL 的安全启动链 | SecBoot 校验 SoC 应用镜像 |
| 工具 | casting | machining |
| 片间链路 | `Bridge`：MCU 端，代理 Dcm 客户端、FBL 骨架 | `Bridge`：SoC 端，MCU 服务的代理绑定、本地骨架的入口 |

两仓的 issue 互链：一个功能在两仓各开一个 issue，正文互相引用。

## 验证平台

第一块验证硬件是手头的激光雷达控制器（TI AM261x 加 FPGA）和一台 Linux 开发板：SOME/IP 和服务发现先在主机上对通，再上 SoC；OTA 在 AM261x 的 Linux 核与 R5F 核之间联调；端到端的 OTA 和远程诊断用 `dispatch` 在开发机上跑一个实例对通。

## 质量目标

- MISRA C:2012 零偏离（受 POSIX 接口限制的偏离逐条登记）。
- 单元测试达到语句覆盖和分支覆盖 100%，核心算法达到 MC/DC。
- 每个模块有需求条目、设计说明和测试记录，可按 ISO 26262 整理成安全档案；信息安全部分按 ISO 21434 整理。