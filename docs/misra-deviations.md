# MISRA C:2012 偏离登记

目标为零偏离。确需偏离的，按下表登记：规则号、位置、理由和补偿措施。没有登记的偏离按缺陷处理。

| 规则 | 位置 | 理由 | 补偿措施 |
| --- | --- | --- | --- |
| DIR 4.12 | `src/osal/posix/Osal_Posix.c` 全文件 | POSIX 接口（pthread、clock_gettime、nanosleep）是 C 标准之外的库，MISRA 不允许使用 | 封装在 Osal 的移植文件内；栈内其他代码只调用 Osal 接口。CI 用 `-Werror` 编译，返回值全部检查 |
| DIR 4.9 | `src/osal/posix/Osal_Posix.c`：`pthread_setname_np` 的返回值 | 线程名只是辅助信息，设置失败不影响功能 | 显式 `(void)` 丢弃并注明 |
| Rule 21.6 | `src/service/Log.c`：`snprintf`、`vsnprintf` | 日志要格式化任意参数，C99 里只有 printf 族能做到；不用动态内存的替代方案要自己写一套格式化，维护成本高于收益 | 只用 `snprintf`/`vsnprintf` 并带缓冲长度，输出缓冲固定为 LOG_ENTRY_MAX_LENGTH；格式串全部是编译期字面量（参数由调用方给值，不给格式串）；CI 以 `-Wformat` 隐含检查 |
| Rule 1.2 | `src/osal/posix/Osal_Posix.c`：`__atomic_load_n`、`__atomic_store_n` | C99 没有原子类型；无锁队列需要获取/释放语义的原子读写 | 封装为 `Osal_AtomicLoad`、`Osal_AtomicStore` 两个函数，栈内其他代码不直接用内建；换编译器时只改这两个函数 |
| DIR 4.12 | `ports/host/Bridge_Udp.c` 全文件（开发主机上的 UDP 参考传输） | POSIX socket 接口是 C 标准之外的库；该文件只在主机联调和单元测试里链接，不进目标 | 封装为 Bridge 的写/读两个回调；返回值全部检查；CI 以 `-Werror` 编译 || DIR 4.12 | `ports/host/Dds_Udp.c` 全文件（开发主机上 DDS 绑定的 UDP 参考传输） | POSIX socket 接口是 C 标准之外的库；该文件只在主机联调和单元测试里链接，不进目标 | 封装为 Dds 的写/读两个回调；返回值全部检查；CI 以 `-Werror` 编译 |
