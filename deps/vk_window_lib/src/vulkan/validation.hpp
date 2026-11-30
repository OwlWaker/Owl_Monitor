#pragma once

#include <cstdint>

namespace vk_window_lib
{
/** @brief Returns the number of errors reported by the validation layers in this process; always zero when validation is disabled. */
std::uint64_t GetValidationErrorCount() noexcept;
}
