# Requirements

需求条目按模块编号：`SRS_<Module>_<五位序号>`。代码里的 `@srs` 引用这里的编号。

| 编号 | 需求 | 验证方式 |
| --- | --- | --- |
| SRS_Core_00001 | 栈提供全模块共用的错误码，并提供错误码到名称的转换 | `test_core.c` |
| SRS_Osal_00001 | 栈提供操作系统抽象：线程、互斥、条件变量、单调时钟；对象由调用方静态分配，栈内不调用 malloc | `tools/check-headers.rkt` 评审、代码审查 |
| SRS_Osal_00002 | 可创建线程并等待其结束；线程入口带一个参数；线程名有上限 | `osal_thread` |
| SRS_Osal_00003 | 可创建、加锁、尝试加锁、解锁、销毁互斥锁；尝试加锁失败返回 CORE_E_BUSY | `osal_mutex` |
| SRS_Osal_00004 | 可创建条件变量、等待、唤醒一个、唤醒全部、销毁；等待时释放互斥锁 | `osal_condition` |
| SRS_Osal_00005 | 可读取单调时钟（毫秒），可休眠指定毫秒数，信号不打断休眠 | `osal_clock` |
| SRS_Exec_00001 | 栈提供运行管理：一个机器状态和一组功能组状态，功能组状态由配置定义，Off 为保留状态 | `test_exec.c` |
| SRS_Exec_00002 | 初始化后机器状态为 Startup，所有功能组状态为 Off | `exec_init`、`exec_uninitialized` |
| SRS_Exec_00003 | 可为功能组和机器状态注册进入/离开回调；空指针或不完整的回调被拒绝 | `exec_init` |
| SRS_Exec_00004 | 可请求功能组状态切换；不在配置表中的切换被拒绝（CORE_E_NOT_ALLOWED），Off 始终允许 | `exec_transition` |
| SRS_Exec_00005 | 请求在主函数中按功能组序号顺序执行，先调用旧状态的 leave，再调用新状态的 enter | `exec_transition` |
| SRS_Exec_00006 | 可读取功能组当前状态 | `exec_transition` |
| SRS_Exec_00007 | 机器状态切换遵循 Startup→Running→Restart/Shutdown、Running→Restart/Shutdown、Restart→Startup；Shutdown 为终态 | `exec_machine` |
| SRS_Exec_00008 | enter 返回错误时功能组回到 Off 并调用 Off 的 enter；未注册回调的功能组只改状态不回调 | `exec_enter_failure`、`exec_no_handler` |
| SRS_Log_00001 | 栈提供分级日志服务：FATAL 到 VERBOSE 六个等级，带模块名和单调时钟毫秒时间戳，输出到项目提供的 sink | `log_format` |
| SRS_Log_00002 | 初始化时配置 sink、默认等级和模块名表；空指针、缺失模块名或非法等级被拒绝；初始化前调用任何服务返回 CORE_E_NOT_INITIALIZED | `log_init`、`log_uninitialized` |
| SRS_Log_00003 | 每个模块可单独设置等级，只影响该模块 | `log_module_level` |
| SRS_Log_00004 | 低于模块等级的条目被丢弃，其余经 sink 输出；条目在 LOG_ENTRY_MAX_LENGTH 处截断；sink 的失败作为返回值上报 | `log_filter`、`log_truncate`、`log_invalid` |
| SRS_Osal_00006 | 提供 32 位原子读写（获取/释放语义），供无锁队列在共享内存上使用 | `ipc_threads`、`ipc_process` |
| SRS_Osal_00007 | 提供命名共享内存的映射、解除映射和删除；不存在时按参数返回 CORE_E_NOT_FOUND 或创建 | `ipc_process` |
| SRS_Osal_00008 | 可读取单调时钟（纳秒）并绝对等待到指定纳秒时刻（已过时刻立即返回，信号不打断）；这是确定性调度和 TimeSync 的时钟基础 | `osal_clock` |
| SRS_Ipc_00001 | 栈提供本机进程间的消息通道：共享内存中的固定槽位环，单发送者单接收者，无锁，容量为槽位数减一 | `ipc_basic` |
| SRS_Ipc_00002 | 区域由一方创建一次，之后发送方和接收方都能附着 | `ipc_basic`、`ipc_invalid` |
| SRS_Ipc_00003 | 附着到未创建的区域或空指针被拒绝 | `ipc_invalid` |
| SRS_Ipc_00004 | 发送拷贝消息到下一个空槽；满时返回 CORE_E_BUSY，超长或空数据返回 CORE_E_INVALID_ARG，零长度消息有效 | `ipc_basic`、`ipc_invalid` |
| SRS_Ipc_00005 | 接收按顺序拷出最早的消息；空时返回 CORE_E_BUSY，缓冲区不够时丢弃该消息并返回 CORE_E_NOT_OK | `ipc_basic`、`ipc_invalid` |
| SRS_Ipc_00006 | 通道在线程间和经共享内存的进程间都保持顺序，不丢不重 | `ipc_threads`、`ipc_process` |
| SRS_SomeIp_00001 | 提供 SOME/IP 的消息类型、返回码、消息标识（服务号 + 方法/事件号）和请求标识（客户端号 + 会话号）的定义与拆合 | `someip_id`、`someip_header` |
| SRS_SomeIp_00002 | 提供负载写入器：uint8/16/32/64、int8/16/32/64、float、double、带 16 位长度的字符串、带 32 位长度的字节字段和 uint8/uint32 向量；大端编码；缓冲区满返回 CORE_E_OUT_OF_RANGE 且位置不变 | `someip_scalars`、`someip_variable`、`someip_bounds` |
| SRS_SomeIp_00003 | 提供负载读取器，与写入器一一对应；负载提前结束时返回 CORE_E_NOT_OK 且位置不变；目标缓冲区不够返回 CORE_E_OUT_OF_RANGE | `someip_scalars`、`someip_bounds` |
| SRS_SomeIp_00004 | 提供 16 字节头的序列化与反序列化，以及整条消息（头 + 负载）的序列化与解析；长度字段 = 8 + 负载长度 | `someip_header`、`someip_message` |
| SRS_SomeIp_00005 | 解析消息时校验协议版本为 1、长度字段不小于 8、声明的长度不超过实际字节；不完整返回 CORE_E_NOT_OK，版本或长度字段错误返回 CORE_E_STATE_VIOLATION | `someip_message` |
| SRS_Sm_00001 | 提供服务标识（服务号 + 实例号）、代理状态、订阅状态、调用状态的类型定义，所有缓冲区由配置决定，运行期不分配内存 | `sm_binding` |
| SRS_Sm_00002 | 一个绑定（Binding）挂一个传输回调，上面登记代理和骨架；登记幂等，满了返回 CORE_E_RESOURCE_UNAVAILABLE；注销保持其余顺序 | `sm_binding` |
| SRS_Sm_00003 | 收到的报文按类型分发：请求→同服务号的骨架，响应/错误→等待该请求号的代理，通知→订阅了该事件的代理；无人接收返回 CORE_E_NOT_FOUND，畸形报文返回 CORE_E_STATE_VIOLATION | `sm_request`、`sm_reject`、`sm_event`、`sm_invalid` |
| SRS_Sm_00004 | 代理创建后为 INITIAL，由服务发现置为可用/不可用；不可用时不能发请求；失去服务时所有挂起调用立即超时、订阅置为 STOPPED | `sm_reject`、`sm_timeout`、`sm_event` |
| SRS_Sm_00005 | 代理方法调用：请求号 = 客户端号 << 16 \| 会话号，会话号递增且跳过 0；每次调用占一个槽位（满则 CORE_E_RESOURCE_UNAVAILABLE）；超时按 tick 递减（0 为永久等待）；GetReply 在挂起时 CORE_E_BUSY、超时 CORE_E_TIMEOUT、错误响应 CORE_E_NOT_OK 并带回返回码；Cancel 释放槽位；传输失败 CORE_E_COMMUNICATION_ERROR 且不占槽位 | `sm_request`、`sm_transport`、`sm_timeout` |
| SRS_Sm_00006 | 代理订阅：Subscribe 置 PENDING（由服务发现确认后 SetSubscribed ACTIVE），只有 ACTIVE 的订阅才保存通知；新通知覆盖未读取的旧通知；GetEvent 无数据 CORE_E_BUSY；Unsubscribe 释放槽位 | `sm_event` |
| SRS_Sm_00007 | 骨架由服务发现控制 Offered；未提供时的请求回 E_UNKNOWN_SERVICE；StopOffer 清空请求队列和客户端列表 | `sm_reject`、`sm_queue` |
| SRS_Sm_00008 | 骨架请求队列按到达顺序出队（满则丢弃、计数并回 E_NOT_OK）；接口版本不符回 E_WRONG_INTERFACE_VERSION；SendResponse 对 fire-and-forget 请求不发报文；未提供或未登记时 CORE_E_NOT_ALLOWED | `sm_request`、`sm_reject`、`sm_queue` |
| SRS_Sm_00009 | 骨架按客户端列表发送通知（请求号 = 客户端号 << 16）；AddClient 幂等、满了 CORE_E_RESOURCE_UNAVAILABLE；RemoveClient 后不再收到 | `sm_event` |
| SRS_Sm_00010 | 绑定可选安装保护/校验钩子：发送前对整条序列化报文追加认证器，接收时先校验并剥离再分发；校验失败返回钩子的结果且不分发；钩子必须成对安装，置空即移除 | `secoc_binding` |
| SRS_Sm_00011 | 绑定可选安装访问钩子并记录属主进程号：发送前和接收分发前各询问一次，钩子拒绝则 CORE_E_NOT_ALLOWED，报文不发出、不分发；置空即移除 | `iam_hook` |
| SRS_Iam_000
| SRS_Sm_00012 | 未路由钩子：绑定可选安装一个钩子；没有端点处理的报文（CORE_E_NOT_FOUND）交给钩子，钩子返回 CORE_E_NOT_FOUND 时，期待应答的请求按原样回 E_UNKNOWN_SERVICE，否则不答复；`Sm_BindingForward` 把一条完整的 SOME/IP 报文经目标绑定原样发出（访问钩子和保护照常生效），`Sm_BindingSetUnrouted` 置空即移除 | `gw_request`、`gw_route` |01 | 规则表按进程、资源、权限位存放；初始化安装配置规则（权限位为零的跳过），表满 CORE_E_RESOURCE_UNAVAILABLE | `iam_rules` |
| SRS_Iam_00002 | Check 要求请求的权限位全部被同一规则持有，否则 CORE_E_NOT_ALLOWED 并累计拒绝数（供 IdsM 轮询）；可读进程对资源的权限位 | `iam_rules` |
| SRS_Iam_00003 | 运行时可授权（并入已有规则或新建）和撤销（删位，无位的规则删除；无规则 CORE_E_NOT_FOUND） | `iam_rules` |
| SRS_Iam_00004 | `Iam_SmAccess` 作为 Sm 访问钩子：资源 = 服务号与去掉事件位的方法/事件号，请求与响应要 INVOKE，通知要 NOTIFY | `iam_hook` |
| SRS_Persistency_00001 | 存储区按块划分，一块一条记录（魔数、键号、长度、序号、前 12 字节头与值的 CRC-32）；打开时逐块检查，魔数、长度或 CRC 不符的记录忽略并计数，同键取序号最高的记录 | `pers_store` |
| SRS_Persistency_00002 | Read 返回键的最新值；空键 CORE_E_NOT_FOUND，键越界或缓冲区不够 CORE_E_OUT_OF_RANGE | `pers_store` |
| SRS_Persistency_00003 | Write 先把新记录写入空闲块并 flush，成功后才清除旧块的魔数并更新表，掉电时旧值或新值必保其一；无空闲块时先擦除非最新记录的块（擦除失败 CORE_E_COMMUNICATION_ERROR，全部是有效记录 CORE_E_RESOURCE_UNAVAILABLE）；Delete 清除魔数，EraseAll 擦除整个区域 | `pers_store`、`pers_powerfail`、`pers_wear` |
| SRS_Persistency_00004 | 可读取打开后写入的记录数（磨损参考）和打开时忽略的损坏记录数 | `pers_store` |
| SRS_Ucm_00001 | Ucm 依赖 Crypto（镜像哈希）、KeyM（信任锚）、可选的 Persistency（更新状态）和项目移植接口（写镜像、激活、确认、回滚、验签）；初始化时从 Persistency 恢复状态（IDLE/ACTIVATED），没有 Persistency 时只在内存保存 | `ucm_state` |
| SRS_Ucm_00002 | 软件包 = 32 字节头（魔数 PWUP、格式版本、组件数、清单/证书/签名长度）+ 清单（每组件 40 字节：组件号、槽位、镜像长度、SHA-256）+ 证书 + 对头和清单的签名；证书必须是 KeyM 信任锚且验签通过；魔数或长度不符 CORE_E_STATE_VIOLATION，版本不符 CORE_E_NOT_SUPPORTED，激活状态下拒绝新包 CORE_E_BUSY | `ucm_package`、`ucm_reject` |
| SRS_Ucm_00003 | 镜像分块写入时同步哈希并交给移植接口；超过清单长度或写入失败即判失败并计数，并释放哈希流；VerifyImage 比较长度与 SHA-256，不符判失败；拒绝数可读供 IdsM | `ucm_package`、`ucm_reject` |
| SRS_Ucm_00004 | Activate 要求全部组件已校验，经移植接口切换启动槽并把 ACTIVATED 持久化；应用启动正常后 Confirm（回到 IDLE），启动失败 Rollback（回到 IDLE）；两者只在 ACTIVATED 下允许，状态和拒绝数可读 | `ucm_package`、`ucm_state` |
| SRS_SomeIpSd_00001 | 一个代理（Agent）同时承担服务端和客户端角色；传输是单个发送回调，收到的报文交给 Receive；对象和全部表由调用方静态分配 | `sd_offer`、`sd_discover` |
| SRS_SomeIpSd_00002 | 代理写入自身的 IPv4 地址、服务发现端口和服务端口，发出的 Offer 和 Subscribe 据此携带端点选项 | `sd_offer`、`sd_discover` |
| SRS_SomeIpSd_00003 | 收到带组播选项的订阅确认后，把组播地址和端口交给登记的回调 | `sd_discover` |
| SRS_SomeIpSd_00004 | 提供方可登记事件组（可带组播地址和端口），登记提供的服务号必须存在（否则 CORE_E_NOT_FOUND），表满 CORE_E_RESOURCE_UNAVAILABLE | `sd_invalid` |
| SRS_SomeIpSd_00005 | StartProviding 置骨架 Offered 并按初始等待（随机延迟）、重复（间隔翻倍）、主阶段（固定周期）发送带端点选项的 Offer；StopProviding 发 TTL=0 的 Offer 并停止；传输失败 CORE_E_COMMUNICATION_ERROR | `sd_offer`、`sd_reject` |
| SRS_SomeIpSd_00006 | 使用方登记事件组及其事件，StartRequiring 在服务不可用时按同样的阶段发 Find（实例和版本可为任意）；收到匹配的 Offer 置代理可用、刷新 TTL、对每个事件组发 Subscribe；StopRequiring 发 TTL=0 的 Subscribe 并置代理不可用 | `sd_discover`、`sd_expiry`、`sd_invalid` |
| SRS_SomeIpSd_00007 | 服务端只接受登记过的客户端地址；Subscribe 按地址找到客户端号加入骨架列表、登记订阅 TTL、回带 TTL 的 Ack（事件组有组播则带组播选项）；未知客户端、未知事件组或畸形 Subscribe 回 TTL=0 的 Ack；Subscribe TTL=0 或订阅过期时移除客户端 | `sd_discover`、`sd_reject`、`sd_expiry` |
| SRS_SomeIpSd_00008 | 客户端收到 Ack：TTL≠0 置订阅 ACTIVE 并把事件置 ACTIVE，TTL=0 置 STOPPED；服务端停止 Offer 或 Offer TTL 过期置代理不可用 | `sd_discover`、`sd_expiry` |
| SRS_SomeIpSd_00009 | 报文格式：MessageId 0xFFFF8100、RequestId 0、接口版本 1；负载为标志、16 字节条目（类型、选项数、首选项索引、服务号、实例号、主版本、24 位 TTL、事件组）和选项数组长度及选项；选项为长度 9 的 IPv4 端点（地址、UDP、端口） | `sd_offer`、`sd_discover` |
| SRS_SomeIpSd_00010 | Receive 校验头（服务号、REQUEST、协议版本、返回码）和条目/选项边界，畸形报文返回 CORE_E_STATE_VIOLATION，不匹配的 Find/Offer 不回答 | `sd_reject`、`sd_invalid` |
| SRS_SomeIpSd_00011 | MainFunction 每 tick 推进：Offer/Find 阶段定时器、服务端订阅 TTL、客户端 Offer TTL；每 tick 为 10 ms | `sd_offer`、`sd_expiry` |
| SRS_Crypto_00001 | 服务一次绑定一个引擎函数表（算法来自芯片安全模块或主机库），栈内不实现算法；密钥槽、工作区由调用方静态分配，运行期不分配内存 | `crypto_init`、`tools/check-headers.rkt` |
| SRS_Crypto_00002 | 密钥槽管理：导入（长度 1..最大值、用途非 0，占用则 CORE_E_RESOURCE_UNAVAILABLE）、生成（需引擎随机数）、复制与导出（需 EXPORT 用途，缓冲区不够 CORE_E_OUT_OF_RANGE）、擦除（代数保留）、查询；槽空 CORE_E_NOT_FOUND，未知槽 CORE_E_OUT_OF_RANGE | `crypto_key`、`crypto_generate` |
| SRS_Crypto_00003 | AES-128-CBC：整块原位加解密，长度非 16 的倍数 CORE_E_INVALID_ARG；密钥必须 16 字节且带 ENCRYPT/DECRYPT 用途 | `crypto_cbc`、`crypto_vectors_cbc` |
| SRS_Crypto_00004 | AES-CMAC：生成时按请求长度截断（1..16），校验时比较前缀，恒定时间比较，不符 CORE_E_STATE_VIOLATION；密钥用途 MAC_GENERATE/MAC_VERIFY | `crypto_mac`、`crypto_vectors_cmac` |
| SRS_Crypto_00005 | AES-128-GCM：IV 1..16 字节，附加重认证数据不加密但认证；解密时标签不符 CORE_E_STATE_VIOLATION | `crypto_gcm`、`crypto_vectors_gcm` |
| SRS_Crypto_00006 | SHA-256 一次计算；多段哈希运行期间 CORE_E_BUSY | `crypto_hash`、`crypto_vectors_hash` |
| SRS_Crypto_00007 | 多段 SHA-256：Start 占用唯一上下文，Update/Finish 在上下文外 CORE_E_NOT_ALLOWED，Finish 后上下文释放 | `crypto_hash`、`crypto_vectors_hash` |
| SRS_Crypto_00008 | HMAC-SHA-256：任意长度密钥，生成或校验 1..32 字节标签，规则同 CMAC | `crypto_hmac`、`crypto_vectors_hmac` |
| SRS_Crypto_00009 | 随机数：来自引擎，生成后写入密钥槽（来源 GENERATED，不可导出）；引擎无随机数 CORE_E_NOT_SUPPORTED，失败 CORE_E_COMMUNICATION_ERROR 并清零输出 | `crypto_generate`、`crypto_vectors_hmac` |
| SRS_Crypto_00010 | 主机参考引擎绑定 OpenSSL（仅主机、安装时编译），公开向量验证：SP 800-38A CBC、RFC 4493 CMAC、GCM 零向量、FIPS 180 SHA-256、RFC 4231 HMAC | `test_crypto_vectors.c` |
| SRS_SecOC_00001 | 一个实例对应一把 CMAC 密钥和一个认证器长度（1..16 字节，越界 CORE_E_OUT_OF_RANGE）；对象由调用方静态分配，算法经 Crypto 服务调用 | `secoc_init` |
| SRS_SecOC_00002 | 保护：输出 = 原报文 ‖ 4 字节大端新鲜值（每条递增，从 1 起）‖ 截断 CMAC（覆盖原报文与新鲜值）；输出缓冲不够 CORE_E_RESOURCE_UNAVAILABLE | `secoc_protect` |
| SRS_SecOC_00003 | 校验：CMAC 不符、长度不足以容纳附加字段或新鲜值不大于上次接受的值均拒绝并计数，返回 CORE_E_STATE_VIOLATION（重放保护）；通过后剥去附加字段输出原报文 | `secoc_verify`、`secoc_binding` |
| SRS_SecOC_00004 | Sm 绑定可安装一对保护/校验钩子（`Sm_BindingSetSecurity`，只给一个钩子 CORE_E_INVALID_ARG）：发送时追加认证器，接收时先校验再分发，篡改的报文到不了骨架 | `secoc_binding`、`SRS_Sm_00010` |
| SRS_SecOC_00005 | 发送端复位或计数回绕后，接收端用 `SecOC_SetReceiveFreshness` 下调接受基线；默认只接受严格更新的新鲜值 | `secoc_verify` |
| SRS_SecOC_00006 | 拒绝计数可读（`SecOC_GetDropCount`），供 Iam/IdsM 作为入侵检测输入 | `secoc_init`、`secoc_verify` |
| SRS_KeyM_00001 | 密钥材料只在 Crypto 的槽里，KeyM 按密钥号记录状态（EMPTY/READY/STAGED）、属主和允许用途；对象静态分配，初始化后全部为空、无信任锚 | `keym_init` |
| SRS_KeyM_00002 | 产线导入：只能进空槽（原地覆盖 CORE_E_STATE_VIOLATION），长度 1..最大值，记录属主（进程号或 ANY）与用途位 | `keym_provision` |
| SRS_KeyM_00003 | 派生：HMAC-SHA-256(主密钥, info) 的前 16 字节导入空槽；主密钥需 DERIVE 用途，派生密钥永不授予 EXPORT | `keym_derive` |
| SRS_KeyM_00004 | 更新第一阶段：Ucm 下发的密钥用 GCM（密钥加密密钥 KEK、IV）解包到槽的暂存区，密文后附 16 字节标签；标签不符 CORE_E_STATE_VIOLATION 且不留残余；STAGED 中不能再暂存 | `keym_update` |
| SRS_KeyM_00005 | 更新第二阶段：Commit 先擦除旧密钥再导入暂存密钥（代数递增，失败不会留下旧密钥），暂存区清零；Abort 丢弃暂存密钥，空槽回到 EMPTY、原有密钥的槽保持 READY | `keym_update` |
| SRS_KeyM_00006 | 权限：供 Iam 调用；槽需 READY，属主匹配（ANY 匹配全部）且所需用途是槽用途的子集，否则 CORE_E_NOT_ALLOWED | `keym_provision` |
| SRS_KeyM_00007 | 删除：只有属主可删除，Crypto 槽擦除（代数保留），槽回到 EMPTY | `keym_provision` |
| SRS_KeyM_00008 | 信任锚：证书的 SHA-256 指纹安装到锚表（0..最大值-1），供 SecBoot 与 Ucm 校验证书 | `keym_anchor` |
| SRS_KeyM_00009 | 证书校验：指纹与任一已安装锚相同即通过并返回锚号，否则 CORE_E_STATE_VIOLATION；指纹比较恒定时间 | `keym_anchor` |
| SRS_SecBoot_00001 | 一个实例对应一个 Crypto（镜像哈希）、一个 KeyM（信任锚）和项目移植的验签回调；两个槽的记录（状态、尝试次数）可由移植层持久化与恢复 | `secboot_init` |
| SRS_SecBoot_00002 | 清单格式：魔数 "PWSB"、清单长度、镜像长度、镜像 SHA-256（大端）、证书长度、签名长度、证书、签名（覆盖 52 字节头部）；过短、魔数/长度不符、证书不在信任锚内、签名不符均 CORE_E_STATE_VIOLATION 并计数；验签通过后开始哈希 | `secboot_manifest` |
| SRS_SecBoot_00003 | 镜像按任意分块送入 SHA-256，超过声明长度立即拒绝，Finish 比较哈希与长度（恒定时间）；不符 CORE_E_STATE_VIOLATION 并计数，拒绝数可读 | `secboot_image` |
| SRS_SecBoot_00004 | 镜像校验通过后 ABL 把槽置为 TRIAL（尝试次数清零），应用启动后由 Exec 确认为 VALID；EMPTY 或 BAD 的槽不能确认 | `secboot_slot` |
| SRS_SecBoot_00005 | 选择槽：优先尝试次数未达上限的 TRIAL 槽且本次选择计一次（移植层在跳转前持久化），否则选 VALID 槽；BAD、EMPTY 不选，无槽可选 CORE_E_NOT_FOUND 进入恢复模式；ReportFailure 直接置 BAD | `secboot_slot` |
| SRS_IdsM_00001 | 传感器按编号配置：严重度、阈值、窗口长度（1..IDSM_WINDOW_MAX 拍）、可选的轮询计数回调；编号越界、窗口或阈值非法 CORE_E_OUT_OF_RANGE，重复编号 CORE_E_RESOURCE_UNAVAILABLE | `idsm_init` |
| SRS_IdsM_00002 | 事件传感器：模块通过 Report 上报一次事件，累加到下一拍；未配置的传感器 CORE_E_NOT_FOUND | `idsm_event` |
| SRS_IdsM_00003 | MainFunction 每拍把信号增量写入窗口环（上报事件之和或轮询计数器的差值，计数器回退视为复位从零计）；窗口内达到阈值触发一次告警回调（编号、严重度、本次增量），降到阈值的四分之一以下解除；告警总数可读 | `idsm_event`、`idsm_polled` |
| SRS_TimeSync_00001 | 实例静态分配；初始化后处于 UNSYNC，读时间或换算到单调时钟返回 CORE_E_STATE_VIOLATION；配置含进入 HOLDOVER 的超时（0 为不检测）和跳变阈值（0 为不计数） | `timesync_init` |
| SRS_TimeSync_00002 | 每个同步样本（gPTP、协处理器或后端时间）经 Update 刷新偏移（同步时间减单调时间）并进入 SYNC；与上次偏移之差超过阈值计一次跳变；时间源报告的频差经 SetRate 以 ppb 修正，超出 TIMESYNC_RATE_MAX_PPB 返回 CORE_E_OUT_OF_RANGE，改速率时把已累计的漂移折入偏移，时间保持连续 | `timesync_sync`、`timesync_rate` |
| SRS_TimeSync_00003 | 同步时间 = 单调时间 + 偏移 + 自上次样本起按速率累计的漂移；GetTime 读同步时间，ToMonotonic 把同步时间上的截止时刻换算到单调时钟供 Osal_SleepUntilNs 使用，来回换算误差小于主机调度抖动 | `timesync_sync`、`timesync_rate` |
| SRS_TimeSync_00004 | MainFunction 周期检查：SYNC 状态下超过超时没有样本则进入 HOLDOVER 并计一次丢失（模型自由运行，时间仍可读），下一个样本回到 SYNC；状态和计数（样本数、丢失数、跳变数、当前偏移与速率）可读 | `timesync_holdover` |
| SRS_Sched_00001 | 执行器静态分配；初始化校验调度表（偏移严格递增且小于超周期）和任务（回调非空、条目引用的任务号有效、数量不超 SCHED_ENTRY_MAX/SCHED_TASK_MAX），违规按参数返回错误；初始化后处于 STOPPED | `sched_init` |
| SRS_Sched_00002 | Start 以单调时钟上的绝对时刻作为超周期起点；Stop 在本次激活结束后停止，停止状态下 RunOnce 返回 CORE_E_NOT_ALLOWED，Run 立即返回 | `sched_run`、`sched_init` |
| SRS_Sched_00003 | RunOnce 等到条目的绝对时刻（Osal_SleepUntilNs，已过立即执行、不累积漂移），运行任务到结束；迟到量（相对表偏移）超过阈值和运行时间超过 WCET（0 为不检查）只计数并报告给监控回调，不跳过、不修复；每个任务的激活数、最大迟到、最大运行时间和超时数可读 | `sched_run`、`sched_late` |
| SRS_Sched_00004 | 全局时间被纠正后，ReAnchor 给出的新起点在下一个超周期边界生效（已在首条目之前则立即生效）；当前超周期按原表走完 | `sched_reanchor` |
| SRS_ExecDet_00001 | 客户端静态分配；初始化校验配置（工作线程数不超 EXECDET_WORKER_MAX；没有同步主机的客户端必须有周期时间，事件触发需要主机），按配置创建工作线程池；Deinit 停止并回收线程池，之后可复用存储 | `execdet_init` |
| SRS_ExecDet_00002 | WaitForActivation 的激活顺序固定：REGISTER_SERVICES、SERVICE_DISCOVERY、INIT 各一次且立即返回，之后是 kRun 周期；kRun 次数达到配置值（0 为不限）或主机应答 TERMINATE 时返回 TERMINATE 并保持；主机要求时插入一次 SERVICE_DISCOVERY 后继续 kRun | `execdet_periodic`、`execdet_sync` |
| SRS_ExecDet_00003 | 周期激活落在“上次名义时刻 + 周期”的时间栅格上，等待不累积漂移；有主机时首个 kRun（周期为 0 时每个 kRun）的激活时刻取自主机应答，0 表示立即；主机不可达返回 CORE_E_COMMUNICATION_ERROR，本次不激活 | `execdet_periodic`、`execdet_sync`、`execdet_nosync` |
| SRS_ExecDet_00004 | 激活时间戳是名义栅格时刻（不是实际唤醒时刻），周期内多次读取不变；不在 kRun 周期内、或周期为 0 时读取下一个激活时刻返回 CORE_E_NOT_ALLOWED | `execdet_periodic` |
| SRS_ExecDet_00005 | 上一 kRun 周期超过周期时间时下一次等待返回 CORE_E_TIMEOUT，激活仍为 RUN、栅格不变、不跳过；周期时长、迟到量、超限次数计入统计并可读 | `execdet_overrun` |
| SRS_ExecDet_00006 | 同步主机执行 M-of-N：本轮收到不少于 M 个不同客户端的请求时给出应答——首个 kRun 在配置的时刻（未配置则留一个周期的提前量），事件触发为立即，NotifyServiceChange 后一次 SERVICE_DISCOVERY，最大循环数达到上限为 TERMINATE；所有请求过的客户端取走应答后本轮结束，之后到达的请求开启下一轮，本轮未结束前已取走应答的客户端再请求返回 CORE_E_BUSY，同一客户端重复请求不重复计数 | `execdet_master`、`execdet_sync` |
| SRS_ExecDet_00007 | 随机数由种子决定（SplitMix64），SetRandomSeed 可重置，种子 0 视为 1；工作线程池按容器顺序分发元素，每个元素的随机数只取决于种子、周期号和序号，与线程数和调度无关；线程数为 0 时在调用线程顺序执行；空容器不报错 | `execdet_random`、`execdet_pool` |
| SRS_Sched_00005 | 执行器计数可读：已开始的超周期数、迟到总数、超时总数、最大迟到量；状态可读 | `sched_run`、`sched_late`、`sched_reanchor` |
| SRS_Crc_00001 | 提供 AUTOSAR CRC 库的五个例程：CRC-8 SAE J1850（0x1D）、CRC-8 H2F（0x2F）、CRC-16 CCITT-FALSE（0x1021）、CRC-32 IEEE 802.3、CRC-32 0xF4ACFB13；按位计算不放表，可重入；按 AUTOSAR 约定支持分段续算（上次结果作起始值、isFirstCall 为 FALSE）；对 "123456789" 的结果与公开校验值一致（0x4B、0xDF、0x29B1、0xCBF43926、0x1697D06A） | `crc_vectors` |
| SRS_E2E_00001 | Profile 1 保护：写 4 位计数器（0..14 循环）到配置字节的低半字节，CRC-8 SAE J1850 覆盖 Data ID（BOTH/LOW/ALT/NIBBLE 四种模式）和除 CRC 字节外的全部字节，NIBBLE 模式把 Data ID 高字节的低半字节放在计数器字节的高半字节；配置非法（模式、偏移越界）返回参数错误 | `e2e_p01` |
| SRS_E2E_00002 | Profile 1 检查：先比 CRC（不符 WRONGCRC），再按计数器步进判断：0 为 REPEATED，1 为 OK，2..MaxDeltaCounter 为 OKSOMELOST 并跟随计数器，超过为 SYNCERR（MaxDeltaCounter 为 14 时视为 OK 不失步） | `e2e_p01` |
| SRS_E2E_00003 | Profile 2：4 位计数器（0..15）选择 16 个 Data ID 之一，CRC-8 0x2F 覆盖该 ID 和除 CRC 字节外的数据；检查同 Profile 1 但无 OKSOMELOST（步进 1..MaxDeltaCounter 为 OK） | `e2e_p02` |
| SRS_E2E_00004 | Profile 4：8 字节头 = 长度（2 字节大端）+ 计数器（2 字节大端，不计入 CRC）+ CRC-32 0xF4ACFB13（4 字节大端，覆盖长度、4 字节 Data ID 和头后的数据）；检查时长度或 CRC 不符为 WRONGCRC，计数器按 16 位范围判断 | `e2e_p04` |
| SRS_E2E_00005 | Profile 5：8 位计数器（不计入 CRC），CRC-16 CCITT-FALSE 两字节大端覆盖 2 字节 Data ID 和除 CRC 字节外的数据；检查同 Profile 2（256 位范围） | `e2e_p05` |
| SRS_Phm_00001 | 监视器静态分配；每个被监视实体按编号配置：Alive 监督（检查点 + 超时）、Deadline 监督（起始/结束检查点 + 最小/最大时长，最大值不小于最小值）、逻辑监督（允许的检查点先后关系，`PHM_CHECKPOINT_ANY` 表示任意前驱）；实体号重复返回 CORE_E_RESOURCE_UNAVAILABLE，数量超上限 CORE_E_OUT_OF_RANGE；初始化后全部 OK，反应回调必填 | `phm_init` |
| SRS_Phm_00002 | Checkpoint 更新对应 Alive 监督的时间戳、开启/结束对应 Deadline（结束时不足最小值立即判 DEADLINE_EARLY）、按逻辑规则核对与前驱的先后（不允许则判 LOGICAL）；FAILED 或 DISABLED 实体的检查点被忽略，所以一次故障只上报一次 | `phm_alive`、`phm_deadline`、`phm_logical` |
| SRS_Phm_00003 | MainFunction 周期检查：Alive 检查点超过超时未到判 ALIVE_TIMEOUT，运行中的 Deadline 超过最大值判 DEADLINE_TIMEOUT；判定后实体进入 FAILED 并调用反应回调一次 | `phm_alive`、`phm_deadline` |
| SRS_Phm_00004 | 项目重启进程后调用 Restart：实体回到 OK，所有监督重新开始，历史失败数保留；SetEnabled 关闭监督（不再判定、忽略检查点），重新开启等同于重启 | `phm_alive` |
| SRS_Phm_00005 | 可读实体状态（OK/FAILED/DISABLED，未配置返回 DISABLED）、总失败数和单实体失败数（供 SOVD、IdsM 读取） | `phm_init`、`phm_alive` |
| SRS_Dm_00001 | 初始化检查端口（seed/key 回调必填，CHASSIS 目标的条目需要 forward 回调）、DID 数量不超过 DM_DID_MAX、例程不超过 DM_ROUTINE_MAX、标识符不重复；初始化后为默认会话、上锁，请求数与负响应数为 0 | `dm_init` |
| SRS_Dm_00002 | 会话控制 0x10：默认/扩展/编程三种会话，编程会话需先通过安全访问（否则 NRC 0x33），应答带 P2 与 P2* 时间；回到默认会话时重新上锁；扩展或编程会话在 S3 超时内无请求（`MainFunction` 判定）自动回默认会话并上锁；3E 00 应答、3E 80 不应答 | `dm_session` |
| SRS_Dm_00003 | 安全访问 0x27：请求种子经端口回调生成；发送 key 时先校验时序（无种子 0x24、层级不符 0x24），key 错误 NRC 0x35，连续错 key 达到配置次数后锁定并回 NRC 0x36（之后所有 0x27 都回 0x36 直到重新初始化）；已解锁时请求种子回零种子 | `dm_security` |
| SRS_Dm_00004 | 数据与例程：0x22 支持多个 DID（本地回调读取；CHASSIS 目标的 DID 经 forward 转发到 chassis 的 Dcm 并拼回结果），0x2E 按会话位与安全位检查，0x31 启动/停止/查询结果并回例程状态；未知 DID/例程 NRC 0x31，会话不允许 0x7F，需要安全访问 0x33；0x19 按状态掩码读 DTC、0x14 清除 DTC、0x11 复位均经端口回调，端口未提供回 0x11；未知服务回 0x11 | `dm_data` |
| SRS_Dm_00005 | DoIP 接收：校验协议版本（不符 NOT_ALLOWED）、负载类型必须为 0x8001（否则 NOT_SUPPORTED）、负载长度与目标逻辑地址（不符 INVALID_ARG / NOT_ALLOWED）；应答包装为 0x8002，源地址为本机、目标地址为请求的源地址；抑制正响应时不产生应答包 | `dm_doip` |
| SRS_Net_00001 | 初始化后套接字池为空、计数为零（打开数、关闭数、收发字节、超时数、错误数可读）；`Net_Ipv4`/`Net_Ipv4Byte` 在四个字节与 32 位主机序地址之间换算，索引越界返回 0 | `net_init` |
| SRS_Net_00002 | 打开套接字从固定池分配（TCP/UDP 两种协议），绑定本地端口（0 由系统选），并设置默认收发超时；未初始化 NOT_INITIALIZED、未知协议 INVALID_ARG、池满 RESOURCE_UNAVAILABLE、系统失败 COMMUNICATION_ERROR；关闭释放槽位并清除回调登记，重复关闭或关闭非本池套接字 STATE_VIOLATION | `net_init` |
| SRS_Net_00003 | TCP 监听：`Net_TcpListen` 进入监听并把套接字设为非阻塞（accept 永不阻塞）；`Net_TcpAccept` 在连接超时内等待一个挂起连接，取到后分配新套接字、恢复阻塞模式并报告对端地址，无连接时返回 OK 且输出 NULL，池满 RESOURCE_UNAVAILABLE | `net_tcp`、`net_poll` |
| SRS_Net_00004 | TCP 连接：`Net_TcpConnect` 只接受点分 IPv4 文本（其他格式 INVALID_ARG），非阻塞连接加 poll 等待可写，超时 TIMEOUT、被拒或出错 COMMUNICATION_ERROR，失败时释放套接字且输出 NULL；成功后恢复阻塞模式 | `net_tcp` |
| SRS_Net_00005 | 面向连接的收发：`Net_Send` 报告实际交给系统的字节数（可少于长度）；`Net_Receive` 返回收到的字节数，0 表示对端关闭；无数据按接收超时返回 TIMEOUT；NULL 参数、零长度、未打开的套接字分别 INVALID_ARG / STATE_VIOLATION | `net_tcp` |
| SRS_Net_00006 | UDP 收发：`Net_SendTo`/`Net_ReceiveTo` 带对端地址与端口（主机序），接收报告发送方；在 TCP 套接字上调用 STATE_VIOLATION，超时 TIMEOUT | `net_udp` |
| SRS_Net_00007 | 选项：非阻塞模式（记录在套接字上）、地址复用、收发超时（毫秒）、TCP 保活、UDP 广播；平台不支持的选项 NOT_SUPPORTED，未知选项 INVALID_ARG，系统拒绝 COMMUNICATION_ERROR 并计错误 | `net_poll` |
| SRS_Net_00008 | 多路复用：`Net_Poll` 对一组套接字等待读/写事件，0 超时立即返回，无事件 TIMEOUT，输出每项的事件位（含错误）；`Net_SetCallback` 登记回调（无事件位 INVALID_ARG），`Net_MainFunction` 轮询所有已登记套接字并调用就绪者，无登记时只等待 | `net_poll` |
| SRS_Sovd_00001 | 初始化检查应用数量（不超过 SOVD_APP_MAX、每个应用的数据项不超过 SOVD_DATA_MAX、名称不重复），初始化后为只读模式、计数为零；端口可以为 NULL（需要端口的资源回 501）；模式可切换为读写，请求数、错误数（4xx/5xx）和只读拒绝数可读 | `sovd_init` |
| SRS_Sovd_00002 | HTTP 解析：从请求行识别 GET/PUT/POST/DELETE，路径去掉查询串并零结尾，正文偏移指向空行之后；未知方法 INVALID_ARG、尚未收齐请求行 COMMUNICATION_ERROR、路径过长 OUT_OF_RANGE；`Sovd_BuildHttpResponse` 生成带状态短语、Content-Type: application/json、Content-Length 的完整响应，缓冲不够 RESOURCE_UNAVAILABLE | `sovd_http` |
| SRS_Sovd_00003 | 读资源：`/vehicle`（车辆标识、型号、模式、应用数）、`/vehicle/apps`（应用名数组）、`/vehicle/apps/{app}`（名称、版本、运行状态）、`/vehicle/apps/{app}/data`（数据项名数组）；JSON 字符串转义引号、反斜杠和控制字符，数字按类型输出 | `sovd_read` |
| SRS_Sovd_00004 | 故障：`GET /vehicle/faults` 与 `GET /vehicle/apps/{app}/faults` 把端口的记录（3 字节 DTC + 1 字节状态）编码为 `{"faults":[{"dtc":"0x123456","status":"0x2F"}]}`；`DELETE` 清除（只读模式 403），其他方法 405 | `sovd_read`、`sovd_write` |
| SRS_Sovd_00005 | 数据项：`GET .../data/{name}` 返回名称、类型和值；`PUT` 的正文按 `{"value":...}` 解析（字符串、整数、无符号数、布尔、浮点按字面推断类型），缺键或无法解析 400；未知数据项 404；配置、日志、更新状态以端口给出的 JSON 原文透传 | `sovd_read`、`sovd_write` |
| SRS_Sovd_00006 | 诊断入口：`POST /vehicle/apps/{app}/diagnostics` 的 `{"request":"22F187"}` 十六进制解码为 UDS 请求交给端口（经 Dm），应答以 `{"response":"62F18701"}` 返回，UDS 负响应也是 200；十六进制非法或为空 400，GET/PUT/DELETE 405 | `sovd_write` |
| SRS_Sovd_00007 | 访问模式：只读模式下所有写操作（PUT、DELETE、POST diagnostics）返回 403 并计数，GET 不受影响；写操作中端口返回 NOT_FOUND/NOT_SUPPORTED/INVALID_ARG/STATE_VIOLATION 分别映射为 404/501/400/409，其他错误 500；未知资源 404；4xx/5xx 且无正文时生成 `{"error":"..."}` | `sovd_write`、`sovd_read` |
| SRS_Sovd_00008 | WebSocket 帧：服务端编码不带掩码（短帧 2 字节头、126 为 4 字节头、更长为 10 字节头）；解析客户端帧必须带掩码（否则 COMMUNICATION_ERROR），在原缓冲内解掩码并返回 opcode、载荷偏移与长度，截断帧 INVALID_ARG | `sovd_ws` |
| SRS_Json_00001 | 写入器：固定缓冲上的游标，Begin/End、Key（按上一个字符决定是否补逗号）、Raw、Int、Uint、Double、Bool 顺序追加；每步检查剩余空间，溢出不越界并在 Finish 报 RESOURCE_UNAVAILABLE；缓冲为 NULL 时只统计长度 | `json_writer` |
| SRS_Json_00002 | 字符串转义：引号、反斜杠加反斜杠，换行、制表、回车以及其余小于 0x20 的字符写成 `\n`、`\t`、`\r`、`\u00XX` | `json_string` |
| SRS_Json_00003 | 读取：Json_Find 按键取一个原始 token（字符串连闭合引号、数字、字面量、按括号配平的对象/数组），键不存在 NOT_FOUND，Json_FindLast 取同名成员的最后一次出现（用于消息里排在 payload 之后的成员）；Json_Value 转为类型化值，字符串解转义（含 `\uXXXX` 到 UTF-8，不支持代理对），数字必须整段是数字，未闭合字符串、未知字面量、NULL 入参均 INVALID_ARG | `json_reader` |
| SRS_Conn_00001 | 会话状态机：DISCONNECTED → CONNECTING（传输连接）→ HELLO_SENT → CONNECTED，传输错误或 hello 超时进入 RECONNECT_WAIT，等待 reconnectMs 后重连；Init 可作用于任意内存（魔数区分），重复 Init 关闭旧会话；计数 sent/received/acked/retries/rejected/reconnects | `conn_state` |
| SRS_Conn_00002 | hello：`{"id","timestamp","type":"hello","payload":{"vehicle-id","contract-version":1,"software":[...]}}`，id 为 16 字节随机数的十六进制，timestamp 为 UTC ISO 8601 毫秒；welcome 携带的 heartbeat 周期覆盖本地心跳配置 | `conn_hello` |
| SRS_Conn_00003 | 接收：换行分帧（NDJSON），跨多次 receive 的分片拼成一行；welcome 进入 CONNECTED；ack 的 id 与待确认事件一致时清掉待确认并回调 OK，其他 id 忽略；未知类型 STATE_VIOLATION，超长行丢弃并计数 | `conn_receive` |
| SRS_Conn_00004 | 事件：同一时间只允许一条待确认事件（否则 STATE_VIOLATION）；每条带 id/timestamp，未在 heartbeatMs 内收到 ack 就重发，重发 retryMax 次后丢弃并回调 TIMEOUT；连接前发送 STATE_VIOLATION，超出 CONN_TX_MAX 报 RESOURCE_UNAVAILABLE 且不占用待确认位 | `conn_event` |
| SRS_Conn_00005 | 指令：只接受 CONNECTED 状态；指令必须带 type/payload/sequence/signature；签名对象是去掉 signature 成员后的消息原文（由端口 verifyCommand 验证），sequence 必须严格大于已接受的最大值；两者任一不满足即 STATE_VIOLATION 并计数，通过后把 type 与 payload 原文交给端口 command | `conn_command` |
| SRS_Ota_00001 | 软件清单：check-update 指令回复 `software-report` 事件，payload 的 `software` 数组列出配置的每个 ECU（ecu/id/version）；会话忙时事件排队，由主函数在收到 ack 后补发，未连接时返回 STATE_VIOLATION | `ota_report` |
| SRS_Ota_00002 | 下载：download 指令带 assignment/package/urls/signature；先用端口 verifyPackage 验包签名，失败即回 aborted；package 的 components 给出每个 ECU 的 size 与 sha256，按 chunkSize 逐块 fetch 并写入 storageWrite，同时用 Crypto 计算 SHA-256，组件边界比对摘要；全部匹配且字节数一致回 download-result ok，否则 hash-mismatch；每 progressEvery 字节回 download-progress；下载中再收到 download 一律回 aborted，不打断当前下载 | `ota_download` |
| SRS_Ota_00003 | 安装：install 指令交给端口 install，结果 ok / failed-rolled-back / failed-pending-rollback 以 install-result 回报，附 detail、reboot 与 confirmed；ok 且需要重启时把 assignment 持久化并等待 confirm 指令，confirm 的 assignment 匹配后回 confirmed 最终报告并清除持久化状态 | `ota_install` |
| SRS_Ota_00004 | 重启续报：Init 通过端口 restore 取回等待确认的 assignment，连接建立后立即发 confirmed 最终报告并清除持久化状态；restore 无内容则不报 | `ota_reboot` |
| SRS_Ota_00005 | 指令归属：只处理 check-update/download/install/confirm，其他类型返回 NOT_SUPPORTED 交给其他处理者（如远程诊断会话）；NULL 参数返回 INVALID_ARG | `ota_init` |
| SRS_Ota_00006 | 计数：commands/downloads/downloadFailures/installs/installFailures/reports/rejected，GetState 返回 IDLE/DOWNLOADING/PENDING_CONFIRM | `ota_report` |
| SRS_Rdiag_00001 | 初始化：复制配置与端口，无打开的会话，队列为空，计数为零；任一必要指针为 NULL 返回 INVALID_ARG；其他指令类型返回 NOT_SUPPORTED 交给其他处理者（如 Ota） | `rdiag_init` |
| SRS_Rdiag_00002 | 会话：`open-session` 记下会话、模式（`read-only`/`read-write`）与资源前缀并回 `session-opened`；已有会话时拒绝（STATE_VIOLATION，原会话不变）；配置 `allowReadWrite` 为 0 时读写会话立即回带 detail 的 `session-closed`；模式或资源无效返回 INVALID_ARG/OUT_OF_RANGE；通道未连接返回 STATE_VIOLATION 且会话不建立；`close-session` 与 `Rdiag_Close` 解绑并回 `session-closed`（可带 detail） | `rdiag_init`、`rdiag_write` |
| SRS_Rdiag_00003 | 请求：`sovd-request` 的路径去掉查询串后必须落在资源前缀下（按段匹配），否则 403；只读会话的非 GET 请求 403；其余请求以会话的模式交给 `Sovd_Handle`，结束后恢复 `Sovd` 原来的模式；回答以 `sovd-response`（`session`、`request`、`status`、`body`，body 为转义后的 JSON 字符串）发出，无法处理的请求回 500；每条已回答的请求调用端口 `audit`（可为 NULL） | `rdiag_request`、`rdiag_write` |
| SRS_Rdiag_00004 | 事件排队：`Conn` 挂着未确认事件时回答进入队列（`RDIAG_QUEUE_MAX`），`Rdiag_MainFunction` 在 ack 到达后按序补发；队列满时丢弃并计 `dropped`；放不进通道行的回答换成简短的 500 回答；通道断开时 `Rdiag_MainFunction` 保留队列并返回 OK | `rdiag_request`、`rdiag_write` |
| SRS_Rdiag_00005 | 会话归属：不是当前会话的 `sovd-request`/`close-session` 不做任何事并返回 OK（车辆离线期间会话可能在后端已关闭）；请求缺字段或路径不是绝对路径返回相应错误并计 `rejected` | `rdiag_init`、`rdiag_request` |
| SRS_Rdiag_00006 | 计数：commands/requests/forbidden/rejected/deferred/dropped，`Rdiag_GetStats` 复制计数；NULL 参数返回 INVALID_ARG；`Rdiag_DeInit` 后实例不可用 | `rdiag_init`、`rdiag_request` |
| SRS_Bridge_00001 | 片间链路：SoC 与 MCU 之间按统一信封传输整条 SOME/IP 报文和原始数据块，信封为 20 字节头 + 负载 + CRC32（IEEE 802.3，覆盖版本到负载末尾，大端）；常量与 chassis 的 `Bridge_Types.h` 逐字节一致，两仓以同一条黄金帧（通道 0x8100、负载 `123456789`、时间戳 0x0102030405060708、CRC `c9cbce8f`）验证 | `bridge_golden_frame` |
| SRS_Bridge_00002 | 绑定：`Bridge_Init` 用配置里的写回调、轮询读回调（可空）、时间回调（可空）、静态路由表和本地绑定初始化链路；链路本身是一个 Sm 绑定，MCU 提供的服务在本端的代理注册在它上面 | `bridge_proxy_round_trip` |
| SRS_Bridge_00003 | 生命周期：`Bridge_Init` 置零计数器、序号从 0 起；任一必要项缺失（NULL 指针、无写回调、无本地绑定、路由数与路由表不符）返回 `CORE_E_INVALID_ARG`；`Bridge_DeInit` 后各服务返回 `CORE_E_NOT_INITIALIZED` | `bridge_development_errors` |
| SRS_Bridge_00004 | 发送：`Bridge_Send` 的通道必须在路由表中（否则 `CORE_E_NOT_FOUND` 并计 rejected），长度 1..`BRIDGE_PAYLOAD_MAX`（否则 `CORE_E_OUT_OF_RANGE`）；帧的序号逐帧加一并在 0xFFFF 回绕，时间戳取时间回调（无则 0）；传输写回调拒绝时返回 `CORE_E_COMMUNICATION_ERROR` 且不计入已发帧数 | `bridge_golden_frame`、`bridge_development_errors` |
| SRS_Bridge_00005 | 代理发送：链路绑定上的代理发出报文时，绑定取报文前两字节的服务号为通道并成帧发出；服务不在路由表或报文超过最大负载时返回 `CORE_E_NOT_FOUND` 并计 rejected | `bridge_proxy_round_trip` |
| SRS_Bridge_00006 | 接收：`Bridge_Receive` 把传输送来的字节放入接收环（可一次一帧、也可逐字节），从环头解析；`Bridge_MainFunction` 轮询读回调直到无数据 | `bridge_receive_shapes`、`bridge_polled_transport` |
| SRS_Bridge_00007 | 校验：版本、标志位、负载长度不合法或 CRC32 不符的帧计入 `FramesCorrupted`，解析器从该帧起点之后一个字节继续寻找，紧随其后的合法帧仍被接收 | `bridge_resync` |
| SRS_Bridge_00008 | 分发：校验通过的帧按路由表分发——MCU 提供的通道交给链路绑定（代理收到应答），本 SoC 提供的通道交给本地绑定（骨架收到请求）；不在路由表中的帧计入 `FramesRejected` 且不交付 | `bridge_proxy_round_trip`、`bridge_request_to_skeleton`、`bridge_unrouted_channel` |
| SRS_Bridge_00009 | 序号：接收方记录期望的下一个序号，序号不连续的帧计入 `FramesOutOfSequence` 但照常交付；序号在 0xFFFF 回绕 | `bridge_receive_shapes` |
| SRS_Bridge_00010 | E2E：`Bridge_SetProtection` 安装或移除一对保护/校验钩子（成对，否则 `CORE_E_INVALID_ARG`）；发送时钩子把尾部追加到负载之后并置 E2E 标志，钩子失败返回 `CORE_E_STATE_VIOLATION`；接收时校验失败的帧计入 `FramesUnprotected` 且不交付 | `bridge_protection` |
| SRS_Bridge_00011 | 统计与异常：`Bridge_GetStatistics` 返回已发、已收、损坏、乱序、溢出字节、被拒通道、保护失败七类计数；接收环放不下的字节计入 `BytesOverflown`、丢弃环内内容并返回 `CORE_E_RESOURCE_UNAVAILABLE`，之后的合法帧照常接收 | `bridge_overflow`、`bridge_development_errors` |
| SRS_Dds_00001 | 绑定：`Dds` 是 `Sm` 的第二个绑定，用 RTPS 2.3 over UDP 与配置里列出的对端参与者交换样例；样例负载是 `Sm` 序列化后的整条 SOME/IP 报文，对 `Dds` 不透明；一个参与者可有多个绑定，每个绑定经一个写者发送（`Dds_BindingInit`），读者用 `Dds_ForwardToBinding` 把样例交给绑定 | `dds_request_and_response_through_sm` |
| SRS_Dds_00002 | 线上格式：数据报为 20 字节 RTPS 头（`"RTPS"`、版本 2/3、厂商 id、GUID 前缀）加若干子消息（4 字节头：种类、标志、长度）；只写大端；DATA 内联 20 字节后为负载，HEARTBEAT 体 28、ACKNACK 体 28、GAP 体 32 字节；序号从 1 起，写者每写一条加一 | `dds_data_datagram_is_well_formed` |
| SRS_Dds_00003 | 配置与生命周期：`Dds_Init` 校验配置（写者和读者数量不超上限、实体 kind 为 0x03/0x04、写回调非空、读者监听器非空、心跳周期非 0），不合法返回 `CORE_E_INVALID_ARG`；`Dds_DeInit` 后各服务返回 `CORE_E_NOT_INITIALIZED` | `dds_init_rejects_broken_configuration`、`dds_development_errors` |
| SRS_Dds_00004 | 写：`Dds_Write` 的写者必须存在（否则 `CORE_E_NOT_FOUND`），负载 1..`DDS_PAYLOAD_MAX` 字节（否则 `CORE_E_OUT_OF_RANGE`）；向该写者的每个对端定位器发一个 DATA；可靠或 `TRANSIENT_LOCAL` 写者把样例存入历史环；写回调拒绝返回 `CORE_E_COMMUNICATION_ERROR` | `dds_data_datagram_is_well_formed`、`dds_development_errors` |
| SRS_Dds_00005 | 可靠读者的顺序：序号等于期望值即交付并加一；小于期望值计重复不交付；大于期望值即缺口——丢弃并计缺口，向写者发 ACKNACK 索取 `[expected..sn]`；不做乱序缓存 | `dds_in_order_delivery_and_duplicates`、`dds_gap_is_requested_and_retransmitted` |
| SRS_Dds_00006 | 重传：写者收到 ACKNACK 按位图从历史重传对应序号到 ACKNACK 来源定位器，每条计一次重传；历史中没有的序号不重传 | `dds_gap_is_requested_and_retransmitted` |
| SRS_Dds_00007 | 心跳：可靠写者每 `HeartbeatTicks` 次 `Dds_MainFunction` 发 HEARTBEAT（历史非空时）；读者收到后把期望值推进到 first（不低于）、对 `[expected..last]` 发 ACKNACK，并把该写者视为活着 | `dds_heartbeat_reports_missing_samples` |
| SRS_Dds_00008 | GAP 与尽力而为：读者收到 GAP 把期望值推进到 gapStart；`BEST_EFFORT` 读者收到什么交付什么，不发 ACKNACK | `dds_gap_submessage_advances_the_expected_sequence`、`dds_best_effort_reader_delivers_what_arrives` |
| SRS_Dds_00009 | 截止期与统计：读者的 `DeadlineTicks` 非 0 时，连续这么多滴答没有该写者的 DATA 或 HEARTBEAT 即上报 `DDS_DEADLINE_MISSED`；`Dds_GetWriterStats`/`Dds_GetReaderStats` 返回已发、重传、已收、已交付、重复、缺口计数 | `dds_deadline_missed_is_reported`、`dds_in_order_delivery_and_duplicates` |
| SRS_Dds_00010 | 传输与容错：传输是写回调和可空的轮询读回调；`Dds_Receive` 拒绝非 RTPS、小端、长度不符或对端未配置的数据报并计入 `Rejected`，其余子消息继续解析；`Dds_MainFunction` 轮询传输、发心跳、监控截止期；`ports/host/Dds_Udp.c` 为主机参考传输 | `dds_polled_transport_feeds_both_sides`、`dds_udp_transport_carries_a_datagram` |
| SRS_Gw_00001 | 路由表：静态路由表为（来源绑定、服务号）到目标绑定的映射；一张表最多 `GW_ROUTE_MAX` 条 | `gw_route` |
| SRS_Gw_00002 | 生命周期：`Gw_Init` 校验路由表（两条不同绑定、服务号非 0、同一来源绑定上同一服务只出现一次、数量 1..`GW_ROUTE_MAX`），对每个来源绑定安装钩子；不合法的配置返回 CORE_E_STATE_VIOLATION 且不动任何钩子；`Gw_DeInit` 移除钩子 | `gw_route` |
| SRS_Gw_00003 | 转发：钩子按报文的服务号查路由表，命中则把整条报文经目标绑定原样转发，不解释负载；请求、应答和事件通知同样处理；没有路由返回 CORE_E_NOT_FOUND，目标绑定拒绝返回其错误 | `gw_request` |
| SRS_Gw_00004 | 统计：按路由计数转发成功的报文，另计无路由和转发失败的报文；`Gw_GetForwardedCount` 读单条路由的计数 | `gw_route`、`gw_request` |
