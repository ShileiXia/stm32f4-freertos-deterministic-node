set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

if(WIN32)
    set(TOOLCHAIN_SUFFIX ".exe")
else()
    set(TOOLCHAIN_SUFFIX "")
endif()

if(DEFINED ARM_TOOLCHAIN_BIN AND EXISTS "${ARM_TOOLCHAIN_BIN}")
    set(_ARM_BIN "${ARM_TOOLCHAIN_BIN}")
elseif(DEFINED ENV{ARM_TOOLCHAIN_BIN} AND EXISTS "$ENV{ARM_TOOLCHAIN_BIN}")
    set(_ARM_BIN "$ENV{ARM_TOOLCHAIN_BIN}")
endif()

if(DEFINED _ARM_BIN)
    set(CMAKE_C_COMPILER   "${_ARM_BIN}/arm-none-eabi-gcc${TOOLCHAIN_SUFFIX}")
    set(CMAKE_ASM_COMPILER "${_ARM_BIN}/arm-none-eabi-gcc${TOOLCHAIN_SUFFIX}")
    set(CMAKE_SIZE         "${_ARM_BIN}/arm-none-eabi-size${TOOLCHAIN_SUFFIX}")
    set(CMAKE_NM           "${_ARM_BIN}/arm-none-eabi-nm${TOOLCHAIN_SUFFIX}")
    set(CMAKE_OBJCOPY      "${_ARM_BIN}/arm-none-eabi-objcopy${TOOLCHAIN_SUFFIX}")
else()
    find_program(CMAKE_C_COMPILER   "arm-none-eabi-gcc${TOOLCHAIN_SUFFIX}" REQUIRED)
    find_program(CMAKE_ASM_COMPILER "arm-none-eabi-gcc${TOOLCHAIN_SUFFIX}" REQUIRED)
    find_program(CMAKE_SIZE         "arm-none-eabi-size${TOOLCHAIN_SUFFIX}")
    find_program(CMAKE_NM           "arm-none-eabi-nm${TOOLCHAIN_SUFFIX}")
    find_program(CMAKE_OBJCOPY      "arm-none-eabi-objcopy${TOOLCHAIN_SUFFIX}")
endif()

set(CMAKE_C_FLAGS_INIT
    "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections"
)
set(CMAKE_ASM_FLAGS_INIT "${CMAKE_C_FLAGS_INIT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
