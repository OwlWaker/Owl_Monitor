#pragma once

#include <functional>
#include <string>

// 用指定路径的 iTerm.app 新建窗口并执行命令（实现在 iterm_runner.cpp）。
//
// 异步接口：本函数立即返回，实际的启动交给子进程（/usr/bin/osascript）完成，
// 结果再通过 on_done 回调一次（在后台线程上调用，回调里只应写线程安全的状态）：
//   - 成功：on_done(std::string())，error 为空
//   - 失败：on_done(错误信息)，例如用户拒绝了「自动化」授权（-1743）
// 首次使用会由 macOS 弹出「自动化」授权对话框（本应用控制 iTerm）。
//
// 之所以不在主线程同步执行 AppleScript：首次点击要等授权弹窗与 iTerm 冷启动，
// 同步调用会阻塞主循环——界面卡住、看不到任何反馈，看起来就像「点了没反应」。
// 放到子进程后主循环始终流畅，失败原因（osascript 的 stderr）也能回传到界面。
// Runs asynchronously so the UI never blocks on the Automation prompt or iTerm's
// first launch; the child's stderr becomes the error message shown in the UI.
//
// 本头文件刻意不包含项目自己的类型，只依赖标准库。
// Kept free of project types.
void platform_run_command_in_iterm(const std::string& app_path, const std::string& command,
                                   std::function<void(std::string error)> on_done);
