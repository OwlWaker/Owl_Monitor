#pragma once

// OwlMonitor 的应用层公开入口：基础值类型、窗口、渲染前端与任务管理器。
// 纯 C++ 调用方只需要这一个头；内部实现细节在 owl_monitor_internal.hpp 里。
// Public entry header: value types, window, render front end and the task manager.
// Implementation-only headers are collected by owl_monitor_internal.hpp.
#include "core.hpp"
#include "platform.hpp"
#include "renderer.hpp"
#include "task_manager.hpp"
