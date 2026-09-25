// 用指定的 iTerm.app 执行命令：把 AppleScript 交给子进程 /usr/bin/osascript 跑，
// 主进程通过管道读取子进程的 stderr 并在分离线程里 waitpid 回收退出码。
//
// 为什么不直接在本进程用 NSAppleScript：
//   1) executeAndReturnError 是同步的，首次点击要等「自动化」授权弹窗和 iTerm 冷启动，
//      会阻塞主循环，界面看起来像卡死；
//   2) AppleScript / Apple Event 在非主线程上执行有不少坑（回执超时等），而子进程是
//      标准环境，行为稳定，失败时的 stderr 还能原样显示到界面上。
// Runs AppleScript in a child osascript process: the UI thread never blocks and the
// child's stderr becomes the error message shown in the settings card.
#include "platform/iterm_runner.hpp"

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <string>
#include <thread>

extern char** environ;

namespace {

// AppleScript 字符串字面量转义：先反斜杠，再双引号
// Escape for an AppleScript string literal: backslashes first, then quotes
std::string apple_script_escape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else out += c;
    }
    return out;
}

} // namespace

void platform_run_command_in_iterm(const std::string& app_path, const std::string& command,
                                   std::function<void(std::string)> on_done) {
    if (app_path.empty() || command.empty()) {
        if (on_done) on_done("empty iTerm path or command");
        return;
    }
    // iTerm2 的 AppleScript 动词；用完整路径 tell，多份 iTerm 副本之间不会混淆
    // Tell the app by full path so multiple iTerm copies don't get confused
    const std::string script =
        "tell application \"" + apple_script_escape(app_path) + "\" to "
        "create window with default profile command \"" + apple_script_escape(command) + "\"";

    // 子进程 stderr 接到管道，失败时把 osascript 的报错带回主进程
    int pipe_fds[2] = {-1, -1};
    if (pipe(pipe_fds) != 0) {
        if (on_done) on_done("pipe() failed");
        return;
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[0]);

    char* const argv[] = {
        const_cast<char*>("/usr/bin/osascript"),
        const_cast<char*>("-e"),
        const_cast<char*>(script.c_str()),
        nullptr,
    };
    pid_t pid = -1;
    const int spawn_error = posix_spawn(&pid, "/usr/bin/osascript", &actions, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipe_fds[1]);   // 父进程只保留读端，否则 read 等不到 EOF

    if (spawn_error != 0) {
        close(pipe_fds[0]);
        if (on_done) on_done("osascript 启动失败（错误码 " + std::to_string(spawn_error) + "）");
        return;
    }

    // 分离线程只做 read + waitpid（不涉及 AppleScript），主循环保持流畅
    // The detached thread only reads the pipe and reaps the child
    const int read_fd = pipe_fds[0];
    std::thread([pid, read_fd, done = std::move(on_done)]() {
        std::string error;
        char buffer[256];
        ssize_t n = 0;
        while ((n = read(read_fd, buffer, sizeof(buffer))) > 0) error.append(buffer, (size_t)n);
        close(read_fd);
        int status = 0;
        waitpid(pid, &status, 0);
        const bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (!done) return;
        if (ok) {
            done(std::string());
        } else {
            // 去掉 stderr 末尾换行；常见内容：execution error: 未获得授权… (-1743)
            while (!error.empty() && (error.back() == '\n' || error.back() == '\r')) error.pop_back();
            done(error.empty() ? "osascript 退出码 " + std::to_string(WEXITSTATUS(status)) : error);
        }
    }).detach();
}
