qt_add_executable(worktime WIN32 MACOSX_BUNDLE
    main.cpp
)

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/core/logging/betterstackconfig.hpp.in
    ${CMAKE_BINARY_DIR}/generated/core/logging/betterstackconfig.hpp
    @ONLY
)

set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/icon.svg PROPERTIES
    QT_RESOURCE_ALIAS "icon.svg"
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/icon.png PROPERTIES
    QT_RESOURCE_ALIAS "icon.png"
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/icon-green.png PROPERTIES
    QT_RESOURCE_ALIAS "icon-green.png"
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/icon-red.png PROPERTIES
    QT_RESOURCE_ALIAS "icon-red.png"
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/kwin/focused-window-title.js PROPERTIES
    QT_RESOURCE_ALIAS "focused-window-title.js"
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/kwin/popup-placement.js PROPERTIES
    QT_RESOURCE_ALIAS "popup-placement.js"
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/gnome/worktime-placement/metadata.json PROPERTIES
    QT_RESOURCE_ALIAS "worktime-placement-metadata.json"
)
set_source_files_properties(${CMAKE_SOURCE_DIR}/resource/gnome/worktime-placement/extension.js PROPERTIES
    QT_RESOURCE_ALIAS "worktime-placement-extension.js"
)

qt_add_qml_module(worktime
    URI Worktime
    QML_FILES
        qml/Main.qml
    SOURCES
        qml/controller/maincontroller.cpp
        qml/controller/maincontroller.hpp
        qml/controller/appquitter.cpp
        qml/controller/appquitter.hpp
        qml/controller/screengeometry.cpp
        qml/controller/screengeometry.hpp
        qml/controller/popupplacement.cpp
        qml/controller/popupplacement.hpp
        core/settings/settings.cpp
        core/settings/settings.hpp
        core/settings/credentialstore.cpp
        core/settings/credentialstore.hpp
        core/network/sendingservice.cpp
        core/network/sendingservice.hpp
        core/network/notsentsender.cpp
        core/network/notsentsender.hpp
        core/network/shootrequestbuilder.cpp
        core/network/shootrequestbuilder.hpp
        core/activity/activitymonitor.cpp
        core/activity/activitymonitor.hpp
        core/utilities.cpp
        core/utilities.hpp
        core/oneinstanceguarantor.cpp
        core/oneinstanceguarantor.hpp
        core/storage/sqliteconnection.hpp
        core/storage/sqliteconnection.cpp
        core/logging/betterstacklogentrybuilder.cpp
        core/logging/betterstacklogentrybuilder.hpp
        core/logging/betterstacklogger.cpp
        core/logging/betterstacklogger.hpp
    RESOURCES
        ${CMAKE_SOURCE_DIR}/resource/icon.svg
        ${CMAKE_SOURCE_DIR}/resource/icon.png
        ${CMAKE_SOURCE_DIR}/resource/icon-green.png
        ${CMAKE_SOURCE_DIR}/resource/icon-red.png
        ${CMAKE_SOURCE_DIR}/resource/kwin/focused-window-title.js
        ${CMAKE_SOURCE_DIR}/resource/kwin/popup-placement.js
        ${CMAKE_SOURCE_DIR}/resource/gnome/worktime-placement/metadata.json
        ${CMAKE_SOURCE_DIR}/resource/gnome/worktime-placement/extension.js
)

if(NOT ANDROID)
    # KDE/KWin integration talks to the desktop over D-Bus, which Android lacks.
    target_sources(worktime PRIVATE
        core/kdefocusedwindowtitle.cpp
        core/kdefocusedwindowtitle.hpp
        core/kwinscript.cpp
        core/kwinscript.hpp
    )
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    find_package(X11 REQUIRED)
    find_package(PkgConfig REQUIRED)
    # On FreeBSD, libudev is provided by the devel/libudev-devd port (a
    # libudev-compatible shim over devd), which installs the same libudev
    # pkg-config name.
    pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)
    if(NOT BUILD_WITHOUT_KF6IDLETIME)
        find_package(KF6IdleTime REQUIRED)
    endif()
elseif(WIN32)
    target_sources(worktime PRIVATE ${CMAKE_SOURCE_DIR}/resource/windows/icon.rc)
elseif(ANDROID)
    target_sources(worktime PRIVATE
        core/utilities_android.cpp
        core/activity/activitymonitor_android.cpp
        qml/controller/androidintegration.cpp
        qml/controller/androidintegration.hpp
    )

    # Java side of the port (foreground service, notifications, Keystore-backed
    # password storage, foreground-app lookup) plus the AndroidManifest.xml.
    set(WORKTIME_ANDROID_PACKAGE_DIR ${CMAKE_SOURCE_DIR}/resource/android)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${WORKTIME_ANDROID_PACKAGE_DIR}/AndroidManifest.xml)

    # e.g. 0.6.9 -> 609; must grow with every release published to a device.
    math(EXPR WORKTIME_ANDROID_VERSION_CODE
        "${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}")

    set_target_properties(worktime PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR ${WORKTIME_ANDROID_PACKAGE_DIR}
        QT_ANDROID_PACKAGE_NAME io.github.filesfm.worktime
        QT_ANDROID_APP_NAME WorkTime
        QT_ANDROID_APP_ICON "@mipmap/ic_launcher"
        QT_ANDROID_VERSION_NAME ${PROJECT_VERSION}
        QT_ANDROID_VERSION_CODE ${WORKTIME_ANDROID_VERSION_CODE}
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_TARGET_SDK_VERSION 36
    )

    # Qt for Android doesn't bundle OpenSSL, which QNetworkAccessManager needs
    # for the https:// server and log endpoints. KDAB's prebuilt libraries are
    # the ones the Qt documentation points to.
    include(FetchContent)
    FetchContent_Declare(android_openssl
        GIT_REPOSITORY https://github.com/KDAB/android_openssl.git
        # Pinned for reproducible builds; bump deliberately.
        GIT_TAG b71f1470962019bd89534a2919f5925f93bc5779
    )
    FetchContent_MakeAvailable(android_openssl)
    include(${android_openssl_SOURCE_DIR}/android_openssl.cmake)
    add_android_openssl_libraries(worktime)
elseif(APPLE)
    target_sources(worktime PRIVATE core/utilities_mac.mm core/activity/activitymonitor_mac.mm
        qml/controller/traymenuopener.hpp qml/controller/traymenuopener_mac.mm)

    set(ICON_FILE ${CMAKE_SOURCE_DIR}/resource/macos/icon.icns)
    set_source_files_properties(${ICON_FILE} PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
    target_sources(worktime PRIVATE ${ICON_FILE})

    set(WORKTIME_APP_BUNDLE_DIR "${CMAKE_BINARY_DIR}/bin/WorkTime.app")
    add_custom_command(TARGET worktime POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rename "$<TARGET_BUNDLE_DIR:worktime>" "${WORKTIME_APP_BUNDLE_DIR}"
        COMMENT "Renaming app bundle to WorkTime.app"
    )
    add_custom_command(TARGET worktime POST_BUILD
        COMMAND codesign --force --sign - "${WORKTIME_APP_BUNDLE_DIR}"
        COMMENT "Ad-hoc signing WorkTime.app"
    )
endif()

set_target_properties(worktime PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    EXPORT_COMPILE_COMMANDS YES
    MACOSX_BUNDLE_ICON_FILE icon.icns
    MACOSX_BUNDLE_BUNDLE_NAME WorkTime
    MACOSX_BUNDLE_COPYRIGHT "Copyright 2026 WorkTime contributors. Licensed under Apache-2.0."
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/resource/macos/Info.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.filesfm.worktime
)

target_compile_features(worktime PRIVATE cxx_std_17)

if(BUILD_WITHOUT_AUTOSTART)
    target_compile_definitions(worktime PRIVATE BUILD_WITHOUT_AUTOSTART)
endif()

if(BUILD_WITHOUT_KF6IDLETIME)
    target_compile_definitions(worktime PRIVATE BUILD_WITHOUT_KF6IDLETIME)
endif()

if(WORKTIME_DRY_RUN)
    target_compile_definitions(worktime PRIVATE WORKTIME_DRY_RUN)
endif()

target_include_directories(worktime
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/qml/controller
        ${CMAKE_BINARY_DIR}/generated
)

target_link_libraries(worktime
    PRIVATE
        Qt6::Network
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Widgets
        Qt6::Sql
)

if(NOT ANDROID)
    target_link_libraries(worktime PRIVATE Qt6::DBus)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    target_link_libraries(worktime
        PRIVATE
            X11::X11
            PkgConfig::UDEV
    )
    if(NOT BUILD_WITHOUT_KF6IDLETIME)
        target_link_libraries(worktime PRIVATE KF6::IdleTime)
    endif()
elseif(APPLE)
    target_link_libraries(worktime
        PRIVATE
            "-framework Cocoa"
            "-framework ApplicationServices"
            "-framework ServiceManagement"
            "-framework CoreFoundation"
            "-framework AppKit"
            "-framework UserNotifications"
            "-framework Security"
    )
elseif(WIN32)
    target_link_libraries(worktime
        PRIVATE
            User32
            Advapi32
    )
endif()

include(GNUInstallDirs)
install(TARGETS worktime
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    # On Android the app is a shared library loaded by the Java activity.
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    BUNDLE DESTINATION .
)

find_package(Doxygen)
if(BUILD_DOCS)
    if(Doxygen_FOUND)
        set(DOXYGEN_EXTRACT_ALL YES)
        set(DOXYGEN_GENERATE_HTML YES)
        set(DOXYGEN_GENERATE_LATEX NO)
        set(DOXYGEN_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/docs)

        doxygen_add_docs(docs ALL USE_STAMP_FILE
            qml/controller/maincontroller.cpp
            qml/controller/maincontroller.hpp
            qml/controller/appquitter.cpp
            qml/controller/appquitter.hpp
            qml/controller/traymenuopener.hpp
            qml/controller/screengeometry.cpp
            qml/controller/screengeometry.hpp
            qml/controller/popupplacement.cpp
            qml/controller/popupplacement.hpp
            core/settings/settings.cpp
            core/settings/settings.hpp
            core/network/sendingservice.cpp
            core/network/sendingservice.hpp
            core/activity/activitymonitor.cpp
            core/activity/activitymonitor.hpp
            core/utilities.cpp
            core/utilities.hpp
            core/oneinstanceguarantor.cpp
            core/oneinstanceguarantor.hpp
            core/kdefocusedwindowtitle.cpp
            core/kdefocusedwindowtitle.hpp
            core/kwinscript.cpp
            core/kwinscript.hpp
            core/storage/sqliteconnection.hpp
            core/storage/sqliteconnection.cpp
            core/logging/betterstacklogentrybuilder.cpp
            core/logging/betterstacklogentrybuilder.hpp
            core/logging/betterstacklogger.cpp
            core/logging/betterstacklogger.hpp
            COMMENT "Generating API documentation with Doxygen"
        )
    else()
        message(STATUS "Doxygen not found - 'docs' target will not be available")
    endif()
endif()
