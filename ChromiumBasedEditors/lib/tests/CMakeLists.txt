# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

# desktop-sdk unit tests. Reached from ../CMakeLists.txt when EO_BUILD_TESTS
# is ON; every suite is a GoogleTest executable registered with CTest through
# add_core_gtest() from core/common.cmake. See README.md.

# Code under test that doesn't need CEF is compiled into each suite directly,
# as core's suites do, instead of linking ascdocumentscore (see README.md).
set(SDK_SRC "${CMAKE_CURRENT_LIST_DIR}/../src")

add_core_gtest(
    NAME    ascdocumentscore_setup_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/setup_test.cpp
    LIBS    kernel
    GTEST_MAIN
)

# crypto_mode.cpp includes aes256.cpp itself
add_core_gtest(
    NAME    ascdocumentscore_crypto_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/crypto_test.cpp ${SDK_SRC}/crypto_mode.cpp
    LIBS    kernel
    GTEST_MAIN
)

# The fcntl implementation of Linux and macOS (plus GIO for files that aren't
# local on Linux); the Windows locker is a separate code path. On macOS
# set_default_options() already defines _LINUX LINUX _MAC.
if(UNIX)
    add_core_gtest(
        NAME    ascdocumentscore_filelocker_test
        SOURCES ${CMAKE_CURRENT_LIST_DIR}/filelocker_test.cpp ${SDK_SRC}/filelocker.cpp
        LIBS    kernel ${GTK_LIBRARIES}
        GTEST_MAIN
    )
    if(NOT APPLE)
        target_include_directories(ascdocumentscore_filelocker_test PRIVATE ${GTK_INCLUDE_DIRS})
        target_compile_definitions(ascdocumentscore_filelocker_test PRIVATE _LINUX LINUX)
    endif()
endif()

# The key and certificate files are in data/certificate
add_core_gtest(
    NAME    ascdocumentscore_certificatecheck_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/certificatecheck_test.cpp ${SDK_SRC}/certificatecheck.cpp
    LIBS    kernel ooxmlsignature
    GTEST_MAIN
)
target_compile_definitions(ascdocumentscore_certificatecheck_test PRIVATE
    DESKTOP_NO_USE_DYNAMIC_LIBRARY
    CERTIFICATE_TEST_DATA="${CMAKE_CURRENT_LIST_DIR}/data/certificate")

# Header-only helper of the Qt wrapper's Wayland (off-screen) frame drawing
add_core_gtest(
    NAME    ascdocumentscore_cefframefit_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/cefframefit_test.cpp
    GTEST_MAIN
)
target_include_directories(ascdocumentscore_cefframefit_test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/../qt_wrapper/src)

# How the Qt wrapper paints CEF's off-screen frames on Wayland
# (qt_wrapper/src/cefframepaint.cpp), into a QImage
add_core_gtest(
    NAME    ascdocumentscore_cefframepaint_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/cefframepaint_test.cpp
            ${CMAKE_CURRENT_LIST_DIR}/../qt_wrapper/src/cefframepaint.cpp
    LIBS    Qt${QT_VERSION_MAJOR}::Gui
    GTEST_MAIN
)
set_target_properties(ascdocumentscore_cefframepaint_test PROPERTIES BUILD_WITH_INSTALL_RPATH OFF)

# Header-only helper of the Qt wrapper's Wayland touch forwarding
add_core_gtest(
    NAME    ascdocumentscore_touchtracker_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/touchtracker_test.cpp
    GTEST_MAIN
)
target_include_directories(ascdocumentscore_touchtracker_test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/../qt_wrapper/src)

# Which video frame becomes a poster (qt_wrapper/src/posterframe.cpp); Qt Gui
# only, no Qt Multimedia
add_core_gtest(
    NAME    ascdocumentscore_posterframe_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/posterframe_test.cpp
            ${CMAKE_CURRENT_LIST_DIR}/../qt_wrapper/src/posterframe.cpp
    LIBS    Qt${QT_VERSION_MAJOR}::Gui
    GTEST_MAIN
)
target_include_directories(ascdocumentscore_posterframe_test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/../qt_wrapper/src)
# Run from the build tree, where Qt isn't copied next to the suite: let CMake
# add the linked libraries' directories, Qt's included, to the RPATH.
set_target_properties(ascdocumentscore_posterframe_test PROPERTIES BUILD_WITH_INSTALL_RPATH OFF)

# The character the Wayland key forwarding in qt_wrapper/src/qcefview.cpp types.
# Has its own main(), which starts a QGuiApplication.
add_core_gtest(
    NAME    ascdocumentscore_keyeventcharacter_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/keyeventcharacter_test.cpp
            ${CMAKE_CURRENT_LIST_DIR}/../qt_wrapper/src/keyeventcharacter.cpp
    LIBS    Qt${QT_VERSION_MAJOR}::Gui
)
# Run from the build tree, where Qt isn't copied next to the suite: let CMake
# add the linked libraries' directories, Qt's included, to the RPATH.
set_target_properties(ascdocumentscore_keyeventcharacter_test PROPERTIES BUILD_WITH_INSTALL_RPATH OFF)

# What the Wayland input method forwarding in qt_wrapper/src/qcefview.cpp sends
# to CEF.
add_core_gtest(
    NAME    ascdocumentscore_imecomposition_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/imecomposition_test.cpp
            ${CMAKE_CURRENT_LIST_DIR}/../qt_wrapper/src/imecomposition.cpp
    LIBS    Qt${QT_VERSION_MAJOR}::Gui
    GTEST_MAIN
)
set_target_properties(ascdocumentscore_imecomposition_test PROPERTIES BUILD_WITH_INSTALL_RPATH OFF)

# Header only, no CEF needed
add_core_gtest(
    NAME    ascdocumentscore_cefframeid_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/cefframeid_test.cpp
    GTEST_MAIN
)

# Which requests get a cloud's Authorization header; needs neither CEF nor core
add_core_gtest(
    NAME    ascdocumentscore_portalauthorization_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/portalauthorization_test.cpp ${SDK_SRC}/portalauthorization.cpp
    GTEST_MAIN
)

# Moving the pre-CEF-156 profile data into "Default"; plain std::filesystem
add_core_gtest(
    NAME    ascdocumentscore_cefprofilemigration_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/cefprofilemigration_test.cpp ${SDK_SRC}/cefprofilemigration.cpp
    GTEST_MAIN
)

# Where store installs download plugin packages from; header only, no CEF needed
add_core_gtest(
    NAME    ascdocumentscore_pluginstore_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/pluginstore_test.cpp
    GTEST_MAIN
)

# Whether another program changed the document's file
add_core_gtest(
    NAME    ascdocumentscore_filesnapshot_test
    SOURCES ${CMAKE_CURRENT_LIST_DIR}/filesnapshot_test.cpp ${SDK_SRC}/filesnapshot.cpp
    LIBS    kernel ooxmlsignature
    GTEST_MAIN
)
target_compile_definitions(ascdocumentscore_filesnapshot_test PRIVATE DESKTOP_NO_USE_DYNAMIC_LIBRARY)
