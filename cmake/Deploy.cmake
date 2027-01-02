# Keep the executable, its resources and its private libraries relocatable.
set(CPACK_GENERATOR TGZ)
string(TOLOWER "${CMAKE_SYSTEM_NAME}" platform)
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" arch)
if(arch MATCHES "^(amd64|x86_64)$")
    set(arch x64)
endif()

if(WIN32)
    set(CPACK_GENERATOR ZIP)
    install(FILES $<TARGET_RUNTIME_DLLS:viametric> DESTINATION .)
    if(MSVC AND NOT VIAMETRIC_LIGHT)
        # Only use the matching toolchain's redistributables, never System32 copies.
        set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
        include(InstallRequiredSystemLibraries)
        get_filename_component(msvc_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        find_program(VIAMETRIC_DUMPBIN dumpbin HINTS "${msvc_bin}" REQUIRED)
        install(CODE "
            set(dumpbin \"${VIAMETRIC_DUMPBIN}\")
            set(redist \"${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}\")
            set(pending \"$<TARGET_FILE:viametric>;$<TARGET_RUNTIME_DLLS:viametric>\")
            include(\"${CMAKE_CURRENT_LIST_DIR}/InstallRuntime.cmake\")
        ")
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # DT_RPATH also resolves dependencies between the FFmpeg libraries.
    target_link_options(viametric_player INTERFACE "LINKER:--disable-new-dtags")
    set_target_properties(viametric PROPERTIES INSTALL_RPATH "$ORIGIN/lib")

    # Include versioned binaries and their SONAME links, excluding other builds' codecs.
    list(JOIN ffmpeg_components "|" components)
    install(DIRECTORY "$<TARGET_FILE_DIR:FFmpeg::avcodec>/" DESTINATION lib
        USE_SOURCE_PERMISSIONS FILES_MATCHING
        REGEX "/lib(${components})\\.so(\\.[0-9]+)*$"
        PATTERN pkgconfig EXCLUDE)
endif()

install(TARGETS viametric RUNTIME DESTINATION .)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/resources/locales" DESTINATION resources
    FILES_MATCHING PATTERN "*.json")

install(FILES LICENSE.txt DESTINATION licenses)
foreach(notice SDL/LICENSE.txt imgui/LICENSE.txt curl/COPYING sqlite/LICENSE.md
               json/LICENSE.MIT stb/LICENSE FFmpeg/LICENSE.md FFmpeg/COPYING.LGPLv2.1)
    get_filename_component(module "${notice}" DIRECTORY)
    install(FILES "vendor/${notice}" DESTINATION "licenses/${module}")
endforeach()

set(CPACK_PACKAGE_FILE_NAME "viametric-${PROJECT_VERSION}-${platform}-${arch}")
if(VIAMETRIC_LIGHT)
    string(APPEND CPACK_PACKAGE_FILE_NAME "-light")
endif()
set(CPACK_PACKAGE_DIRECTORY "${PROJECT_BINARY_DIR}/packages")
set(CPACK_PACKAGE_CHECKSUM SHA256)
include(CPack)
