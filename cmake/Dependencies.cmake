foreach(module SDL imgui implot curl sqlite json stb FFmpeg)
    if(NOT EXISTS "${PROJECT_SOURCE_DIR}/vendor/${module}/.git")
        message(FATAL_ERROR "Missing vendor/${module}. Run git submodule update --init --recursive")
    endif()
endforeach()

include("${CMAKE_CURRENT_LIST_DIR}/FFmpeg.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/SQLite.cmake")

block()
    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_TEST_LIBRARY OFF)
    add_subdirectory(vendor/SDL EXCLUDE_FROM_ALL)
endblock()

add_library(imgui STATIC
    vendor/imgui/imgui.cpp
    vendor/imgui/imgui_draw.cpp
    vendor/imgui/imgui_tables.cpp
    vendor/imgui/imgui_widgets.cpp
    vendor/imgui/backends/imgui_impl_sdl3.cpp
    vendor/imgui/backends/imgui_impl_sdlrenderer3.cpp)
add_library(ImGui::ImGui ALIAS imgui)
target_include_directories(imgui PUBLIC vendor/imgui vendor/imgui/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)

add_library(implot STATIC vendor/implot/implot.cpp vendor/implot/implot_items.cpp)
add_library(ImPlot::ImPlot ALIAS implot)
target_include_directories(implot PUBLIC vendor/implot)
target_link_libraries(implot PUBLIC ImGui::ImGui)

add_library(stb INTERFACE)
add_library(stb::stb ALIAS stb)
target_include_directories(stb INTERFACE vendor/stb)

add_subdirectory(vendor/json EXCLUDE_FROM_ALL)

block()
    set(BUILD_CURL_EXE OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_LIBCURL_DOCS OFF)
    set(BUILD_MISC_DOCS OFF)
    set(ENABLE_CURL_MANUAL OFF)
    set(BUILD_TESTING OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_STATIC_LIBS ON)
    set(CURL_DISABLE_INSTALL ON)
    set(CURL_USE_LIBPSL OFF)
    if(WIN32)
        set(CURL_USE_SCHANNEL ON)
    endif()
    if(MSVC)
        # curl sets /W4 itself. Drop the default /W3 only for this subdirectory.
        string(REPLACE "/W3" "" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
    endif()
    add_subdirectory(vendor/curl EXCLUDE_FROM_ALL)
endblock()
