cmake_minimum_required(VERSION 3.24)
project(PencilBridge LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "PencilBridge currently requires Windows.")
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/web/style.css"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/input.js")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/style.css" WEB_STYLE)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/input.js" WEB_SCRIPT)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(web/index.html.in generated/web_ui.html @ONLY)
file(READ "${CMAKE_CURRENT_BINARY_DIR}/generated/web_ui.html" WEB_HEX HEX)
# A byte array avoids compiler limits on very large string literals.
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," WEB_BYTES "${WEB_HEX}")
string(REPEAT "0x[0-9a-f][0-9a-f]," 16 ROW_PATTERN)
string(REGEX REPLACE "(${ROW_PATTERN})" "\\1\n" WEB_BYTES "${WEB_BYTES}")
configure_file(src/web_ui.h.in generated/web_ui.h @ONLY)

add_executable(PencilBridge WIN32
    src/main.cpp
    src/input_protocol.cpp
    src/clipboard_codec.cpp
)
target_include_directories(PencilBridge PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_features(PencilBridge PRIVATE cxx_std_20)
target_compile_definitions(PencilBridge PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_link_libraries(PencilBridge PRIVATE bcrypt crypt32 dwmapi gdi32 ole32 user32 uxtheme windowscodecs ws2_32)
if(MSVC)
    target_compile_options(PencilBridge PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(PencilBridgeProtocolTest tests/input_protocol.cpp src/input_protocol.cpp)
    target_include_directories(PencilBridgeProtocolTest PRIVATE src)
    target_compile_features(PencilBridgeProtocolTest PRIVATE cxx_std_20)
    add_test(NAME input_protocol COMMAND PencilBridgeProtocolTest)
endif()
