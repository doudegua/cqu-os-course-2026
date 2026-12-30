cmake_minimum_required(VERSION 3.12)
include(../../tools/kp310b.cmake)
project(${APP} LANGUAGES C ASM) # 工程名及所用语言
set(CMAKE_BUILD_TYPE Debug) # 生成 Debug 版本

include_directories( # include 目录
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/bsp
)

option(CONTROL "Hold consumer until RX overflow for regression only" OFF)
if(CONTROL)
    add_compile_definitions(TEST_RX_FULL)
endif()
add_subdirectory(bsp) # 包含子文件夹的内容
add_subdirectory(kernel)

list(APPEND OBJS $<TARGET_OBJECTS:shell> $<TARGET_OBJECTS:sem> $<TARGET_OBJECTS:hwi> $<TARGET_OBJECTS:bsp> $<TARGET_OBJECTS:tick> $<TARGET_OBJECTS:task> $<TARGET_OBJECTS:sched> $<TARGET_OBJECTS:sys>)
add_executable(${APP} main.c ../../tools/memory.c ${OBJS}) # 可执行文件

set_property(TARGET ${APP} APPEND PROPERTY LINK_DEPENDS "${LDS}")
add_custom_command(
    TARGET ${APP}
    POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary ${ELF_FILE} ${BIN_FILE}
)