# MISRA C:2012 偏离登记

目标为零偏离。确需偏离的，按下表登记：规则号、位置、理由和补偿措施。没有登记的偏离按缺陷处理。

| 规则 | 位置 | 理由 | 补偿措施 |
| --- | --- | --- | --- |
| DIR 4.12 | `src/osal/posix/Osal_Posix.c` 全文件 | POSIX 接口（pthread、clock_gettime、nanosleep）是 C 标准之外的库，MISRA 不允许使用 | 封装在 Osal 的移植文件内；栈内其他代码只调用 Osal 接口。CI 用 `-Werror` 编译，返回值全部检查 |
| DIR 4.9 | `src/osal/posix/Osal_Posix.c`：`pthread_setname_np` 的返回值 | 线程名只是辅助信息，设置失败不影响功能 | 显式 `(void)` 丢弃并注明 |
