# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.21)
project(matumc VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(SOURCES
    src/main.c
    src/tokens.c
    src/lexer.c
    src/types.c
    src/ast.c
    src/parser.c
    src/module.c
    src/pkg/manifest.c
    src/pkg/depspec.c
    src/pkg/semver.c
    src/pkg/lockfile.c
    src/pkg/sha256.c
    src/pkg/checksum.c
    src/pkg/depverify.c
    src/pkg/fetch.c
    src/pkg/resolve.c
    src/pkg/depclosure.c
    src/codegen.c
    src/codebuf.c
    src/ir/ir.c
    src/ir/irgen.c
    src/ir/ssa.c
    src/backend/backend.c
    src/backend/x64_common.c
    src/backend/x64_ir.c
    src/backend/x64_ssa.c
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
elseif(APPLE)
    list(APPEND SOURCES
        src/platform/macos/macos_asm.c
        src/platform/macos/platform_macos.c
    )
elseif(UNIX)
    list(APPEND SOURCES
        src/platform/linux/linux_asm.c
        src/platform/linux/platform_linux.c
    )
else()
    message(FATAL_ERROR
        "Unsupported host platform: matumc has platform layers for Windows, macOS and Linux")
endif()

add_executable(matumc ${SOURCES})
set_target_properties(matumc PROPERTIES OUTPUT_NAME matumc-stage0)

# ADR-0082 / FR-38 / TC-0366: build identity header generated into the build tree
# (write-only-if-changed) and included by src/main.c. tools/build.py refreshes it
# before every build so incremental builds never keep a stale stamp.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    set(MATUM_PYTHON "${Python3_EXECUTABLE}")
else()
    find_program(MATUM_PYTHON NAMES python3 python REQUIRED)
endif()
set(MATUM_VERSION_HEADER "${CMAKE_BINARY_DIR}/generated/matum_version.h")
execute_process(
    COMMAND "${MATUM_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/version.py" --header
            "${MATUM_VERSION_HEADER}"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    RESULT_VARIABLE MATUM_VERSION_RC
)
if(NOT MATUM_VERSION_RC EQUAL 0)
    message(FATAL_ERROR "tools/version.py --header failed (rc=${MATUM_VERSION_RC})")
endif()
set_source_files_properties(src/main.c PROPERTIES OBJECT_DEPENDS "${MATUM_VERSION_HEADER}")

target_include_directories(matumc PRIVATE
    src
    src/pkg
    src/platform
    src/platform/windows
    src/platform/linux
    src/platform/macos
    ${CMAKE_BINARY_DIR}/generated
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
    if(APPLE)
        # Darwin 严格 POSIX 可见性会隐藏 mkdtemp 等 Darwin POSIX 扩展声明（MAC-06）。
        target_compile_definitions(matumc PRIVATE _DARWIN_C_SOURCE)
    endif()
endif()

if(WIN32)
    target_link_libraries(matumc PRIVATE advapi32)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR})

# Auto-configure local git hooks (aligned with tatum TC-412) so every clone on
# Windows, Linux, or macOS activates .githooks/pre-commit on first CMake
# configure without external dependencies. Uses EXISTS on .git so both
# standard clones and git worktrees (where .git is a file) work. Never
# overwrites an existing custom core.hooksPath; skipped in CI or when opted out.
option(MATUM_INSTALL_GIT_HOOKS
    "Configure local git core.hooksPath to .githooks during CMake configure" ON)
if(MATUM_INSTALL_GIT_HOOKS
   AND NOT DEFINED ENV{CI}
   AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
    find_package(Git QUIET)
    if(Git_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" config --local --get core.hooksPath
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            OUTPUT_VARIABLE _matum_hooks_path
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(_matum_hooks_path STREQUAL "")
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" config --local core.hooksPath .githooks
                WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                RESULT_VARIABLE _matum_hooks_rc
            )
            if(_matum_hooks_rc EQUAL 0)
                message(STATUS "Configured git core.hooksPath = .githooks")
            endif()
        elseif(NOT _matum_hooks_path STREQUAL ".githooks")
            message(STATUS
                "git core.hooksPath is already set to '${_matum_hooks_path}'; "
                "leaving unchanged (expected '.githooks')")
        endif()
    endif()
endif()