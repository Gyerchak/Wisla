# Included after qt_add_executable and before Qt finalizes the target.
set(WISLA_MOBILE_VERSION "${PROJECT_VERSION}" CACHE STRING "App version on mobile")
if(ANDROID)
    set_target_properties(wisla PROPERTIES
        QT_ANDROID_PACKAGE_NAME "io.github.gyerchak.wisla"
        QT_ANDROID_APP_NAME "Wisła"
        QT_ANDROID_VERSION_NAME "${WISLA_MOBILE_VERSION}"
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_TARGET_SDK_VERSION 36)
    qt_add_android_permission(wisla NAME android.permission.INTERNET)
    # Qt ships the TLS plugin, but Android also requires the OpenSSL libraries.
    include(FetchContent)
    FetchContent_Declare(android_openssl
        URL https://github.com/KDAB/android_openssl/archive/b71f1470962019bd89534a2919f5925f93bc5779.zip)
    FetchContent_MakeAvailable(android_openssl)
    include("${android_openssl_SOURCE_DIR}/android_openssl.cmake")
    add_android_openssl_libraries(wisla)
elseif(IOS)
    set_target_properties(wisla PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "Wisła"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.gyerchak.wisla"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${WISLA_MOBILE_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${WISLA_MOBILE_VERSION}"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "io.github.gyerchak.wisla"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
endif()
