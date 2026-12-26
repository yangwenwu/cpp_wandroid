cmake_minimum_required(VERSION 3.21)
project(WanAndroid VERSION 0.1.0 LANGUAGES CXX)
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network)
qt_add_executable(WanAndroid WIN32 main.cpp)
target_compile_features(WanAndroid PRIVATE cxx_std_17)
target_link_libraries(WanAndroid PRIVATE Qt6::Widgets Qt6::Network)
if(MSVC)
    target_compile_options(WanAndroid PRIVATE /utf-8)
endif()
qt_add_resources(WanAndroid "ui" PREFIX "/" FILES
    assets/home.png
    assets/layers.png
    assets/projects.png
    assets/discover.png
    assets/search.png
    assets/user.png
    assets/saved.png
    assets/saved-on.png
    assets/refresh.png
    assets/next.png
    assets/spark-on.png
    assets/grid.png
    assets/list.png
    assets/launch.jpg
    assets/compose.jpg
    assets/kotlin.jpg
    assets/android.jpg
    assets/flutter.jpg
    assets/arch.jpg
    assets/ai.jpg
    assets/skyline.jpg
    assets/sunset.jpg
    assets/forest.jpg
    assets/silicon.jpg
    assets/droid.jpg
    assets/prism.jpg
    assets/nodes.jpg
    assets/robot.jpg
    assets/keys.jpg
    theme.qss
)
if(WIN32)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
        message(FATAL_ERROR "The bundled WebView2 loader requires Windows x64.")
    endif()
    set(WEBVIEW2_SDK "" CACHE PATH "Extracted Microsoft.Web.WebView2 NuGet package")
    if(NOT WEBVIEW2_SDK)
        set(WEBVIEW2_SDK "${CMAKE_BINARY_DIR}/webview2-1.0.2903.40")
        if(NOT EXISTS "${WEBVIEW2_SDK}/build/native/include/WebView2.h")
            file(DOWNLOAD
                "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.2903.40/microsoft.web.webview2.1.0.2903.40.nupkg"
                "${CMAKE_BINARY_DIR}/webview2.zip" TLS_VERIFY ON
                EXPECTED_HASH SHA256=ef128016dd1e51c59178c827ed5b8aa3322c57afa8675d930f8109505542ad74)
            file(ARCHIVE_EXTRACT INPUT "${CMAKE_BINARY_DIR}/webview2.zip" DESTINATION "${WEBVIEW2_SDK}")
        endif()
    endif()
    target_sources(WanAndroid PRIVATE web_reader.cpp)
    target_include_directories(WanAndroid SYSTEM PRIVATE "${WEBVIEW2_SDK}/build/native/include")
    target_link_libraries(WanAndroid PRIVATE ole32 uuid)
    foreach(file IN ITEMS "build/native/x64/WebView2Loader.dll" "LICENSE.txt" "NOTICE.txt")
        get_filename_component(name "${file}" NAME)
        if(name MATCHES "txt$")
            set(name "WebView2-${name}")
        endif()
        add_custom_command(TARGET WanAndroid POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WEBVIEW2_SDK}/${file}"
                "$<TARGET_FILE_DIR:WanAndroid>/${name}" VERBATIM)
    endforeach()
endif()

