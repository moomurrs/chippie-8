cmake_minimum_required(VERSION 3.21)
project(chippie-8 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link the MSVC runtime statically, so users don't need the VC++ Redistributable.
# Set before raylib is added so that it uses the same runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ---- Dependencies ----------------------------------------------------------
# Everything here is downloaded on the first configure.
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raylib)

# raygui has no CMakeLists.txt, so this only downloads it
FetchContent_Declare(raygui
    URL https://github.com/raysan5/raygui/archive/refs/tags/5.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raygui)

FetchContent_Declare(spdlog
    URL https://github.com/gabime/spdlog/archive/refs/tags/v1.17.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(spdlog)

# Settings shared by the emulator and the tests
add_library(chippie_common INTERFACE)
target_include_directories(chippie_common INTERFACE
    "${PROJECT_SOURCE_DIR}/include"
    "${raygui_SOURCE_DIR}/src"
    "${raygui_SOURCE_DIR}/examples/custom_file_dialog"
)
target_link_libraries(chippie_common INTERFACE raylib spdlog::spdlog)
if(MSVC)
    target_compile_options(chippie_common INTERFACE /utf-8)
endif()

# ---- Emulator --------------------------------------------------------------
add_executable(chippie-8 src/main.cpp src/gui_impl.c)
target_link_libraries(chippie-8 PRIVATE chippie_common)

# Same output folder on every system and configuration
set_target_properties(chippie-8 PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "$<1:${PROJECT_BINARY_DIR}/bin>"
    VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
)

if(WIN32)
    target_sources(chippie-8 PRIVATE src/application.rc)   # icon and file details
endif()

if(MSVC)
    # No console window outside Debug, while keeping main() as the entry point
    set_target_properties(chippie-8 PROPERTIES WIN32_EXECUTABLE "$<NOT:$<CONFIG:Debug>>")
    target_link_options(chippie-8 PRIVATE /ENTRY:mainCRTStartup)
endif()

# Copy the sounds and ROMs next to the program
add_custom_target(copy_assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/resources" "${PROJECT_BINARY_DIR}/bin/resources"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/roms" "${PROJECT_BINARY_DIR}/bin/roms"
    VERBATIM
)
add_dependencies(chippie-8 copy_assets)

# ---- Tests -----------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
    FetchContent_Declare(doctest
        URL https://github.com/doctest/doctest/archive/refs/tags/v2.5.3.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(doctest)

    add_executable(chippie_test test/chippie_test.cpp)
    target_link_libraries(chippie_test PRIVATE chippie_common doctest::doctest)
    if(WIN32)
        # Keep windows.h from clashing with raylib names, as src/main.cpp does
        target_compile_definitions(chippie_test PRIVATE
            NOGDI NOUSER WIN32_LEAN_AND_MEAN NOMINMAX)
    endif()
    # The tests load ROMs by relative path
    add_test(NAME chippie_test COMMAND chippie_test
             WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/test")
endif()
