// process_control.cpp - 进程控制（仿 visual_ui 的一职责一文件）

#include "system.hpp"

#include <errno.h>
#include <signal.h>
#include <unistd.h>

// 进程控制实现：kill(2) 足够，不需要 libproc。
// Process control via kill(2).


namespace sys
{

// 请求终止进程（kill 系统调用）。返回 0 成功；失败返回 -1 并写入 out_errno。
// Request to terminate a process via kill(). Returns 0 on success, -1 on failure.
int TerminateProcess(int pid, int sig, int* out_errno)
{
    if (kill((pid_t)pid, sig) == 0)
        return 0;
    if (out_errno)
        *out_errno = errno;
    return -1;
}

// 探测进程是否仍存活：kill(pid, 0) 不发信号，只检查存在性与权限。
// Probe liveness without sending a signal: kill(pid, 0) only checks existence.
bool ProcessExists(int pid)
{
    return kill((pid_t)pid, 0) == 0;
}

} // namespace sys
