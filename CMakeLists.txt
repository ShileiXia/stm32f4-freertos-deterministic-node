cmake_minimum_required(VERSION 3.18)
project(stm32f4_freertos_deterministic_node LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(BUILD_FIRMWARE "Build ARM Cortex-M4F STM32F407 + static FreeRTOS firmware" OFF)
option(ENABLE_SANITIZERS "Enable ASan and UBSan on host test builds" ON)

set(STRICT_C_WARNINGS -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wsign-conversion)

# Platform-independent deterministic C11 core library (zero dynamic allocation).
add_library(det_core STATIC
    core/src/crc32.c
    core/src/nvm_pingpong.c
    core/src/fault_blackbox.c
    core/src/can_protocol.c
    core/src/rt_monitor.c
    core/src/wdg_supervisor.c
)
target_include_directories(det_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core/include)
target_compile_options(det_core PRIVATE ${STRICT_C_WARNINGS})

if(NOT BUILD_FIRMWARE)
    enable_testing()
    set(HOST_SAN_FLAGS "")
    if(ENABLE_SANITIZERS AND (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang"))
        set(HOST_SAN_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_compile_options(det_core PRIVATE ${HOST_SAN_FLAGS})
    endif()

    set(HOST_TESTS
        test_nvm_powerloss
        test_fault_blackbox
        test_can_backpressure
        test_rt_monitor_and_wdg
    )
    foreach(t ${HOST_TESTS})
        add_executable(${t} tests/${t}.c)
        target_link_libraries(${t} PRIVATE det_core)
        target_compile_options(${t} PRIVATE ${STRICT_C_WARNINGS} ${HOST_SAN_FLAGS})
        if(HOST_SAN_FLAGS)
            target_link_options(${t} PRIVATE ${HOST_SAN_FLAGS})
        endif()
        add_test(NAME ${t} COMMAND ${t})
    endforeach()
else()
    if(DEFINED FREERTOS_KERNEL_DIR AND EXISTS "${FREERTOS_KERNEL_DIR}/tasks.c")
        set(FREERTOS_SRC_DIR "${FREERTOS_KERNEL_DIR}")
        message(STATUS "Using local FreeRTOS-Kernel from ${FREERTOS_SRC_DIR}")
    else()
        # Fetch and extract archive via native CMake file() commands (CMake 3.18–4.x,
        # zero CMP0169 deprecation warnings) without running upstream CMakeLists.txt
        # so strictly the 6 static core files (zero heap_*.c) are compiled.
        set(FREERTOS_DEPS_DIR "${CMAKE_CURRENT_BINARY_DIR}/_deps/freertos_kernel")
        set(FREERTOS_ARCHIVE "${CMAKE_CURRENT_BINARY_DIR}/_deps/FreeRTOS-Kernel-V11.1.0.tar.gz")
        file(GLOB _freertos_tasks_list "${FREERTOS_DEPS_DIR}/*/tasks.c")
        if(NOT _freertos_tasks_list)
            file(MAKE_DIRECTORY "${FREERTOS_DEPS_DIR}")
            if(NOT EXISTS "${FREERTOS_ARCHIVE}")
                file(DOWNLOAD
                    "https://github.com/FreeRTOS/FreeRTOS-Kernel/archive/refs/tags/V11.1.0.tar.gz"
                    "${FREERTOS_ARCHIVE}"
                    STATUS _dl_status
                    TLS_VERIFY ON
                )
                list(GET _dl_status 0 _dl_code)
                if(NOT _dl_code EQUAL 0)
                    list(GET _dl_status 1 _dl_msg)
                    file(REMOVE "${FREERTOS_ARCHIVE}")
                    message(FATAL_ERROR "Failed to download FreeRTOS-Kernel V11.1.0: ${_dl_msg}")
                endif()
            endif()
            file(ARCHIVE_EXTRACT INPUT "${FREERTOS_ARCHIVE}" DESTINATION "${FREERTOS_DEPS_DIR}")
            file(GLOB _freertos_tasks_list "${FREERTOS_DEPS_DIR}/*/tasks.c")
            if(NOT _freertos_tasks_list)
                message(FATAL_ERROR "Extracted FreeRTOS-Kernel archive does not contain tasks.c under ${FREERTOS_DEPS_DIR}")
            endif()
        endif()
        list(GET _freertos_tasks_list 0 _freertos_tasks_c)
        get_filename_component(FREERTOS_SRC_DIR "${_freertos_tasks_c}" DIRECTORY)
    endif()

    # Compile only the 6 required FreeRTOS static core files (NO heap_*.c).
    add_library(freertos_kernel STATIC
        ${FREERTOS_SRC_DIR}/tasks.c
        ${FREERTOS_SRC_DIR}/queue.c
        ${FREERTOS_SRC_DIR}/list.c
        ${FREERTOS_SRC_DIR}/timers.c
        ${FREERTOS_SRC_DIR}/event_groups.c
        ${FREERTOS_SRC_DIR}/portable/GCC/ARM_CM4F/port.c
    )
    target_include_directories(freertos_kernel PUBLIC
        ${FREERTOS_SRC_DIR}/include
        ${FREERTOS_SRC_DIR}/portable/GCC/ARM_CM4F
        ${CMAKE_CURRENT_SOURCE_DIR}/firmware/config
    )
    # Third-party FreeRTOS uses GNU extensions; keep warnings visible without -Werror/-Wpedantic.
    target_compile_options(freertos_kernel PRIVATE -std=gnu11 -Wall -Wno-unused-parameter)

    set(FW_NAME stm32f407_deterministic_node)
    add_executable(${FW_NAME}.elf
        firmware/bsp/startup_stm32f407.c
        firmware/bsp/bsp_dwt.c
        firmware/bsp/bsp_iwdg.c
        firmware/bsp/bsp_can.c
        firmware/bsp/no_heap_guard.c
        firmware/app/app_tasks.c
        firmware/app/main.c
    )
    target_include_directories(${FW_NAME}.elf PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/firmware/bsp
        ${CMAKE_CURRENT_SOURCE_DIR}/firmware/app
        ${CMAKE_CURRENT_SOURCE_DIR}/firmware/config
    )
    target_link_libraries(${FW_NAME}.elf PRIVATE det_core freertos_kernel)
    target_compile_options(${FW_NAME}.elf PRIVATE ${STRICT_C_WARNINGS})

    set(LD_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/firmware/linker/STM32F407VG.ld")
    set_target_properties(${FW_NAME}.elf PROPERTIES
        LINK_DEPENDS "${LD_SCRIPT}"
    )
    target_link_options(${FW_NAME}.elf PRIVATE
        -T${LD_SCRIPT}
        -nostartfiles
        --specs=nano.specs
        -Wl,--gc-sections
        -Wl,--print-memory-usage
        -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${FW_NAME}.map
        -Wl,--wrap=malloc
        -Wl,--wrap=calloc
        -Wl,--wrap=realloc
        -Wl,--wrap=free
        -Wl,--wrap=_malloc_r
        -Wl,--wrap=_calloc_r
        -Wl,--wrap=_realloc_r
        -Wl,--wrap=_free_r
    )
endif()
