cmake_minimum_required(VERSION 3.25)
project(grm VERSION 0.13.0 LANGUAGES CXX)


set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Release optimizations & symbol stripping
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG -ffunction-sections -fdata-sections")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "-Wl,--gc-sections -s")

# Debug unoptimized development build with full debug symbols
set(CMAKE_CXX_FLAGS_DEBUG "-O0 -g3 -DDEBUG")

# Sanitizer build options (ASan + UBSan / TSan)
option(ENABLE_ASAN "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(ENABLE_TSAN "Enable ThreadSanitizer" OFF)

if(ENABLE_ASAN)
    message(STATUS "AddressSanitizer and UndefinedBehaviorSanitizer enabled")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

if(ENABLE_TSAN)
    message(STATUS "ThreadSanitizer enabled")
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif()




# Mandatory strict compiler flags
add_compile_options(
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wshadow
    -Wnon-virtual-dtor
    -Wold-style-cast
    -Wcast-align
    -Wunused
    -Woverloaded-virtual
    -Wnull-dereference
    -Wdouble-promotion
    -Wformat=2
    -Werror
)

# Fallback search order: ~/.local first (for local upgraded TDLib build), then system directories
list(PREPEND CMAKE_PREFIX_PATH "$ENV{HOME}/.local" "/usr/local")
if(DEFINED ENV{PKG_CONFIG_PATH} AND NOT "$ENV{PKG_CONFIG_PATH}" STREQUAL "")
    set(ENV{PKG_CONFIG_PATH} "$ENV{HOME}/.local/lib64/pkgconfig:$ENV{HOME}/.local/lib/pkgconfig:/usr/local/lib64/pkgconfig:/usr/local/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
else()
    set(ENV{PKG_CONFIG_PATH} "$ENV{HOME}/.local/lib64/pkgconfig:$ENV{HOME}/.local/lib/pkgconfig:/usr/local/lib64/pkgconfig:/usr/local/lib/pkgconfig:/usr/lib64/pkgconfig:/usr/lib/pkgconfig:/usr/share/pkgconfig")
endif()

option(GRM_EMBED_USER_RPATH "Embed local ~/.local RPATH for user TDLib builds" ON)
if(GRM_EMBED_USER_RPATH)
    set(CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_PREFIX}/lib;${CMAKE_INSTALL_PREFIX}/lib64;\$ORIGIN/../lib;\$ORIGIN/../lib64;$ENV{HOME}/.local/lib;$ENV{HOME}/.local/lib64")
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
    set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(TDJSON REQUIRED tdjson>=1.8.20)
pkg_check_modules(JSONC REQUIRED json-c)

# Dynamic Git-based Versioning
find_package(Git QUIET)

if(GIT_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    # Check if working directory has uncommitted changes
    execute_process(
        COMMAND ${GIT_EXECUTABLE} status --porcelain
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_STATUS_OUT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )

    if(GIT_STATUS_OUT)
        set(GIT_DIRTY_SUFFIX "-dirty")
    else()
        set(GIT_DIRTY_SUFFIX "")
    endif()

    # Check if we are on a clean exact tag
    execute_process(
        COMMAND ${GIT_EXECUTABLE} describe --tags --exact-match
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_EXACT_TAG
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE GIT_TAG_RES
    )

    if(GIT_TAG_RES EQUAL 0 AND NOT GIT_STATUS_OUT)
        # Clean exact tagged release
        string(REGEX REPLACE "^v" "" CLEAN_VER "${GIT_EXACT_TAG}")
        set(GRM_VERSION_STR "${CLEAN_VER}")
        set(GRM_BANNER_VERSION_STR "${GIT_EXACT_TAG}")
    else()
        # Development / master build
        execute_process(
            COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            OUTPUT_VARIABLE GIT_SHORT_HASH
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(NOT GIT_SHORT_HASH)
            set(GIT_SHORT_HASH "unknown")
        endif()
        set(GRM_VERSION_STR "devel (${GIT_SHORT_HASH}${GIT_DIRTY_SUFFIX})")
        set(GRM_BANNER_VERSION_STR "devel (${GIT_SHORT_HASH}${GIT_DIRTY_SUFFIX})")
    endif()
else()
    set(GRM_VERSION_STR "devel")
    set(GRM_BANNER_VERSION_STR "devel")
endif()

message(STATUS "Configured grm version: ${GRM_VERSION_STR}")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/include/grm/version.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/include/grm/version.hpp"
    @ONLY
)

link_directories(
    ${TDJSON_LIBRARY_DIRS}
    ${JSONC_LIBRARY_DIRS}
)

include_directories(
    ${CMAKE_CURRENT_BINARY_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${TDJSON_INCLUDE_DIRS}
    ${JSONC_INCLUDE_DIRS}
)

add_library(grm_core STATIC
    src/config.cpp
    src/logger.cpp
    src/json_utils.cpp
    src/td_client.cpp
    src/app.cpp
    src/cmd_auth.cpp
    src/cmd_chat.cpp
    src/cmd_msg.cpp
    src/cmd_topic.cpp
    src/cmd_file.cpp
    src/cmd_folder.cpp
    src/cmd_search.cpp
    src/cmd_story.cpp
    src/cmd_status.cpp
    src/cmd_daemon.cpp
    src/cmd_watch.cpp
    src/daemon.cpp
    src/cmd_member.cpp
    src/cmd_invite.cpp
    src/cmd_user.cpp
    src/cmd_photo.cpp
    src/cmd_community.cpp
    src/cmd_session.cpp
    src/cmd_completion.cpp
    src/command_registry.cpp
    src/command_specs.cpp
    src/payloads.cpp
    src/list_options.cpp
    src/exporter.cpp
    src/uploader.cpp
    src/downloader.cpp
    src/formatter.cpp
)

target_link_libraries(grm_core PUBLIC
    ${TDJSON_LDFLAGS}
    ${JSONC_LIBRARIES}
)

add_executable(grm src/main.cpp)
target_link_libraries(grm PRIVATE grm_core)

include(CTest)
if(BUILD_TESTING)
    set(GRM_TESTS
        test_json_utils
        test_cli_routing
        test_completion
        test_command_registry
        test_folder
        test_search
        test_export
        test_file
        test_topic
        test_formatter
        test_render_engine
        test_downloader
        test_chat_crud
        test_topic_crud
        test_msg_crud
        test_td_client_flush
        test_cli_options
        test_config
        test_story
        test_status
        test_uploader
        test_daemon_watch
        test_admin_suites
        test_photo
        test_community
    )

    foreach(test_name IN LISTS GRM_TESTS)
        add_executable(${test_name} tests/${test_name}.cpp)
        target_link_libraries(${test_name} PRIVATE grm_core)
        add_test(NAME ${test_name} COMMAND ${test_name})
    endforeach()

    set_tests_properties(test_td_client_flush PROPERTIES RUN_SERIAL TRUE)
endif()

install(TARGETS grm DESTINATION bin)

