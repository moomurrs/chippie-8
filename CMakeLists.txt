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
    URL_HASH SHA256=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raylib)

# raygui has no CMakeLists.txt, so this only downloads it
FetchContent_Declare(raygui
    URL https://github.com/raysan5/raygui/archive/refs/tags/5.0.tar.gz
    URL_HASH SHA256=0f194c4a5e837c0930aca0b6315db45d00f76fa0052d841eea94598d390c39d6
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raygui)

FetchContent_Declare(spdlog
    URL https://github.com/gabime/spdlog/archive/refs/tags/v1.17.0.tar.gz
    URL_HASH SHA256=d8862955c6d74e5846b3f580b1605d2428b11d97a410d86e2fb13e857cd3a744
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(spdlog)

# raygui and the file dialog are compiled apart, without our warning flags
add_library(raygui_impl STATIC src/gui_impl.c)
target_include_directories(raygui_impl SYSTEM PUBLIC
    "${raygui_SOURCE_DIR}/src"
    "${raygui_SOURCE_DIR}/examples/custom_file_dialog"
)
target_link_libraries(raygui_impl PUBLIC raylib)

# Settings shared by the emulator and the tests
add_library(chippie_common INTERFACE)
target_include_directories(chippie_common INTERFACE "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(chippie_common INTERFACE raylib spdlog::spdlog)
# Treat dependency headers as system headers, so warnings only cover our code
foreach(dependency raylib spdlog)
    target_include_directories(chippie_common SYSTEM INTERFACE
        $<TARGET_PROPERTY:${dependency},INTERFACE_INCLUDE_DIRECTORIES>)
endforeach()
if(MSVC)
    target_compile_options(chippie_common INTERFACE /utf-8 /W4)
else()
    target_compile_options(chippie_common INTERFACE
        -Wall -Wextra -Wpedantic -Wconversion)
endif()

# ---- Emulator --------------------------------------------------------------
add_executable(chippie-8 src/main.cpp)
target_link_libraries(chippie-8 PRIVATE chippie_common raygui_impl)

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

# Copy the ROMs next to the program
add_custom_target(copy_assets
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
        URL_HASH SHA256=174ebc4e769928959614789c5b4e9c3d0a0f81a62bb608756b127bfebfb21331
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(doctest)
    get_target_property(doctest_includes doctest INTERFACE_INCLUDE_DIRECTORIES)

    add_executable(chippie_test test/chippie_test.cpp)
    target_link_libraries(chippie_test PRIVATE chippie_common doctest::doctest)
    target_include_directories(chippie_test SYSTEM PRIVATE ${doctest_includes})
    if(WIN32)
        # Keep windows.h from clashing with raylib names, as src/main.cpp does
        target_compile_definitions(chippie_test PRIVATE
            NOGDI NOUSER WIN32_LEAN_AND_MEAN NOMINMAX)
    endif()
    # The tests load ROMs by relative path
    add_test(NAME chippie_test COMMAND chippie_test
             WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/test")
endif()
