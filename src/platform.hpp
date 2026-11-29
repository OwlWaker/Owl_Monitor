#pragma once

#include <string>

#include <vk_window_lib/application.hpp>

namespace platform
{

vk_window_lib::Texture LoadAppIcon(vk_window_lib::Window& window, int pid);
std::string ReadClipboardUtf8();
void OpenUrl(const char* url);

void ConfirmSheet(void* native_window, const char* title, const char* message, const char* ok_label, const char* cancel_label,
                  void (*on_done)(int choice, void* user), void* user);

}
