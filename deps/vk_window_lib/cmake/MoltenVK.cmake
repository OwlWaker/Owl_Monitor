# Reuse the parent project's MoltenVK configuration when it already declares the imported target.
if(TARGET MoltenVK::MoltenVK)
    return()
endif()

# Validation layers need the Vulkan loader to load the ICD; by default link MoltenVK directly.
if(VK_WINDOW_LIB_USE_VULKAN_LOADER)
    find_library(VK_WINDOW_LIB_VULKAN_LOADER_LIBRARY NAMES vulkan HINTS /opt/homebrew/lib /usr/local/lib REQUIRED)
    add_library(MoltenVK::MoltenVK UNKNOWN IMPORTED)
    set_target_properties(MoltenVK::MoltenVK PROPERTIES IMPORTED_LOCATION "${VK_WINDOW_LIB_VULKAN_LOADER_LIBRARY}")
    return()
endif()

# Read the MoltenVK cache path already configured in an existing build directory.
if(MOLTENVK_LIBRARY AND NOT VK_WINDOW_LIB_MOLTENVK_LIBRARY)
    set(VK_WINDOW_LIB_MOLTENVK_LIBRARY "${MOLTENVK_LIBRARY}")
endif()
find_library(VK_WINDOW_LIB_MOLTENVK_LIBRARY NAMES MoltenVK HINTS /opt/homebrew/lib /usr/local/lib REQUIRED)
add_library(MoltenVK::MoltenVK UNKNOWN IMPORTED)
set_target_properties(MoltenVK::MoltenVK PROPERTIES IMPORTED_LOCATION "${VK_WINDOW_LIB_MOLTENVK_LIBRARY}")
