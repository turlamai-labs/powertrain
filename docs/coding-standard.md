# 编码与注释规范

本规范是全仓强制要求，与 `chassis` 的规范保持同一套。`tools/check-headers.rkt` 在 CI 里检查其中能自动检查的部分；不能自动检查的部分在代码评审里把关。

## 1. 语言与标准

| 项 | 要求 |
| --- | --- |
| C 方言 | C99，不开编译器扩展 |
| 编码规则 | MISRA C:2012（含 Amendment 1、2、3），目标是零偏离；POSIX 和 RTOS 接口带来的偏离逐条登记 |
| 编译告警 | `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes -Wundef -Werror`，零告警 |
| 注释语言 | 只用英文，代码文件里不允许出现非 ASCII 字符 |

确需偏离 MISRA 的，登记到 `docs/misra-deviations.md`，写清规则号、位置、理由和补偿措施。没有登记的偏离按缺陷处理。

## 2. 署名与版权

- 版权人写法固定为 `Ren Ji (ren.ji)`，代码里的作者统一写 `ren.ji`。
- 每个源文件和头文件的文件头都带标准的版权行，一字不差：
  `@copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.`
- 不改写、不移植、不"参考着重写"任何第三方或前雇主的源码。需要实现同类功能时，只依据公开标准（ISO、SAE、AUTOSAR 规范、RFC 等）重新实现。

## 3. 文件头

每个 `.c` 和 `.h` 的第一行起必须是 Doxygen 风格的块注释，字段顺序固定：

```c
/**
 * @file Exec.c
 * @module Exec
 * @brief Execution management: machine state and function group states.
 * @description
 *   多行说明：这个文件做什么、算法或设计上的关键点、依赖关系。
 *   只在 .c 文件里要求，头文件可省略。
 * @srs SRS_Exec_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
```

- `@module` 是模块名，与功能集群的命名一致（`Exec`、`Log`、`Sm`、`SomeIp`、`Ucm`、`Crypto`……）。
- `@srs` 是该文件实现的需求条目，需求清单在 `docs/requirements.md`；多条用逗号分隔。
- `@misra` 如实填写：有偏离时写 `Deviations: DIR 4.x (see docs/misra-deviations.md)`。
- 不写逐文件的修改历史表。修改历史以 git 记录为准，版本级的变更写 `CHANGELOG.md`。

## 4. 函数注释

对外函数（头文件里的声明）必须带完整注释；`.c` 里的实现不重复。内部函数（`static`）在定义前带同样格式的注释。字段：

```c
/**
 * @brief 一句话说明做什么。
 * @details 可选：算法、边界条件、为什么这样做。
 * @param[in] dataPtr 说明。范围、是否允许为空。
 * @param[in] length 说明。范围。
 * @param[out] errorPtr 说明。
 * @return 返回值含义和范围。
 * @pre 调用前必须满足的条件。
 * @post 调用后的状态变化。
 * @reentrant Reentrant / Not reentrant（说明共享了什么状态）。
 * @isr Callable from interrupt context / Not callable from interrupt context。
 * @serviceId 0x01
 * @srs SRS_Exec_00002
 */
```

要求：

- 每个参数都有 `@param[in]`、`@param[out]` 或 `@param[in,out]`，并写明取值范围。
- 指针参数必须写明是否允许 `NULL`。检查器按参数名匹配注释，所以 `static` 函数的指针参数写成 `Type * name`（星号后留一个空格）。
- `@serviceId` 从 0x01 起在模块内连续编号，日志和诊断用它定位服务。
- `@reentrant` 和 `@isr` 必须如实。使用了静态数据的函数不能写 Reentrant。

## 5. 命名

| 对象 | 规则 | 示例 |
| --- | --- | --- |
| 对外函数 | `模块名_动词短语`，大驼峰 | `Exec_SetFunctionGroupState` |
| 内部函数 | `模块名_小写动词` | `Exec_runFgTransition` |
| 类型 | 大驼峰，以 `Type` 结尾 | `Exec_TransitionType` |
| 宏、配置项 | 全大写下划线，带模块前缀 | `EXEC_FG_PERCEPTION` |
| 变量、参数 | 小驼峰 | `functionGroup` |
| 文件 | 模块名，首字母大写 | `SomeIp.c`、`SomeIp.h` |

模块名与 AP 功能集群的惯用名保持一致，方便以后对照和替换。整型直接用 `<stdint.h>` 的 `uint8_t`、`uint32_t` 等；布尔用 `uint8_t` 的 0 和 1，不引入 `bool`。

## 6. 代码格式

- 缩进 4 个空格，不用 Tab。
- 大括号独占一行（Allman 风格）。
- 一行一条语句；`if`、`for`、`while` 必须带大括号。
- 无符号常量带 `U` 后缀（`0xFFU`），32 位常量带 `UL`。
- 不用魔数：常量必须是具名宏或 `const` 变量。
- 不用递归，不用动态内存（`malloc` 等），不用 `goto`（单点出口的清理流程除外，须登记偏离）。
- 窄化转换必须显式强制转换。
- 线程间共享的变量加 `volatile` 或用互斥保护。
- `switch` 必须有 `default`，每个 `case` 以 `break` 结束。

## 7. 防御与错误报告

- 对外函数入口检查指针和参数范围。
- 所有函数返回 `Core_ErrorType`；失败原因通过返回值区分，详细原因写日志（`Log` 模块），不设全局错误记录。
- 未初始化时调用任何服务返回 `CORE_E_NOT_INITIALIZED`。

## 8. 配置与核心代码分离

- `src/` 下是核心代码，预编译，不随项目修改。
- 每个模块的可配置项在 `include/<Module>_Cfg.h` 和 `src/config/<Module>_Cfg.c` 里（由配置工具 `machining` 生成，放到项目的配置目录），禁止手工修改。核心代码通过 `#include "<Module>_Cfg.h"` 读取。
- 核心代码只能通过配置宏和配置结构体读取项目参数，不能出现项目相关的常量。

## 9. 自动检查

```bash
racket tools/check-headers.rkt .
```

检查内容：文件头字段齐全、`@file` 与文件名一致、版权和作者行的写法、源文件有 `@description`、每个 `static` 函数有 `@brief` 和逐参数的 `@param`、文件只含 ASCII 字符。
