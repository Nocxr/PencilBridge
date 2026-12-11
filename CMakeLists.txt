cmake_minimum_required(VERSION 3.24)

project(PencilBridge LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "PencilBridge host requires Windows.")
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    web/index.html.in web/style.css web/input.js)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/style.css" PB_CSS)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/input.js" PB_JS)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html.in" PB_TEMPLATE)
string(CONFIGURE "${PB_TEMPLATE}" PB_PAGE @ONLY)
# Byte initializer avoids compiler limits on long C++ string literals.
string(HEX "${PB_PAGE}" PB_HEX)
string(REGEX REPLACE "(..)" "0x\\1,\n" PB_BYTES "${PB_HEX}")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(web/web_ui.h.in generated/web_ui.h @ONLY)

add_executable(PencilBridge WIN32
    src/main.cpp
    src/input_protocol.h
    ${CMAKE_CURRENT_BINARY_DIR}/generated/web_ui.h
)

target_include_directories(PencilBridge PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

target_compile_features(PencilBridge PRIVATE cxx_std_20)

target_compile_definitions(PencilBridge PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00
)

target_link_libraries(PencilBridge PRIVATE
    bcrypt
    crypt32
    dwmapi
    ole32
    secur32
    user32
    uxtheme
    windowscodecs
    ws2_32
)

if(MSVC)
    target_compile_options(PencilBridge PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(PencilBridgeProtocolTests tests/input_protocol.cpp)
    target_include_directories(PencilBridgeProtocolTests PRIVATE src)
    target_compile_features(PencilBridgeProtocolTests PRIVATE cxx_std_20)
    add_test(NAME PencilBridge.input_protocol COMMAND PencilBridgeProtocolTests)
endif()
