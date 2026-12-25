# 路线

按"先能在 SoC 上跑通一条链路，再补齐功能集群，最后把安全、更新和量产打磨做完"的顺序推进。每一阶段都有可以上台架验证的结果。信息安全功能（安全启动、安全刷新、SecOC）与 `chassis` 同步推进，两仓的 issue 互链。

## 阶段 0：仓库与规范（已完成）

- 仓库、许可文本、编码与注释规范、自动检查、CI。
- `Core`：错误码。`Osal`：线程、互斥、条件变量、时钟（POSIX 移植）。
- `Exec`：机器状态和功能组状态机，项目通过回调启动/停止进程。

## 阶段 1：运行与通信闭环（当前）

目标：SoC 上两个进程通过 SOME/IP 完成一次方法调用和一次事件订阅。

1. `Log`：分级日志，stdout 和文件输出，线程安全。
2. `Ipc`：共享内存加无锁队列，本机进程间的消息通道。
3. `SomeIp`：报文头、序列化/反序列化（所有基础类型、可选、数组、结构体、可变长）。
4. `Sm`：服务实例的生命周期（offer/find、subscribe/notify）、代理和骨架的运行时。
5. `SomeIpSd`：服务发现（offer、find、subscribe、subscribeAck、StopSubscribeOffering）。
6. `machining` 起步：读服务接口定义和进程清单，生成 proxy、skeleton 和 `<Module>_Cfg`。

验证：主机上两个进程通过 SOME/IP 对通；AM261x Linux 核上同样的示例。

## 阶段 2：服务与基础功能

1. `Persistency`：键值存储，掉电安全。
2. `Phm`：进程健康监控和故障反应；`Exec` 增加按功能组监督进程。确定性执行 `ExecDet` 已完成（#66）：周期激活落在时间栅格上，确定性时间戳、随机数与工作线程池，M-of-N 同步主机对齐 AP 的 DeterministicClient。
3. `TimeSync`：gPTP 时间基，给应用一个统一时钟（实现依赖 linuxptp 或芯片 SDK）。
4. `Net`：套接字抽象、多路复用；`TcpIp` 不重做，直接用 lwIP 或 BSD 套接字。
5. `Dm`：SoC 侧 UDS over DoIP（会话、安全访问、读 DID、例程），并把指向 MCU 的诊断转发到 chassis 的 `Dcm` 客户端。
6. `Sovd`：ISO 17978 车辆侧服务——REST/JSON over HTTPS 与 WebSocket，资源覆盖车辆、应用、故障、数据、配置、日志、更新；对 MCU 的请求经 `Dm` 转发。
7. `E2E`：SOME/IP 报文的端到端保护（Profile 1、2、7）。
8. `Bridge`：与 chassis `Bridge` 成对的 MCU–SoC 片间链路（#54）——统一信封（起点、版本、通道、长度、序号、时间戳、CRC32 IEEE 802.3）、静态路由表、逐字节重同步、可选 E2E 钩子；链路是 MCU 服务的 Sm 绑定，MCU 的请求交给本地绑定；UDP 参考传输；两仓以同一条黄金帧验证。已完成：`include/Bridge.h`、`src/com/Bridge.c`、`ports/host/Bridge_Udp.c`、`test/test_bridge.c`（11 个用例）、SRS_Bridge_00001–00011。9. `Dds`：`Sm` 的 DDS 绑定（#55）——RTPS 2.3 over UDP 的最小子集：静态发现（对端 GUID 与定位器在配置里）、DATA/HEARTBEAT/ACKNACK/GAP、reliability/durability/deadline、可靠写者的历史重传；负载为序列化的 SOME/IP 报文；`Dds_BindingInit` + `Dds_ForwardToBinding` 接入 Sm；UDP 参考传输。已完成：`include/Dds.h`、`src/com/Dds.c`、`ports/host/Dds_Udp.c`、`test/test_dds.c`（12 个用例）、SRS_Dds_00001–00010。与 AP 完整互操作（动态发现、XTYPES）另立。10. `Gw`：`Sm` 各绑定之间的服务网关（#61）——Sm 增加可选的未路由钩子和 `Sm_BindingForward`，网关持静态路由表（来源绑定、服务号 → 目标绑定），把 DDS 参与者的请求转到 MCU 骨架所在的 `Bridge` 绑定，应答和事件原样返回；请求、应答和事件通知同样路由。已完成：`include/Gw.h`、`src/com/Gw.c`、`test/test_gw.c`（2 个用例组）、SRS_Gw_00001–00004、SRS_Sm_00012。

## 阶段 3：信息安全（与 chassis 同步）

1. `Crypto`：算法接口（AES-CMAC、AES-GCM、SHA-256/384、ECDSA/RSA 验签、随机数），引擎先用源码依赖的算法库，再接 SoC 安全模块。与 chassis 的 `Crypto` 接口同一份约定。
2. `KeyM`：密钥存储、生命周期、派生；与芯片安全模块的密钥槽对应。
3. `SecBoot`：校验 SoC 应用镜像的签名（清单、哈希、证书链），ABL 由项目移植；验证链从 Boot ROM 到应用。
4. 以太网 SecOC：SOME/IP 报文认证；网关转发时重新生成 MAC。
5. `Iam`：进程对服务的访问控制。
6. `IdsM`：本机入侵检测（异常请求、报文速率、服务滥用），与 chassis 的 `IdsM` 共用事件格式。

chassis 侧同步做：FBL 安全启动、UDS 0x29 身份认证、带签名/CMAC 的刷写、CAN/LIN SecOC、`Crypto` 接口。两仓的 issue 互相引用。

验证：台架上 SoC 和 MCU 的镜像都用开发证书签名，篡改镜像后拒绝启动；刷写用开发密钥完成一次签名下载。

## 阶段 4：更新

1. `Ucm`：软件包格式（清单、签名、分区镜像）、A/B 分区切换、更新状态机、失败回滚。
2. Ucm 经 chassis 的 `Dcm` 客户端刷写 MCU（DoIP 或 CAN），复用 chassis FBL 的安全刷写流程。
3. 更新过程的诊断服务（0x34 到 0x37 的转发、0x31 的例程）。
4. `Connectivity`：到后端的出站 TLS 通道（设备证书、重连、心跳）。
5. `Ota`：OTA 客户端——向 `dispatch` 登记设备和软件版本、检查任务、分块下载（断点续传）、上报进度和结果；下载完交给 Ucm。
6. 远程诊断：后端经 `Connectivity` 通道打开一条 SOVD 会话，车端 `Sovd` 把资源暴露给远端，会话记录在后端。

验证：整机 OTA——SoC 的应用分区和 MCU 的应用分区都由一个软件包更新，断电后能回滚；在开发机上跑一个 `dispatch` 实例，从 Web 控制台下发放任务到车端安装、进度回传全链路对通；远程诊断从后端读一次 DTC 并清码。

## 阶段 5：量产打磨

1. MISRA C:2012 零偏离，静态分析无未处置告警。
2. 单元测试覆盖率达标，整理测试记录。
3. 需求、设计、测试三者的追溯关系；ISO 26262 和 ISO 21434 的安全档案。
4. 安全手册、集成手册、Release 说明。
5. 与 `dispatch` 的联调记录：OTA 活动的分批灰度、失败回滚、远程诊断会话的权限和审计。
