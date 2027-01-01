# Snapdragon 205, Cortex-A7, 512 MiB. Pass -DPORT=WPE before -C for the web options.
include("${CMAKE_CURRENT_LIST_DIR}/arm32.cmake")
# Let the toolchain combine these with its target, sysroot and hardening flags.
set(MSM8905_CPU_FLAGS "-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -mthumb" CACHE STRING "MSM8905 hard-float target")
set(USE_CAPSTONE OFF CACHE BOOL "Omit the JSC disassembler")
if (PORT STREQUAL "WPE")
    include("${CMAKE_CURRENT_LIST_DIR}/small.cmake")
    # Software rendering first. Keep hardware acceleration opt-in until tested.
    foreach(feature ENABLE_WEBGL ENABLE_WEBGPU ENABLE_WEBXR ENABLE_MODEL_ELEMENT
            USE_ANGLE_EGL USE_VULKAN USE_GSTREAMER ENABLE_VIDEO ENABLE_WEB_AUDIO)
        set(${feature} OFF CACHE BOOL "")
    endforeach()
endif()
