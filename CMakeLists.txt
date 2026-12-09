cmake_minimum_required(VERSION 3.20)

project(Timer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(
    Timer WIN32 
    Timer.cpp 
    resources/resource.rc
    resources/resource.h
)

target_compile_definitions(Timer PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
)

target_link_libraries(Timer PRIVATE
    user32
    gdi32
    winmm
)

# Static C++ runtime for standalone distribution
if(MSVC)
    set_property(TARGET Timer PROPERTY
        MSVC_RUNTIME_LIBRARY
        "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    )
endif()