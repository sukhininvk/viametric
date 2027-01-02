include(ExternalProject)

set(ffmpeg_source "${PROJECT_SOURCE_DIR}/vendor/FFmpeg")
set(ffmpeg_prefix "${PROJECT_BINARY_DIR}/dependencies/FFmpeg")
set(ffmpeg_components avcodec avformat avutil swscale)
file(MAKE_DIRECTORY "${ffmpeg_prefix}/include")

find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${ffmpeg_source}" rev-parse --absolute-git-dir
    OUTPUT_VARIABLE ffmpeg_git_dir OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)

set(ffmpeg_configure "${ffmpeg_source}/configure" "--prefix=${ffmpeg_prefix}")
if(MSVC)
    get_filename_component(git_root "${GIT_EXECUTABLE}/../.." ABSOLUTE)
    find_program(FFMPEG_BASH bash HINTS "C:/msys64/usr/bin" "${git_root}/usr/bin" REQUIRED)
    get_filename_component(msys_bin "${FFMPEG_BASH}" DIRECTORY)
    find_program(FFMPEG_MAKE make HINTS "${msys_bin}" "${PROJECT_SOURCE_DIR}/out/tools/usr/bin")
    if(NOT FFMPEG_MAKE)
        message(FATAL_ERROR "FFmpeg requires MSYS2 make. Run pacman -S make in MSYS2 or set FFMPEG_MAKE.")
    endif()
    set(ffmpeg_env "${CMAKE_COMMAND}" -E env --modify "PATH=path_list_prepend:${msys_bin}")

    # The staged sources have no .git, so version.sh would identify viametric.
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${ffmpeg_source}" rev-parse --short HEAD
        OUTPUT_VARIABLE ffmpeg_sha OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    set(ffmpeg_revision "REVISION=git-${ffmpeg_sha}")

    # Git for Windows may have checked shell scripts out with CRLF.
    # Stage LF sources in the build tree without modifying the submodule.
    set(ffmpeg_configure
        "${GIT_EXECUTABLE}" -C "${ffmpeg_source}" -c core.autocrlf=false
        checkout-index --all --force "--prefix=<BINARY_DIR>/src/"
        COMMAND ${ffmpeg_env} "${FFMPEG_BASH}" src/configure
        --prefix=../FFmpeg --toolchain=msvc
        --extra-cflags=-Gw --extra-ldsoflags=-OPT:REF,ICF)
    # FFmpeg uses its own build system and doesn't inherit CMake's runtime setting.
    if(VIAMETRIC_LIGHT)
        list(APPEND ffmpeg_configure --extra-cflags=-MD --extra-cxxflags=-MD)
    endif()
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        list(APPEND ffmpeg_configure --arch=x86_64)
    else()
        list(APPEND ffmpeg_configure --arch=x86)
    endif()
else()
    find_program(FFMPEG_MAKE NAMES gmake make REQUIRED)
    list(APPEND ffmpeg_configure "--cc=${CMAKE_C_COMPILER}" "--cxx=${CMAKE_CXX_COMPILER}")
    if(APPLE)
        list(APPEND ffmpeg_configure --install-name-dir=@rpath --extra-ldsoflags=-Wl,-dead_strip)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        list(APPEND ffmpeg_configure "--extra-cflags=-ffunction-sections -fdata-sections"
            --extra-ldsoflags=-Wl,--gc-sections)
    endif()
endif()

find_program(FFMPEG_NASM nasm)
if(NOT FFMPEG_NASM)
    list(APPEND ffmpeg_configure --disable-x86asm)
endif()

foreach(component IN LISTS ffmpeg_components)
    add_library(FFmpeg::${component} SHARED IMPORTED)
    if(MSVC)
        # FFmpeg's MSVC build installs import libraries alongside the DLLs.
        set(version_header "${ffmpeg_source}/lib${component}/version_major.h")
        if(component STREQUAL "avutil")
            set(version_header "${ffmpeg_source}/lib${component}/version.h")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${version_header}")
        file(STRINGS "${version_header}" version_line REGEX "^#define LIB[A-Z]+_VERSION_MAJOR +[0-9]+")
        string(REGEX MATCH "[0-9]+" major "${version_line}")
        set(location "${ffmpeg_prefix}/bin/${component}-${major}.dll")
        set(implib "${ffmpeg_prefix}/bin/${component}.lib")
        set_target_properties(FFmpeg::${component} PROPERTIES IMPORTED_IMPLIB "${implib}")
        list(APPEND ffmpeg_outputs "${implib}")
    else()
        set(location "${ffmpeg_prefix}/lib/lib${component}${CMAKE_SHARED_LIBRARY_SUFFIX}")
    endif()
    list(APPEND ffmpeg_outputs "${location}")
    set_target_properties(FFmpeg::${component} PROPERTIES
        IMPORTED_LOCATION "${location}"
        INTERFACE_INCLUDE_DIRECTORIES "${ffmpeg_prefix}/include")
endforeach()

# The player passes raw PCM packets to SDL_AudioStream for conversion and playback.
# H.264 input is opaque. Keep RGBA output, SIMD and error recovery for damaged clips.
ExternalProject_Add(ffmpeg_build
    SOURCE_DIR "${ffmpeg_source}"
    BINARY_DIR "${PROJECT_BINARY_DIR}/dependencies/FFmpeg-build"
    DOWNLOAD_COMMAND ""
    UPDATE_COMMAND ""
    CONFIGURE_COMMAND ${ffmpeg_configure}
        --enable-shared --disable-static
        --disable-programs --disable-doc --disable-network --disable-debug
        --disable-avdevice --disable-avfilter --disable-swresample --disable-autodetect
        --disable-iamf --disable-faan --disable-swscale-alpha --disable-unstable
        --disable-everything
        --enable-demuxer=mov
        --enable-decoder=h264
        --enable-parser=h264
        --enable-protocol=file
    BUILD_COMMAND ${ffmpeg_env} "${FFMPEG_MAKE}" -j${VIAMETRIC_DEPENDENCY_JOBS} ${ffmpeg_revision}
    INSTALL_COMMAND ${ffmpeg_env} "${FFMPEG_MAKE}" install ${ffmpeg_revision}
    INSTALL_BYPRODUCTS ${ffmpeg_outputs}
)

# Reconfigure the external build after git submodule update.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ffmpeg_git_dir}/HEAD")
ExternalProject_Add_StepDependencies(ffmpeg_build configure "${ffmpeg_git_dir}/HEAD")

foreach(component IN LISTS ffmpeg_components)
    add_dependencies(FFmpeg::${component} ffmpeg_build)
endforeach()
