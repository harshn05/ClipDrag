cmake_minimum_required(VERSION 3.20)
project(ClipDrag VERSION 1.0.0 DESCRIPTION "A lightweight native Windows screenshot clipping tool" LANGUAGES CXX RC)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CLIPDRAG_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/ClipDrag.ico")
if(NOT EXISTS "${CLIPDRAG_ICON}")
    message(FATAL_ERROR "ClipDrag icon not found: ${CLIPDRAG_ICON}")
endif()
file(TO_CMAKE_PATH "${CLIPDRAG_ICON}" CLIPDRAG_ICON_RC_PATH)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/ClipDrag.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/ClipDrag.rc"
    @ONLY
)

add_executable(ClipDrag WIN32
    ClipDrag.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/ClipDrag.rc"
)

if(MINGW)
    target_link_options(ClipDrag PRIVATE -municode)
endif()

target_compile_features(ClipDrag PRIVATE cxx_std_17)
target_compile_definitions(ClipDrag PRIVATE UNICODE _UNICODE)
target_link_libraries(ClipDrag PRIVATE user32 gdi32 shell32 msimg32)

if(MSVC)
    target_compile_options(ClipDrag PRIVATE /W4 /EHsc $<$<CONFIG:Release>:/O2>)
    target_compile_definitions(ClipDrag PRIVATE $<$<CONFIG:Release>:NDEBUG>)
else()
    target_compile_options(ClipDrag PRIVATE -Wall -Wextra)
endif()
