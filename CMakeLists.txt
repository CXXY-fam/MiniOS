cmake_minimum_required(VERSION 3.16)
project(MiniOS LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Keep each member's identity local. Never overwrite an existing configuration.
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/common/MemberConfig.h")
    configure_file(common/MemberConfig.example.h
                   "${CMAKE_SOURCE_DIR}/common/MemberConfig.h" COPYONLY)
endif()

# The supplied acceptance scripts look for MiniOS.exe beside MiniOS.dev.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}")
if(MINGW)
    # Bundled MinGW passes GBK literals through as bytes (no iconv).
    add_link_options(-static)
endif()

set(MINIOS_CORE
    common/KernelRuntime.cpp
    proc/PCB.cpp
    proc/ProcessManager.cpp
    mem/MemoryManager.cpp
    dev/DeviceManager.cpp
    disk/DiskManager.cpp
    kernel/WorkloadLoader.cpp
    kernel/Kernel.cpp
)
add_executable(MiniOS main.cpp ${MINIOS_CORE})

# Only the optional page-policy experiment accepts --page-policy.
add_executable(page_experiment EXCLUDE_FROM_ALL tests/page_experiment.cpp ${MINIOS_CORE})
target_include_directories(page_experiment PRIVATE "${CMAKE_SOURCE_DIR}")

add_executable(hw_probe_demo probe/hw_probe_demo.cpp)
add_executable(apic_probe probe/apic_probe.cpp)
