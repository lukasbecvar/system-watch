cmake_minimum_required(VERSION 3.20)

project(system-watch
    VERSION 1.0.0
    DESCRIPTION "A modern Linux system monitoring dashboard and process manager"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(SYSTEM_WATCH_WERROR "Treat compiler warnings as errors" OFF)
find_package(Threads REQUIRED)

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(NCURSESW QUIET IMPORTED_TARGET ncursesw)
endif()

if(NOT NCURSESW_FOUND)
    set(CURSES_NEED_WIDE TRUE)
    set(CURSES_NEED_NCURSES TRUE)
    find_package(Curses REQUIRED)
endif()

add_library(system_watch_warnings INTERFACE)
target_compile_options(system_watch_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor
    -Wold-style-cast -Woverloaded-virtual -Wformat=2)
if(SYSTEM_WATCH_WERROR)
    target_compile_options(system_watch_warnings INTERFACE -Werror)
endif()

add_library(system_watch_core STATIC
    src/app/config.cpp
    src/app/cli.cpp
    src/collectors/cpu.cpp
    src/collectors/memory.cpp
    src/collectors/network.cpp
    src/collectors/disk.cpp
    src/collectors/processes.cpp
    src/collectors/gpu/gpu_manager.cpp
    src/collectors/gpu/nvidia.cpp
    src/collectors/gpu/amd.cpp
    src/collectors/gpu/intel.cpp
    src/collectors/gpu/sysfs_gpu.cpp
    src/models/metrics.cpp
    src/utils/fs.cpp
    src/utils/format.cpp
    src/utils/logger.cpp
    src/utils/parse.cpp
    src/utils/system_info.cpp
)

target_include_directories(system_watch_core PUBLIC include)
target_link_libraries(system_watch_core
    PUBLIC Threads::Threads
    PRIVATE ${CMAKE_DL_LIBS})
target_link_libraries(system_watch_core PRIVATE system_watch_warnings)
target_compile_definitions(system_watch_core PUBLIC
    SYSTEM_WATCH_VERSION="${PROJECT_VERSION}")

add_library(system_watch_ui STATIC
    src/app/application.cpp
    src/app/sampler.cpp
    src/app/state.cpp
    src/ui/dashboard.cpp
    src/ui/layout.cpp
    src/ui/process_list.cpp
    src/ui/renderer.cpp
    src/ui/terminal.cpp
    src/ui/theme.cpp
)

target_include_directories(system_watch_ui PUBLIC include)
target_link_libraries(system_watch_ui
    PUBLIC system_watch_core
    PRIVATE system_watch_warnings)

if(NCURSESW_FOUND)
    target_link_libraries(system_watch_ui PUBLIC PkgConfig::NCURSESW)
else()
    target_include_directories(system_watch_ui PUBLIC ${CURSES_INCLUDE_DIRS})
    target_link_libraries(system_watch_ui PUBLIC ${CURSES_LIBRARIES})
endif()

add_executable(system-watch src/main.cpp)
target_link_libraries(system-watch PRIVATE system_watch_ui system_watch_warnings)

include(GNUInstallDirs)
install(TARGETS system-watch RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES config/default.toml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/system-watch)
install(FILES docs/system-watch.1
    DESTINATION ${CMAKE_INSTALL_MANDIR}/man1 OPTIONAL)

include(CTest)
if(BUILD_TESTING)
    find_package(GTest QUIET)
    if(NOT GTest_FOUND)
        include(FetchContent)
        FetchContent_Declare(googletest
            URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz)
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(googletest)
    endif()
    add_subdirectory(tests)
endif()

set(CPACK_PACKAGE_NAME "system-watch")
set(CPACK_PACKAGE_VENDOR "Lukáš Bečvář")
set(CPACK_PACKAGE_CONTACT "lukasbecvar <https://github.com/lukasbecvar/system-watch>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/lukasbecvar/system-watch")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Lukáš Bečvář")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_PACKAGE_GROUP "Applications/System")
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
include(CPack)

message(STATUS "system-watch ${PROJECT_VERSION}")
message(STATUS "  build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  tests:      ${BUILD_TESTING}")
