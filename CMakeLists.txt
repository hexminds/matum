cmake_minimum_required(VERSION 3.16)
project(matumc C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(SOURCES
    src/main.c
    src/tokens.c
    src/lexer.c
    src/ast.c
    src/parser.c
    src/module.c
    src/manifest.c
    src/depspec.c
    src/lockfile.c
    src/sha256.c
    src/checksum.c
    src/depverify.c
    src/fetch.c
    src/codegen.c
    src/codebuf.c
    src/ir/ir.c
    src/ir/irgen.c
    src/ir/ssa.c
    src/backend/backend.c
    src/backend/x64_common.c
    src/backend/x64_ir.c
    src/backend/inline_asm.c
    src/backend/backend_masm.c
    src/backend/backend_gas.c
    src/backend/backend_8086.c
    src/platform/rom8086/rom8086.c
    src/utils.c
)

if(WIN32)
    list(APPEND SOURCES
        src/platform/windows/win_masm.c
        src/platform/windows/platform_win.c
    )
else()
    list(APPEND SOURCES
        src/platform/linux/linux_asm.c
        src/platform/linux/platform_linux.c
    )
endif()

add_executable(matumc ${SOURCES})

target_include_directories(matumc PRIVATE
    src
    src/platform
    src/platform/windows
    src/platform/linux
)

if(MSVC)
    target_compile_options(matumc PRIVATE /W4 /utf-8)
    target_compile_definitions(matumc PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(matumc PRIVATE -Wall -Wextra -Wno-unused-parameter)
    # 严格 C11（CMAKE_C_EXTENSIONS OFF）下 glibc 不暴露 POSIX 的 strdup 声明。
    # _XOPEN_SOURCE=700 会推导出 _POSIX_C_SOURCE=200809L，使 strdup 在 <string.h>
    # 中可见；feature test macro 必须在编译器命令行定义才能早于所有系统头生效。
    target_compile_definitions(matumc PRIVATE _XOPEN_SOURCE=700)
endif()

if(WIN32)
    target_link_libraries(matumc PRIVATE advapi32)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR})