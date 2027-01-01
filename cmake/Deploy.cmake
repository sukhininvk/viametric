# Keep the executable, its resources and its private libraries relocatable.
set(license_dir licenses)
set(library_dir lib)
set(CPACK_GENERATOR TGZ)
string(TOLOWER "${CMAKE_SYSTEM_NAME}" platform)
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" arch)
if(arch MATCHES "^(amd64|x86_64)$")
    set(arch x64)
endif()

if(WIN32)
    set(CPACK_GENERATOR ZIP)
    install(FILES $<TARGET_RUNTIME_DLLS:viametric> DESTINATION .)
    if(MSVC)
        set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
        include(InstallRequiredSystemLibraries)
    endif()
elseif(APPLE)
    set(platform macos)
    set(license_dir viametric.app/Contents/Resources/licenses)
    set(library_dir viametric.app/Contents/Frameworks)
    # Imported dylibs don't exist yet when CMake generates the first link command.
    set_property(TARGET viametric APPEND PROPERTY BUILD_RPATH "$<TARGET_FILE_DIR:FFmpeg::avcodec>")
    if(TARGET video_player_test)
        set_property(TARGET video_player_test APPEND PROPERTY BUILD_RPATH "$<TARGET_FILE_DIR:FFmpeg::avcodec>")
    endif()
    set_target_properties(viametric PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME Viametric
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.sukhininvk.viametric
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        INSTALL_RPATH "@executable_path/../Frameworks")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # DT_RPATH also resolves dependencies between the FFmpeg libraries.
    target_link_options(viametric_player INTERFACE "LINKER:--disable-new-dtags")
    set_target_properties(viametric PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
endif()

install(TARGETS viametric RUNTIME DESTINATION . BUNDLE DESTINATION .)
if(NOT APPLE)
    install(DIRECTORY "${PROJECT_SOURCE_DIR}/resources/locales" DESTINATION resources
        FILES_MATCHING PATTERN "*.json")
    install(FILES "${interface_font}" DESTINATION resources)
endif()

if(UNIX)
    # Include versioned binaries and their SONAME links, excluding other builds' codecs.
    list(JOIN ffmpeg_components "|" components)
    install(DIRECTORY "$<TARGET_FILE_DIR:FFmpeg::avcodec>/" DESTINATION "${library_dir}"
        USE_SOURCE_PERMISSIONS FILES_MATCHING
        REGEX "/lib(${components})(\\.[0-9]+)*\\.(so|dylib)(\\.[0-9]+)*$"
        PATTERN pkgconfig EXCLUDE)
endif()

install(FILES LICENSE.txt DESTINATION "${license_dir}")
foreach(notice SDL/LICENSE.txt imgui/LICENSE.txt curl/COPYING sqlite/LICENSE.md
               json/LICENSE.MIT stb/LICENSE FFmpeg/LICENSE.md FFmpeg/COPYING.LGPLv2.1)
    get_filename_component(module "${notice}" DIRECTORY)
    install(FILES "vendor/${notice}" DESTINATION "${license_dir}/${module}")
endforeach()

if(APPLE)
    # Refresh the ad-hoc signature after changing the executable's rpath.
    install(CODE [[
        execute_process(COMMAND codesign --force --deep --sign -
            "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/viametric.app" COMMAND_ERROR_IS_FATAL ANY)
    ]])
endif()

set(CPACK_PACKAGE_FILE_NAME "viametric-${PROJECT_VERSION}-${platform}-${arch}")
set(CPACK_PACKAGE_DIRECTORY "${PROJECT_BINARY_DIR}/packages")
set(CPACK_PACKAGE_CHECKSUM SHA256)
include(CPack)
