set(sqlite_source "${PROJECT_SOURCE_DIR}/vendor/sqlite")
set(sqlite_build "${PROJECT_BINARY_DIR}/dependencies/sqlite")
file(MAKE_DIRECTORY "${sqlite_build}")

# Generate the amalgamation using SQLite's bundled Jim Tcl interpreter.
if(MSVC)
    find_program(SQLITE_NMAKE nmake REQUIRED)
    file(TO_NATIVE_PATH "${sqlite_source}" sqlite_top)
    set(sqlite_generate "${SQLITE_NMAKE}" /NOLOGO /F "${sqlite_top}\\Makefile.msc"
        "TOP=${sqlite_top}" SYMBOLS=0 sqlite3.c)
else()
    find_program(SQLITE_MAKE NAMES gmake make REQUIRED)
    set(sqlite_generate "${CMAKE_COMMAND}" -E env "CC=${CMAKE_C_COMPILER}"
        "${sqlite_source}/configure" --disable-tcl
        COMMAND "${SQLITE_MAKE}" sqlite3.c)
endif()

add_custom_command(
    OUTPUT "${sqlite_build}/sqlite3.c" "${sqlite_build}/sqlite3.h"
    COMMAND ${sqlite_generate}
    WORKING_DIRECTORY "${sqlite_build}"
    DEPENDS "${sqlite_source}/manifest.uuid"
    VERBATIM)
add_library(sqlite3 STATIC "${sqlite_build}/sqlite3.c" "${sqlite_build}/sqlite3.h")
add_library(SQLite::SQLite3 ALIAS sqlite3)
target_compile_definitions(sqlite3 PRIVATE
    SQLITE_OMIT_JSON SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_SHARED_CACHE
    SQLITE_OMIT_DEPRECATED SQLITE_OMIT_PROGRESS_CALLBACK)
target_include_directories(sqlite3 PUBLIC "${sqlite_build}")
if(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(sqlite3 PRIVATE Threads::Threads)
endif()
