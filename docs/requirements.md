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
