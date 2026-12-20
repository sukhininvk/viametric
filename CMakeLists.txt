cmake_minimum_required(VERSION 3.26)

# Enable Hot Reload for MSVC compilers if supported.
if (POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

project(viametric LANGUAGES C CXX)

include(cmake/Dependencies.cmake)

add_executable(viametric src/main.cpp)
target_compile_features(viametric PRIVATE cxx_std_20)
target_include_directories(viametric PRIVATE include)

target_link_libraries(viametric PRIVATE
    SDL3::SDL3
    ImGui::ImGui
    ImPlot::ImPlot
    CURL::libcurl
    SQLite::SQLite3
    nlohmann_json::nlohmann_json
    stb::stb
    FFmpeg::avcodec
    FFmpeg::avformat
    FFmpeg::avutil
    FFmpeg::swscale
    FFmpeg::swresample
)

if(WIN32)
    add_custom_command(TARGET viametric POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            $<TARGET_RUNTIME_DLLS:viametric> $<TARGET_FILE_DIR:viametric>
        COMMAND_EXPAND_LISTS VERBATIM)
endif()
