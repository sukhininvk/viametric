cmake_minimum_required(VERSION 3.26)

# Enable Hot Reload for MSVC compilers if supported.
if (POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

set(VIAMETRIC_VERSION "0.0.0" CACHE STRING "Release version (major.minor.patch)")
project(viametric VERSION "${VIAMETRIC_VERSION}" LANGUAGES C CXX)

# Ninja relies on the developer shell or IDE to select the MSVC target.
if(MSVC AND DEFINED VIAMETRIC_MSVC_ARCH)
    string(TOLOWER "${MSVC_CXX_ARCHITECTURE_ID}" msvc_arch)
    if(NOT msvc_arch STREQUAL VIAMETRIC_MSVC_ARCH)
        message(FATAL_ERROR "This preset expects ${VIAMETRIC_MSVC_ARCH}, but MSVC targets ${msvc_arch}. "
            "Use the matching Native Tools prompt and reconfigure with --fresh.")
    endif()
endif()

include(cmake/Release.cmake)

block(PROPAGATE ffmpeg_components)
    include(cmake/Dependencies.cmake)
endblock()

add_library(viametric_player STATIC src/view/video_player.cpp src/model/telemetry.cpp)
target_compile_features(viametric_player PUBLIC cxx_std_20)
target_include_directories(viametric_player PUBLIC include)
list(TRANSFORM ffmpeg_components PREPEND "FFmpeg::" OUTPUT_VARIABLE ffmpeg_targets)
target_link_libraries(viametric_player PUBLIC SDL3::SDL3 ${ffmpeg_targets})

add_library(viametric_theme STATIC src/view/theme.cpp src/view/system_font.cpp)
target_compile_features(viametric_theme PUBLIC cxx_std_20)
target_include_directories(viametric_theme PUBLIC include)
target_link_libraries(viametric_theme PUBLIC ImGui::ImGui)
if(APPLE)
    target_link_libraries(viametric_theme PRIVATE "-framework CoreText" "-framework CoreFoundation")
elseif(NOT WIN32)
    find_package(Fontconfig REQUIRED)
    target_link_libraries(viametric_theme PRIVATE Fontconfig::Fontconfig)
endif()

add_executable(viametric WIN32
    src/main.cpp
    src/application.cpp
    src/localization.cpp
    src/model/recorder_settings.cpp
    src/model/recordings.cpp
    src/model/removable_drives.cpp
    src/presenter/main_presenter.cpp
    src/view/main_window.cpp
    src/view/title_bar.cpp
    src/view/map_tiles.cpp
    src/view/map_view.cpp
    src/view/thumbnail_cache.cpp
    src/view/dialogs.cpp
)
target_compile_features(viametric PRIVATE cxx_std_20)
target_include_directories(viametric PRIVATE include)
# Localization parses memory buffers and never uses JSON stream operators.
target_compile_definitions(viametric PRIVATE JSON_NO_IO VIAMETRIC_VERSION="${PROJECT_VERSION}")

# Copy edited translations even when the executable does not need relinking.
set(resource_dir "$<TARGET_FILE_DIR:viametric>/resources")
if(APPLE)
    set(resource_dir "$<TARGET_BUNDLE_CONTENT_DIR:viametric>/Resources/resources")
endif()
add_custom_target(viametric_resources
    COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different
        "${PROJECT_SOURCE_DIR}/resources" "${resource_dir}"
    VERBATIM)
add_dependencies(viametric viametric_resources)

target_link_libraries(viametric PRIVATE
    viametric_player
    viametric_theme
    CURL::libcurl
    SQLite::SQLite3
    nlohmann_json::nlohmann_json
    stb::stb
)

if(APPLE)
    target_link_libraries(viametric PRIVATE "-framework CoreFoundation")
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(theme_test tests/theme_test.cpp)
    target_link_libraries(theme_test PRIVATE viametric_theme)
    add_test(NAME theme COMMAND theme_test)

    add_executable(recorder_settings_test tests/recorder_settings_test.cpp src/model/recorder_settings.cpp)
    target_compile_features(recorder_settings_test PRIVATE cxx_std_20)
    target_include_directories(recorder_settings_test PRIVATE include)
    add_test(NAME recorder_settings COMMAND recorder_settings_test)

    add_executable(recordings_test tests/recordings_test.cpp src/model/recordings.cpp)
    target_compile_features(recordings_test PRIVATE cxx_std_20)
    target_include_directories(recordings_test PRIVATE include)
    add_test(NAME recordings COMMAND recordings_test)

    add_executable(telemetry_test tests/telemetry_test.cpp src/model/telemetry.cpp)
    target_compile_features(telemetry_test PRIVATE cxx_std_20)
    target_include_directories(telemetry_test PRIVATE include)
    add_test(NAME telemetry COMMAND telemetry_test)

    add_executable(video_player_test tests/video_player_test.cpp)
    target_include_directories(video_player_test PRIVATE src/view)
    target_link_libraries(video_player_test PRIVATE viametric_player)
    add_test(NAME video_player COMMAND video_player_test)
endif()

if(WIN32)
    target_link_libraries(viametric PRIVATE comctl32 dwmapi)
    add_custom_command(TARGET viametric_player POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            $<TARGET_RUNTIME_DLLS:viametric> $<TARGET_FILE_DIR:viametric>
        COMMAND_EXPAND_LISTS VERBATIM)
endif()

include(cmake/Deploy.cmake)
