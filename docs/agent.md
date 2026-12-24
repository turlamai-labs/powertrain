# Agent 约定

本仓的使用者一半是工程师，一半是替他们干活的 agent。下面是 agent 读写本仓时的约定，也是评审新代码时检查"agent 是否友好"的清单。

## 读

- 先读 `AGENTS.md`，再按里面的真源读 `docs/`。模块的职责、状态和参数都在头文件的注释里，不用翻实现。
- 每个文件头有 `@module`、`@srs`，`docs/requirements.md` 是需求到测试的表。agent 找"某个需求有没有实现"时，从需求表出发，用 `@srs` 定位文件。
- 状态机的所有状态在 `<Module>_Types.h` 里一一列出并有一行说明；没有隐藏在标志位里的状态。

## 写

- 新增模块按 `docs/architecture.md` 的分层放目录；文件头、函数注释、命名按 `docs/coding-standard.md`，`racket tools/check-headers.rkt .` 零问题才算写完。
- 新增模块必须同时补：`docs/requirements.md` 的需求条目、`test/test_<module>.c` 的测试、`CHANGELOG.md` 的条目。
- 配置参数、状态值等由 `machining` 生成的宏不在 `src/` 里手写；需要样板时放 `test/config/`。
- 遇到公开标准没有说清的边界情况，在代码注释里写明选择的依据，不要写"参考某实现"。

## 验证

```bash
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
racket tools/check-headers.rkt .
```

测试输出是纯文本，每个测试套件一行 `OK` 或 `FAIL`，失败行带文件和行号；agent 按这两类行判断，不解析其他输出。

## 配置与接口代码（machining）

配置工具 `machining`（Racket，待建）与 `casting` 同一套做法：操作表（check、generate、explain）同时供 CLI 和 MCP 使用，所有输出是 JSON，错误带位置和最近的合法名。本仓对它的约束：

- 配置文件是数据，不执行；服务接口定义和进程清单与模块配置放在同一份文件里。
- 生成的 `<Module>_Cfg.h`、`<Module>_Cfg.c`、proxy、skeleton 都像手写代码一样可读，数组按配置顺序，每个值带字段名注释。
- 宏名、结构体成员顺序必须与本仓各模块头文件一致；两边改同一参数时在各自 CHANGELOG 登记版本对应关系。

## 跨仓

涉及两端的功能在 `chassis` 和本仓各开一个 issue 并互链；接口约定（DoIP 刷写、UDS 服务、Crypto 接口、IdsM 事件格式）以 `docs/architecture.md` 的"信息安全"和"与 chassis 的分工"两节为准，改了就在两仓同步更新。
