foreach(module SDL imgui curl sqlite json stb FFmpeg)
    if(NOT EXISTS "${PROJECT_SOURCE_DIR}/vendor/${module}/.git")
        message(FATAL_ERROR "Missing vendor/${module}. Run git submodule update --init --recursive")
    endif()
endforeach()

set(VIAMETRIC_DEPENDENCY_JOBS 2 CACHE STRING "Parallel jobs per dependency build (Ninja and FFmpeg Make)")
if(NOT VIAMETRIC_DEPENDENCY_JOBS MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "VIAMETRIC_DEPENDENCY_JOBS must be a positive integer")
endif()
if(CMAKE_GENERATOR MATCHES "Ninja")
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS viametric_deps=${VIAMETRIC_DEPENDENCY_JOBS})
    set(CMAKE_JOB_POOL_COMPILE viametric_deps)
endif()

# Generate debug information only for our own targets.
if(MSVC)
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "")
elseif(CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    string(APPEND CMAKE_C_FLAGS_DEBUG " -g0")
    string(APPEND CMAKE_CXX_FLAGS_DEBUG " -g0")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/FFmpeg.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/SQLite.cmake")

block()
    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_TEST_LIBRARY OFF)
    # SDL_Renderer handles video, including the software renderer used by tests.
    set(SDL_GPU OFF)
    set(SDL_VULKAN OFF)
    set(SDL_CAMERA OFF)
    set(SDL_JOYSTICK OFF)
    set(SDL_HAPTIC OFF)
    set(SDL_HIDAPI OFF)
    set(SDL_SENSOR OFF)
    set(SDL_POWER OFF)
    set(SDL_TRAY OFF)
    set(SDL_NOTIFICATION OFF)
    set(SDL_DISKAUDIO OFF)
    set(SDL_OFFSCREEN OFF)
    set(SDL_DUMMYVIDEO OFF)
    set(SDL_LEAN_AND_MEAN ON)
    if(WIN32)
        # Use Direct3D 11 with the software fallback.
        set(SDL_RENDER_D3D OFF)
        set(SDL_RENDER_D3D12 OFF)
        set(SDL_OPENGL OFF)
        set(SDL_OPENGLES OFF)
    endif()
    add_subdirectory(vendor/SDL EXCLUDE_FROM_ALL)
    # Keep accelerated true-color blits, YUV playback and software rendering.
    # Omit palette, RGB565 lookup tables and RLE specializations.
    target_compile_definitions(SDL3-static PRIVATE SDL_HAVE_BLIT_A SDL_HAVE_BLIT_N
        SDL_HAVE_BLIT_AUTO SDL_HAVE_YUV SDL_VIDEO_RENDER_SW)
    if(MSVC AND CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE)
        # SDL explicitly compiles its memcpy/memset implementations with /GL-.
        set_source_files_properties(vendor/SDL/src/stdlib/SDL_mslibc.c
            TARGET_DIRECTORY SDL3-static PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    endif()
endblock()

add_library(imgui STATIC
    vendor/imgui/imgui.cpp
    vendor/imgui/imgui_draw.cpp
    vendor/imgui/imgui_tables.cpp
    vendor/imgui/imgui_widgets.cpp
    vendor/imgui/backends/imgui_impl_sdl3.cpp
    vendor/imgui/backends/imgui_impl_sdlrenderer3.cpp)
add_library(ImGui::ImGui ALIAS imgui)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_DEBUG_TOOLS IMGUI_DISABLE_DEFAULT_FONT)
target_include_directories(imgui PUBLIC vendor/imgui vendor/imgui/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)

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
    # Map tiles use HTTPS GET with ETag headers and a cancellation callback.
    foreach(feature DICT FILE FTP GOPHER IMAP IPFS LDAP MQTT POP3 RTSP SMTP TELNET TFTP WEBSOCKETS
                    ALTSVC AWS BEARER_AUTH COOKIES DOH GETOPTIONS HSTS KERBEROS_AUTH MIME
                    NEGOTIATE_AUTH NETRC PROGRESS_METER)
        set(CURL_DISABLE_${feature} ON)
    endforeach()
    set(ENABLE_UNIX_SOCKETS OFF)
    set(CURL_USE_LIBSSH2 OFF)
    set(CURL_USE_LIBPSL OFF)
    set(USE_LIBIDN2 OFF)
    set(USE_NGHTTP2 OFF)
    # Keep curl's AUTO cache defaults from overriding our local settings.
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
    set(CURL_ZLIB OFF)
    set(CURL_BROTLI OFF)
    set(CURL_ZSTD OFF)
    if(WIN32)
        set(CURL_USE_SCHANNEL ON)
    elseif(APPLE)
        # Keep the bundle independent of Homebrew's install location.
        set(OPENSSL_USE_STATIC_LIBS ON)
        set(USE_APPLE_SECTRUST ON)
    endif()
    if(MSVC)
        # curl sets /W4 itself. Drop the default /W3 only for this subdirectory.
        string(REPLACE "/W3" "" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
    endif()
    add_subdirectory(vendor/curl EXCLUDE_FROM_ALL)
endblock()
