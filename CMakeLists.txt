cmake_minimum_required(VERSION 3.20)
project(valve_hil_host_tests C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(ENABLE_STRICT_WARNINGS "Treat project warnings as errors" ON)

add_library(project_warnings INTERFACE)
if(ENABLE_STRICT_WARNINGS)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(project_warnings INTERFACE
            -Wall -Wextra -Wpedantic -Werror -Wdouble-promotion)
    endif()
endif()

add_library(modbus_rtu
    firmware/protocol/modbus_rtu.c
    firmware/protocol/modbus_registers.c
    firmware/protocol/modbus_rtu_rx.c
    firmware/app/mb_comm_service.c
)
target_include_directories(modbus_rtu PUBLIC firmware/protocol firmware/app)
target_link_libraries(modbus_rtu PRIVATE project_warnings)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/unity/src/unity.c")
    message(FATAL_ERROR "Unity submodule missing. Run: git submodule update --init --recursive")
endif()

add_library(unity tests/unity/src/unity.c)
target_include_directories(unity PUBLIC tests/unity/src)
target_link_libraries(unity PRIVATE project_warnings)

enable_testing()
add_executable(test_modbus_rtu tests/test_modbus_rtu.c)
target_link_libraries(test_modbus_rtu PRIVATE modbus_rtu unity project_warnings)
add_test(NAME test_modbus_rtu COMMAND test_modbus_rtu)

add_executable(test_modbus_response tests/test_modbus_response.c)
target_link_libraries(test_modbus_response PRIVATE modbus_rtu unity project_warnings)
add_test(NAME test_modbus_response COMMAND test_modbus_response)

add_executable(test_modbus_registers tests/test_modbus_registers.c)
target_link_libraries(test_modbus_registers PRIVATE modbus_rtu unity project_warnings)
add_test(NAME test_modbus_registers COMMAND test_modbus_registers)

add_executable(test_modbus_rtu_rx tests/test_modbus_rtu_rx.c)
target_link_libraries(test_modbus_rtu_rx PRIVATE modbus_rtu unity project_warnings)
add_test(NAME test_modbus_rtu_rx COMMAND test_modbus_rtu_rx)

add_executable(test_mb_comm_service tests/test_mb_comm_service.c)
target_link_libraries(test_mb_comm_service PRIVATE modbus_rtu unity project_warnings)
add_test(NAME test_mb_comm_service COMMAND test_mb_comm_service)

# Compile-only check of the CMSIS_V2 application layer against API-shape mocks.
# This is not a substitute for building with the real CubeIDE/FreeRTOS package.
add_library(rtos_app_syntax OBJECT firmware/app/rtos_app.c)
target_include_directories(rtos_app_syntax PRIVATE
    tests/mocks/rtos
    firmware/app
    firmware/protocol
)
target_link_libraries(rtos_app_syntax PRIVATE project_warnings)

# Exercise the real communication step with deterministic CMSIS calls.
add_executable(test_rtos_comm tests/test_rtos_comm.c $<TARGET_OBJECTS:rtos_app_syntax>)
target_include_directories(test_rtos_comm PRIVATE tests/mocks/rtos)
target_link_libraries(test_rtos_comm PRIVATE modbus_rtu unity project_warnings)
add_test(NAME test_rtos_comm COMMAND test_rtos_comm)

# Exercise the RS485 LL state machine with deterministic DMA / USART / TIM mocks.
# The STM32 register adapter is syntax-checked separately after CubeMX generation.
add_executable(test_rs485_ll
    tests/test_rs485_ll.c
    firmware/hal_bsp/rs485/rs485_ll.c
)
target_include_directories(test_rs485_ll PRIVATE
    tests/mocks/rs485
    firmware/hal_bsp/rs485
)
target_link_libraries(test_rs485_ll PRIVATE unity project_warnings)
add_test(NAME test_rs485_ll COMMAND test_rs485_ll)

# Each case is a fresh simulated boot: the init fault is reset-only by design.
foreach(failure_stage RANGE 1 5)
    add_test(NAME test_rtos_init_failure_${failure_stage}
             COMMAND test_rtos_comm ${failure_stage})
    set_tests_properties(test_rtos_init_failure_${failure_stage} PROPERTIES TIMEOUT 5)
endforeach()
