# Changelog

本文件记录版本级的变更，格式参照 Keep a Changelog。

## [Unreleased]

### Added

- 仓库基础：专有许可、编码与注释规范、注释规范自动检查、CI（gcc 和 clang 两种编译器编译并运行单元测试）。
- `Core_Error`：全模块共用的错误码和名称转换。
- `Osal`：线程、互斥、条件变量、单调时钟的抽象层和 POSIX 移植，对象由调用方静态分配。
- `Exec`：运行管理——机器状态（Startup、Running、Restart、Shutdown）、功能组状态机、配置生成的切换表、项目回调。
- `Log`：分级日志——六个等级、按模块过滤、单调时钟时间戳、项目提供的 sink，线程安全。
- 文档：架构（含与 `chassis` 的分工、信息安全的两半设计、SOVD 与 OTA 的完整链路、产品线划分）、路线（含信息安全、SOVD、更新与远程诊断阶段）、需求、agent 约定。
