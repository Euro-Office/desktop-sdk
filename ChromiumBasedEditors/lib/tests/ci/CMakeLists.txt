# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

# Builds just the unit tests (../CMakeLists.txt) without CEF, Qt from core's
# third-party build or the rest of the SDK: core comes as a prebuilt package
# (-DEO_CORE_PREBUILT_DIR=..., see core/cmake/prebuilt-core.cmake) and Qt from
# the system. Used by .github/workflows/unit-tests.yml, see ../README.md.
cmake_minimum_required(VERSION 3.17)
project(DesktopSdkUnitTests LANGUAGES CXX C)

# core next to desktop-sdk, as the suites' relative includes expect
set(CORE_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../core")
set(CORE_BUILDS_BINARY_PATH "${CMAKE_CURRENT_BINARY_DIR}/bin")
set(CORE_BUILDS_LIBRARIES_PATH "${CMAKE_CURRENT_BINARY_DIR}/lib")
set(CORE_BUILDS_PLATFORM_PREFIX "linux_64")
include(${CORE_ROOT_DIR}/common.cmake)

find_package(Qt6 REQUIRED COMPONENTS Gui)
set(QT_VERSION_MAJOR 6)
if(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK REQUIRED glib-2.0 gtk+-3.0 atk)
endif()

if(NOT TARGET kernel)
    add_subdirectory(${CORE_ROOT_DIR}/Common kernel)
endif()
if(NOT TARGET ooxmlsignature)
    add_subdirectory(${CORE_ROOT_DIR}/DesktopEditor/xmlsec/src ooxmlsignature)
endif()

enable_testing()
add_subdirectory(.. tests)
