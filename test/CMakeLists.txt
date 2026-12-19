include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
)
# GoogleTest must be built with the same runtime library the rest of the
# project uses, or linking fails on Windows/MSVC.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

find_package(Qt6 REQUIRED COMPONENTS Gui Network Test DBus)

add_executable(worktime_tests
    ${CMAKE_SOURCE_DIR}/src/core/settings/settings.cpp
    ${CMAKE_SOURCE_DIR}/src/core/settings/credentialstore.cpp
    ${CMAKE_SOURCE_DIR}/src/core/network/sendingservice.cpp
    ${CMAKE_SOURCE_DIR}/src/core/network/notsentsender.cpp
    ${CMAKE_SOURCE_DIR}/src/core/network/shootrequestbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/core/storage/sqliteconnection.cpp
    ${CMAKE_SOURCE_DIR}/src/core/utilities.cpp
    ${CMAKE_SOURCE_DIR}/src/core/kdefocusedwindowtitle.cpp
    ${CMAKE_SOURCE_DIR}/src/core/kwinscript.cpp
    ${CMAKE_SOURCE_DIR}/src/core/oneinstanceguarantor.cpp
    ${CMAKE_SOURCE_DIR}/src/core/activity/activitymonitor.cpp
    ${CMAKE_SOURCE_DIR}/src/core/logging/betterstacklogentrybuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/core/logging/betterstacklogger.cpp
    ${CMAKE_SOURCE_DIR}/src/qml/controller/appquitter.cpp
    ${CMAKE_SOURCE_DIR}/src/qml/controller/screengeometry.cpp
    ${CMAKE_SOURCE_DIR}/src/qml/controller/popupplacement.cpp
    ${CMAKE_SOURCE_DIR}/test/main.cpp
    ${CMAKE_SOURCE_DIR}/test/core/settings/settings_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/settings/credentialstore_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/network/sendingservice_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/network/notsentsender_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/storage/sqliteconnection_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/utilities_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/oneinstanceguarantor_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/kdefocusedwindowtitle_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/kwinscript_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/activity/activitymonitor_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/logging/betterstacklogentrybuilder_test.cpp
    ${CMAKE_SOURCE_DIR}/test/core/logging/betterstacklogger_test.cpp
    ${CMAKE_SOURCE_DIR}/test/qml/controller/appquitter_test.cpp
    ${CMAKE_SOURCE_DIR}/test/qml/controller/screengeometry_test.cpp
    ${CMAKE_SOURCE_DIR}/test/qml/controller/popupplacement_test.cpp
)

# Embeds the real GNOME extension files at the same virtual paths the main
# target does (see src/CMakeLists.txt), so PopupPlacement's
# installGnomeExtension() has something real to read instead of always
# failing at the resource-open step.
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/gnome/worktime-placement/metadata.json PROPERTIES
    QT_RESOURCE_ALIAS "worktime-placement-metadata.json"
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/gnome/worktime-placement/extension.js PROPERTIES
    QT_RESOURCE_ALIAS "worktime-placement-extension.js"
)
qt_add_resources(worktime_tests "popupplacement_test_resources"
    PREFIX "/qt/qml/Worktime"
    FILES
        ${CMAKE_SOURCE_DIR}/resource/gnome/worktime-placement/metadata.json
        ${CMAKE_SOURCE_DIR}/resource/gnome/worktime-placement/extension.js
)

target_compile_definitions(worktime_tests PRIVATE BUILD_TESTING)

if(BUILD_WITHOUT_KF6IDLETIME)
    target_compile_definitions(worktime_tests PRIVATE BUILD_WITHOUT_KF6IDLETIME)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    find_package(X11 REQUIRED)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)
    if(NOT BUILD_WITHOUT_KF6IDLETIME)
        find_package(KF6IdleTime REQUIRED)
    endif()
elseif(APPLE)
    target_sources(worktime_tests
        PRIVATE
	    ${CMAKE_SOURCE_DIR}/src/core/utilities_mac.mm
            ${CMAKE_SOURCE_DIR}/src/core/activity/activitymonitor_mac.mm
    )
endif()

set_target_properties(worktime_tests PROPERTIES EXPORT_COMPILE_COMMANDS YES)

target_compile_features(worktime_tests PRIVATE cxx_std_17)

target_include_directories(worktime_tests PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_BINARY_DIR}/generated)

target_link_libraries(worktime_tests
    PRIVATE
        GTest::gtest
        Qt6::Core
        Qt6::Gui
        Qt6::Network
        Qt6::Test
        Qt6::DBus
        Qt6::Sql
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    target_link_libraries(worktime_tests
        PRIVATE
            X11::X11
            PkgConfig::UDEV
    )
    if(NOT BUILD_WITHOUT_KF6IDLETIME)
        target_link_libraries(worktime_tests PRIVATE KF6::IdleTime)
    endif()
elseif(APPLE)
    target_link_libraries(worktime_tests
        PRIVATE
            "-framework Cocoa"
            "-framework ApplicationServices"
            "-framework ServiceManagement"
            "-framework CoreFoundation"
            "-framework AppKit"
            "-framework UserNotifications"
            "-framework Security"
    )
endif()

if(ENABLE_COVERAGE)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(worktime_tests PRIVATE --coverage -O0 -g)
        target_link_options(worktime_tests PRIVATE --coverage)
    else()
        message(WARNING "ENABLE_COVERAGE requested but compiler '${CMAKE_CXX_COMPILER_ID}' is not GCC/Clang; skipping instrumentation")
    endif()
endif()

add_subdirectory(gui)

include(GoogleTest)
# PRE_TEST (rather than the default POST_BUILD) defers running the test
# binary for test enumeration until `ctest` itself is invoked. worktime_tests
# constructs a QGuiApplication, which needs a working Qt platform plugin
# (e.g. QT_QPA_PLATFORM=offscreen); that's set for the `ctest` invocation in
# CI but not for the build step, so POST_BUILD discovery fails the build.
gtest_discover_tests(worktime_tests DISCOVERY_MODE PRE_TEST)
