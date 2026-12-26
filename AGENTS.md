# Powertrain agent contract

公开仓库，Apache-2.0 许可。车规 SoC 基础软件栈（C，运行管理、面向服务通信、SOME/IP、存储、诊断、更新、信息安全），`chassis`（CP 端）的配套库。版权人 Ren Ji (ren.ji)。

## 必读真源

- 编码与注释规范：`docs/coding-standard.md`。每次写代码前读一遍，尤其是文件头、函数注释、命名三章。
- 分层与目录：`docs/architecture.md`。新模块先确定它属于哪一层。
- 阶段与顺序：`docs/roadmap.md`。
- 需求条目：`docs/requirements.md`，代码里的 `@srs` 必须能在这里找到。
- 与 CP 端的分工和联动：`docs/architecture.md` 的"产品线与仓库划分"一节，以及两仓的 issue 互链。
- 配套配置工具：`turlamai-labs/machining`（Racket，待建），生成 `<Module>_Cfg.h`、`<Module>_Cfg.c` 和服务接口代码。
- 后端：`turlamai-labs/dispatch`（Racket，待建）——OTA 活动编排、远程诊断会话、软件包分发。车端 `Ota`、`Connectivity`、`Sovd` 的接口约定以 `docs/architecture.md` 的"SOVD、远程诊断与 OTA 的完整链路"为准。

## 硬性规则

- 所有模块只依据公开标准（ISO、SAE、AUTOSAR 规范、RFC）重新实现。版权人自己早期接触过的任何源码（前雇主的 AP 中间件、ETAS、Vector、芯片厂商 SDK、开源实现）都只做行为对照：遇到边界情况时看它们怎么处理，取最合理的做法，然后按本仓的设计和规范写出新的实现。不复制、不改写、不"照着重写"。
- 可读性是硬指标，与正确性同级。状态机用显式枚举加一张 `switch`；每个状态在头文件里有一行说明。
- 仓库里不出现任何公司的项目名、客户名、内部文档编号和真实的通信矩阵。
- 注释只用英文；代码文件只含 ASCII 字符。
- 静态分配：栈内不调用 `malloc`，对象由调用方持有。例外须在 `docs/architecture.md` 登记并说明理由。
- 不提交二进制文件（`.a`、`.so`、可执行文件、固件镜像）。
- 开发走分支和 PR，CI 通过后合并到 `main`。

## 验证底线

```bash
cmake -S . -B build && cmake --build build && ctest --test-dir build
racket tools/check-headers.rkt .
```

两项都通过才算完成。新增模块必须同时带上单元测试。

## 常用命令

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/test/powertrain_test
racket tools/check-headers.rkt .
```

## 提交说明

英文，祈使句，首行不超过 72 个字符。主题前缀：模块名小写（`exec:`、`osal:`、`log:`、`someip:`、`ucm:`、`crypto:`……）；跨模块用 `core:`、`docs:`、`ci:`、`build:`。

## 跨仓协调

- 每个涉及两端的功能（安全启动、安全刷新、OTA、网关诊断、时间同步）在两仓各开一个 issue，正文互相引用；一端的设计定了，另一端的 issue 要更新依赖和接口约定。
- 与 `chassis` 的接口约定（DoIP 刷写、UDS 服务、CAN 报文）写进 `docs/architecture.md`，不散在 issue 里。
- 新增公共模块名前先看两仓的 roadmap，命名保持同一套隐喻。
