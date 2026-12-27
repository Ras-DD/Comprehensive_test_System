cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME Comprehensive_test_System)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# ---------------------------------------------------------------------------
# 优化等级覆盖（体积优化 A1）
#
# CubeMX 生成的 cmake/gcc-arm-none-eabi.cmake 把 Debug 固定成 "-O0 -g3"，
# 而 -O0 会把每个局部变量都压到栈上、每次访问都重新加载，实测同一份源码
# Flash 从 64320 B 降到 47592 B（98.20% -> 72.62%），RAM 基本不变。
# 那个文件每次 "GENERATE CODE" 都会被重写，所以覆盖只能放在这里
# （本文件 CubeMX 只生成一次，之后不再覆盖）。
# ---------------------------------------------------------------------------
string(REPLACE "-O0" "-Og" CMAKE_C_FLAGS_DEBUG   "${CMAKE_C_FLAGS_DEBUG}")
string(REPLACE "-O0" "-Og" CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE}")

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME}
        Core/App/Src/User_Key.c
        Core/App/Inc/User_Key.h
        Core/App/Src/User_LED.c
        Core/App/Inc/User_LED.h
        Core/App/Src/User_PWM.c
        Core/App/Inc/User_PWM.h
        Core/App/Src/Menu.c
        Core/App/Inc/Menu.h
        Core/App/Src/User_OLED.c
        Core/App/Inc/User_OLED.h
        Core/App/Inc/font.h
        Core/App/Src/font.c
        Core/App/Inc/Menu_Motor.h
        Core/App/Src/Menu_Motor.c
        Core/App/Inc/Menu_OLED.h
        Core/App/Src/Menu_OLED.c
        Core/App/Inc/Soft_OLED.h
        Core/App/Src/Soft_OLED.c
        Core/App/Src/Soft_OLED_I2C.c
        Core/App/Inc/Soft_OLED_I2C.h
        Core/App/Src/Soft_OLED_SPI.c
        Core/App/Inc/Soft_OLED_SPI.h
        Core/App/Inc/Menu_Servo.h
        Core/App/Src/Menu_Servo.c
        Core/App/Inc/Menu_Step.h
        Core/App/Src/Menu_Step.c
        Core/App/Inc/Menu_UART.h
        Core/App/Src/Menu_UART.c
        Core/App/Inc/User_UART.h
        Core/App/Src/User_UART.c
        Core/App/Inc/Menu_Ultrasonic.h
        Core/App/Src/Menu_Ultrasonic.c
        Core/App/Inc/User_Ultrasonic.h
        Core/App/Src/User_Ultrasonic.c
        Core/App/Inc/User_IR.h
        Core/App/Src/User_IR.c
        Core/App/Src/Menu_IR.c
        Core/App/Inc/Menu_IR.h
        Core/App/Src/App_Diag.c
        Core/App/Inc/App_Diag.h
)

# 健壮性开关（D3）。FreeRTOS 的内核源码是在下面的 add_subdirectory() 里作为独立
# 静态库（FreeRTOS 目标）编译的，target_compile_definitions 管不到它，所以必须用
# 目录级的 add_compile_definitions，且要放在 add_subdirectory() 之前才会被继承。
add_compile_definitions(
    configCHECK_FOR_STACK_OVERFLOW=2
    configUSE_MALLOC_FAILED_HOOK=1
)

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
        Core/App/Inc
    # Add user defined include paths
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
    #
    # 健壮性开关（D3）。CubeMX 生成的 FreeRTOSConfig.h 里这两项根本没有定义，
    # 所以这里用编译选项注入，既不碰生成文件、也不会被重新 Generate 覆盖。
    # 配合 Core/App/Src/App_Diag.c 里的强符号钩子：
    #   内存不足  -> PC13 闪 3 次后停机
    #   任务栈溢出 -> PC13 闪 2 次后停机
    configCHECK_FOR_STACK_OVERFLOW=2
    configUSE_MALLOC_FAILED_HOOK=1
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
