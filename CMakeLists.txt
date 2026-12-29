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

# Dear ImGui, rlImGui, imgui-filebrowser and imgui_toggle ship no CMakeLists.txt
# that we use, so these only download them
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
    URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
# rlImGui: the raylib backend for Dear ImGui
FetchContent_Declare(rlimgui
    URL https://github.com/raylib-extras/rlImGui/archive/5c17e70e98ae9f50ca94bdcad0e3b3536b46a203.tar.gz
    URL_HASH SHA256=008e1f8012549c561ae00fce52a5b2c81e3d52604f270cd8ade9ee6d299a166d
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_Declare(imgui_filebrowser
    URL https://github.com/AirGuanZ/imgui-filebrowser/archive/47a1884524d6a3df5d99f70ecc82e1ed0ccd26cf.tar.gz
    URL_HASH SHA256=7499669c2e8302f276419fb67ab450aa8c7e7f516a44461d57a3eeb1bf134fac
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_Declare(imgui_toggle
    URL https://github.com/cmdwtf/imgui_toggle/archive/7c8898099a7ed84946dcaefd910e2ef983494fa1.tar.gz
    URL_HASH SHA256=206e97ec5de447da19fa3269d533951dc92603f875465696184ad806fc317b68
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(imgui rlimgui imgui_filebrowser imgui_toggle)

FetchContent_Declare(spdlog
    URL https://github.com/gabime/spdlog/archive/refs/tags/v1.17.0.tar.gz
    URL_HASH SHA256=d8862955c6d74e5846b3f580b1605d2428b11d97a410d86e2fb13e857cd3a744
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(spdlog)

# The UI libraries are compiled apart, without our warning flags
add_library(imgui_ui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${rlimgui_SOURCE_DIR}/rlImGui.cpp"
    "${imgui_toggle_SOURCE_DIR}/imgui_toggle.cpp"
    "${imgui_toggle_SOURCE_DIR}/imgui_toggle_palette.cpp"
    "${imgui_toggle_SOURCE_DIR}/imgui_toggle_renderer.cpp"
)
target_include_directories(imgui_ui SYSTEM PUBLIC
    "${imgui_SOURCE_DIR}"
    "${rlimgui_SOURCE_DIR}"
    "${imgui_filebrowser_SOURCE_DIR}"
    "${imgui_toggle_SOURCE_DIR}"
)
target_link_libraries(imgui_ui PUBLIC raylib)

# Settings shared by the emulator and the tests
add_library(chippie_common INTERFACE)
target_include_directories(chippie_common INTERFACE "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(chippie_common INTERFACE raylib spdlog::spdlog)
# Treat dependency headers as system headers, so warnings only cover our code
foreach(dependency raylib spdlog)
    target_include_directories(chippie_common SYSTEM INTERFACE
        $<TARGET_PROPERTY:${dependency},INTERFACE_INCLUDE_DIRECTORIES>)
endforeach()
if(WIN32)
    # Keep windows.h (pulled in by spdlog) from clashing with raylib names
    target_compile_definitions(chippie_common INTERFACE
        NOGDI NOUSER WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
if(MSVC)
    target_compile_options(chippie_common INTERFACE /utf-8 /W4)
else()
    target_compile_options(chippie_common INTERFACE
        -Wall -Wextra -Wpedantic -Wconversion)
endif()

# ---- Embedded fonts --------------------------------------------------------
# The UI fonts that come with Dear ImGui are turned into headers while building,
# so the program needs no font files
add_executable(binary_to_compressed_c
    "${imgui_SOURCE_DIR}/misc/fonts/binary_to_compressed_c.cpp")
set(font_header_dir "${PROJECT_BINARY_DIR}/generated")
set(font_headers)
foreach(font Roboto-Medium Cousine-Regular)
    set(font_file "${imgui_SOURCE_DIR}/misc/fonts/${font}.ttf")
    string(REPLACE "-" "_" symbol "${font}")
    set(header "${font_header_dir}/${symbol}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${font_header_dir}"
        COMMAND ${CMAKE_COMMAND}
            "-DTOOL=$<TARGET_FILE:binary_to_compressed_c>"
            "-DFONT=${font_file}"
            "-DSYMBOL=${symbol}"
            "-DOUTPUT=${header}"
            -P "${PROJECT_SOURCE_DIR}/cmake/embed_font.cmake"
        DEPENDS binary_to_compressed_c "${font_file}"
            "${PROJECT_SOURCE_DIR}/cmake/embed_font.cmake"
        VERBATIM
    )
    list(APPEND font_headers "${header}")
endforeach()

# ---- Emulator --------------------------------------------------------------
add_executable(chippie-8 src/main.cpp src/ui.cpp ${font_headers})
target_link_libraries(chippie-8 PRIVATE chippie_common imgui_ui)
target_include_directories(chippie-8 SYSTEM PRIVATE "${font_header_dir}")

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

    add_executable(chippie_test test/chippie_test.cpp test/opcode_test.cpp)
    target_link_libraries(chippie_test PRIVATE chippie_common doctest::doctest)
    target_include_directories(chippie_test SYSTEM PRIVATE ${doctest_includes})
    # The tests load ROMs by relative path
    add_test(NAME chippie_test COMMAND chippie_test
             WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/test")
endif()
