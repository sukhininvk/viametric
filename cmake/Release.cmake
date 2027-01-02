# Set defaults before adding static libraries so LTO can see across target boundaries.
option(VIAMETRIC_LTO "Enable link-time optimization in Release builds" ON)
if(VIAMETRIC_LTO AND (CMAKE_CONFIGURATION_TYPES OR CMAKE_BUILD_TYPE STREQUAL "Release"))
    include(CheckIPOSupported)
    check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error LANGUAGES C CXX)
    if(ipo_supported)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    else()
        message(WARNING "Release LTO is unavailable: ${ipo_error}")
    endif()
endif()

option(VIAMETRIC_LIGHT "Use the system Visual C++ Redistributable in Windows Release" OFF)
if(VIAMETRIC_LIGHT AND (NOT MSVC OR NOT CMAKE_BUILD_TYPE STREQUAL "Release"))
    message(FATAL_ERROR "VIAMETRIC_LIGHT requires an MSVC Release build. Use the windows-light preset.")
endif()

if(MSVC)
    # Link only the needed CRT/STL objects into the Release executable. All
    # static dependencies must use the same runtime. Respect toolchain overrides.
    if(VIAMETRIC_LIGHT)
        set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
    elseif(NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
        set(CMAKE_MSVC_RUNTIME_LIBRARY
            "MultiThreaded$<$<CONFIG:Debug>:Debug>$<$<NOT:$<CONFIG:Release>>:DLL>")
    endif()
    add_compile_options("$<$<CONFIG:Release>:/Gy;/Gw>")
    add_link_options("$<$<CONFIG:Release>:/OPT:REF;/OPT:ICF>")
elseif(APPLE)
    add_link_options("$<$<CONFIG:Release>:LINKER:-dead_strip>")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_compile_options("$<$<CONFIG:Release>:-ffunction-sections;-fdata-sections>")
    add_link_options("$<$<CONFIG:Release>:LINKER:--gc-sections>")
endif()
