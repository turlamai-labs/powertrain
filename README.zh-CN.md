# Powertrain

开源的车规 SoC 基础软件栈，C 实现：运行管理、面向服务通信（SOME/IP 与服务发现）、进程间通信、存储、日志、诊断、信息安全（密码算法、密钥管理、安全启动、SecOC）和软件更新（OTA）。按 Adaptive AUTOSAR 的功能集群和命名组织，可以逐模块替换商业 AP 中间件，不依赖 AUTOSAR 工具链。它是 `chassis`（同一 ECU 上 MCU 侧的 CP 形态的栈）的配套库。

**状态：阶段 0（Core、Osal、Exec 带主机单元测试，其余待做）。** 这里还没有任何可用于量产的东西。见 `docs/roadmap.md`。

本仓库按 Apache License 2.0 授权，见 `LICENSE`。可在该许可条款下使用、修改和分发本软件；软件不提供任何担保。

## 目录

| 路径 | 内容 |
| --- | --- |
| `include/` | 所有模块的对外头文件（`<Module>.h`、`<Module>_Types.h`） |
| `src/core/` | Core：全模块共用的错误码 |
| `src/osal/` | `Osal` 接口及移植（现在是 `posix`，`freertos` 待做） |
| `src/exec/` | `Exec`：机器状态和功能组状态 |
| `src/com/`、`src/service/`、`src/security/`、`src/update/`、`src/cloud/` | 通信、服务（含 SOVD）、信息安全、更新（含 OTA 客户端）、后端连接（待做） |
| `test/` | 主机单元测试；`test/config` 是 `machining` 输出的样板配置 |
| `tools/` | `check-headers.rkt`，注释规范检查器 |
| `docs/` | 编码规范、架构、需求、路线、agent 约定 |

## 架构

```
 应用（各项目自己写；服务的 proxy 和 skeleton 由工具生成）
 ───────────────────────────────────────────────────────────────
 Ucm（OTA）  Crypto  KeyM  SecBoot  Iam  IdsM
 Dm  Phm  Persistency  Log  TimeSync
 Sm  SomeIp  SomeIpSd  Ipc  Net
 Exec  Sched  ExecDet  Core  Osal
 ───────────────────────────────────────────────────────────────
 Linux / QNX（POSIX），AM261x 上的 FreeRTOS；lwIP 以源码依赖引入
```

依赖只能向下。`machining`（Racket，待建）读取一份带服务接口定义和进程清单的文本配置，生成每个模块的 `<Module>_Cfg.h`、`<Module>_Cfg.c` 和服务的 proxy、skeleton 代码。

## 编译与测试

需要：CMake 3.20 或更高、带 pthreads 的 C99 编译器、Racket（只用于注释检查器）。

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
racket tools/check-headers.rkt .
```

## 相关仓库

- `chassis`（开源，C）：MCU 侧的基础软件栈（CAN、LIN、以太网、诊断、NvM、引导加载程序）。两套栈共用信息安全和更新的设计，见 `docs/architecture.md`。
- `casting`（开源，Racket）：`chassis` 的配置工具；`machining` 是本栈对应的工具。
