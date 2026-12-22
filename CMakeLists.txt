# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
project(Arcadia LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(ARCADIA_VERSION "0.0.0-dev" CACHE STRING "Version shown in Arcadia")

# One static C runtime for Arcadia and everything it pulls in, so the release
# is a single exe with no Visual C++ redistributable needed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# SDL2 for the window and OpenGL context, built statically so Arcadia is a
# single executable.
FetchContent_Declare(SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-2.30.9
    GIT_SHALLOW TRUE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.5
    GIT_SHALLOW TRUE)
FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
# libchdr reads Xbox discs stored as CHD images (xbe.cpp). It brings miniz
# 3.1.2, which Arcadia also uses to unpack emulator releases (install.cpp).
FetchContent_Declare(libchdr
    GIT_REPOSITORY https://github.com/rtissera/libchdr.git
    GIT_TAG 72db197125ab29f1ef3bec4066884ec0e10851c8)
set(CHDR_WANT_TESTS OFF CACHE BOOL "" FORCE)
set(INSTALL_STATIC_LIBS OFF CACHE BOOL "" FORCE)
set(WITH_LZMA_ASM OFF CACHE BOOL "" FORCE)
set(MINIZ_ARCHIVE_APIS ON CACHE BOOL "" FORCE)
set(MINIZ_STDIO ON CACHE BOOL "" FORCE)
FetchContent_Declare(tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG efd80e03356af65c7d4e61c56ffb326b34f8d0f4)
# Parse Kraken profiles with the same library and revision as the emulator.
FetchContent_Declare(yamlcpp
    GIT_REPOSITORY https://github.com/RPCS3/yaml-cpp.git
    GIT_TAG 51a5d623e3fde1f58829a56ba910f1cb33596222)
set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
set(YAML_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(YAML_MSVC_SHARED_RT OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL2 imgui json libchdr tomlplusplus yamlcpp)
target_include_directories(miniz PUBLIC ${libchdr_SOURCE_DIR}/deps/miniz-3.1.2)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL2::SDL2-static)

add_executable(arcadia WIN32
    src/main.cpp
    src/streaming.cpp
    src/streaming-tiles.cpp
    src/app.cpp
    src/console.cpp
    src/console-settings.cpp
    src/install.cpp
    src/archive.cpp
    src/download-limits.cpp
    src/launcher-update.cpp
    src/cpu.cpp
    src/library.cpp
    src/nintendo-disc.cpp
    src/playstation-disc.cpp
    src/wiiu-game.cpp
    src/xbe.cpp
    src/covers.cpp
    src/catalog.cpp
    src/http.cpp
    src/sha256.cpp
    src/process.cpp
    src/settings-host.cpp
    src/emulator-settings.cpp
    src/settings-config.cpp
    src/paths.cpp
    src/artwork.cpp
    src/desk.cpp
    src/browser.cpp
    src/game_details.cpp
    src/ui.cpp)
target_compile_definitions(arcadia PRIVATE ARCADIA_VERSION="${ARCADIA_VERSION}")
target_link_libraries(arcadia PRIVATE imgui SDL2::SDL2main nlohmann_json::nlohmann_json chdr-static miniz tomlplusplus::tomlplusplus yaml-cpp::yaml-cpp)
if(WIN32)
    enable_language(RC)
    option(ARCADIA_ISOLATED_PREVIEW "Use only the Windows preview directory for launcher data" OFF)
    if(ARCADIA_ISOLATED_PREVIEW)
        target_compile_definitions(arcadia PRIVATE ARCADIA_ISOLATED_PREVIEW=1)
    endif()
    target_sources(arcadia PRIVATE design/arcadia.rc src/power-on.cpp src/streaming-windows.cpp src/streaming-session.cpp)
    target_link_libraries(arcadia PRIVATE mfuuid dwmapi gdi32 advapi32 iphlpapi ws2_32 crypt32 version)
    target_include_directories(arcadia PRIVATE design)
    target_link_libraries(arcadia PRIVATE xinput9_1_0 winhttp opengl32 shell32 windowscodecs ole32 uuid comdlg32)
    target_compile_definitions(arcadia PRIVATE _WIN32_WINNT=0x0A00 UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(arcadia PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
    endif()
else()
    find_package(CURL REQUIRED)
    find_package(OpenGL REQUIRED)
    target_link_libraries(arcadia PRIVATE CURL::libcurl OpenGL::GL)
endif()

# Console descriptions go next to arcadia.exe.
add_custom_command(TARGET arcadia POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:arcadia>/assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/consoles $<TARGET_FILE_DIR:arcadia>/consoles)
if(WIN32)
    add_custom_command(TARGET arcadia POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/local-profiles/snes.json
            $<TARGET_FILE_DIR:arcadia>/consoles/snes.json)
endif()
if(WIN32)
    install(FILES local-profiles/snes.json DESTINATION consoles)
endif()
install(TARGETS arcadia RUNTIME DESTINATION .)
install(DIRECTORY consoles assets DESTINATION .)
install(FILES LICENSE DESTINATION . RENAME LICENSE.txt)
install(FILES ${yamlcpp_SOURCE_DIR}/LICENSE DESTINATION assets RENAME yaml-cpp-LICENSE.txt)

include(CTest)
if(BUILD_TESTING)
    if(WIN32)
        add_executable(arcadia-mosaic-tests tests/mosaic-launch.cpp src/console.cpp
            src/console-settings.cpp src/paths.cpp src/process.cpp src/install.cpp src/archive.cpp
            src/launcher-update.cpp src/cpu.cpp src/sha256.cpp src/http.cpp src/download-limits.cpp)
        target_compile_definitions(arcadia-mosaic-tests PRIVATE ARCADIA_ISOLATED_PREVIEW
            WIN32_LEAN_AND_MEAN ARCADIA_VERSION="${ARCADIA_VERSION}"
            _WIN32_WINNT=0x0A00 UNICODE _UNICODE NOMINMAX)
        target_link_libraries(arcadia-mosaic-tests PRIVATE nlohmann_json::nlohmann_json miniz
            winhttp shell32 windowscodecs ole32 uuid advapi32 iphlpapi ws2_32 crypt32 version)
        add_custom_command(TARGET arcadia-mosaic-tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:arcadia-mosaic-tests>/consoles
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/local-profiles/snes.json
                $<TARGET_FILE_DIR:arcadia-mosaic-tests>/consoles/snes.json)
        add_custom_command(TARGET arcadia-mosaic-tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:arcadia-mosaic-tests>/assets
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/assets/snes-settings.json
                $<TARGET_FILE_DIR:arcadia-mosaic-tests>/assets/snes-settings.json)
        add_test(NAME mosaic-launch-contract COMMAND arcadia-mosaic-tests)
    endif()
    add_executable(arcadia-streaming-tests tests/streaming.cpp src/streaming-tiles.cpp src/sha256.cpp)
    target_include_directories(arcadia-streaming-tests PRIVATE src)
    add_test(NAME arcadia-streaming COMMAND arcadia-streaming-tests)
    if(WIN32)
        add_executable(arcadia-tv-tests tests/streaming-session.cpp src/streaming-session.cpp src/process.cpp src/paths.cpp)
        target_compile_definitions(arcadia-tv-tests PRIVATE SDL_MAIN_HANDLED NOMINMAX)
        target_link_libraries(arcadia-tv-tests PRIVATE nlohmann_json::nlohmann_json SDL2::SDL2-static shell32 ole32 uuid)
        add_test(NAME arcadia-tv-session COMMAND arcadia-tv-tests)

        # Explicit target only. Never start a system service during unattended CTest.
        add_executable(arcadia-service-check EXCLUDE_FROM_ALL tests/streaming-windows.cpp
            src/streaming-windows.cpp src/streaming-tiles.cpp src/install.cpp src/archive.cpp
            src/launcher-update.cpp src/cpu.cpp src/sha256.cpp
            src/paths.cpp src/process.cpp src/http.cpp src/download-limits.cpp)
        target_compile_definitions(arcadia-service-check PRIVATE _WIN32_WINNT=0x0A00 UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN ARCADIA_VERSION="${ARCADIA_VERSION}")
        target_link_libraries(arcadia-service-check PRIVATE nlohmann_json::nlohmann_json miniz
            winhttp shell32 windowscodecs ole32 uuid advapi32 iphlpapi ws2_32 crypt32 version)
        add_dependencies(arcadia-service-check arcadia)
    endif()
    add_executable(arcadia-offline-tests tests/catalog.cpp src/catalog.cpp src/paths.cpp)
    target_link_libraries(arcadia-offline-tests PRIVATE nlohmann_json::nlohmann_json)
    if(WIN32)
        target_link_libraries(arcadia-offline-tests PRIVATE shell32 ole32 uuid)
        target_compile_definitions(arcadia-offline-tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    if(MSVC)
        target_compile_options(arcadia-offline-tests PRIVATE /utf-8)
    endif()
    add_test(NAME offline-catalog COMMAND arcadia-offline-tests "${CMAKE_CURRENT_SOURCE_DIR}")
    add_executable(arcadia-catalog-tests tests/game-catalog.cpp src/catalog.cpp src/paths.cpp
        src/covers.cpp src/http.cpp src/download-limits.cpp)
    target_compile_definitions(arcadia-catalog-tests PRIVATE ARCADIA_VERSION="${ARCADIA_VERSION}")
    target_link_libraries(arcadia-catalog-tests PRIVATE nlohmann_json::nlohmann_json)
    if(WIN32)
        target_link_libraries(arcadia-catalog-tests PRIVATE winhttp shell32 ole32 uuid)
        target_compile_definitions(arcadia-catalog-tests PRIVATE _WIN32_WINNT=0x0A00 UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    else()
        target_link_libraries(arcadia-catalog-tests PRIVATE CURL::libcurl)
    endif()
    add_test(NAME game-catalog COMMAND arcadia-catalog-tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/game-catalog.json")
    add_test(NAME fullscreen-defaults
        COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/fullscreen-defaults.cmake")
    add_executable(arcadia-config-tests tests/reality-video-config.cpp src/settings-config.cpp)
    target_link_libraries(arcadia-config-tests PRIVATE nlohmann_json::nlohmann_json yaml-cpp::yaml-cpp)
    add_test(NAME reality-video-config
        COMMAND arcadia-config-tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/n64-settings.json")
    add_executable(arcadia-yaml-config-tests tests/yaml-config.cpp src/settings-config.cpp)
    target_link_libraries(arcadia-yaml-config-tests PRIVATE yaml-cpp::yaml-cpp)
    add_test(NAME yaml-config COMMAND arcadia-yaml-config-tests)
    add_executable(arcadia-xml-config-tests tests/xml-config.cpp src/settings-config.cpp)
    target_link_libraries(arcadia-xml-config-tests PRIVATE yaml-cpp::yaml-cpp)
    add_test(NAME xml-config COMMAND arcadia-xml-config-tests)
    add_executable(arcadia-wiiu-game-tests tests/wiiu-game.cpp src/wiiu-game.cpp src/paths.cpp)
    if(WIN32)
        target_link_libraries(arcadia-wiiu-game-tests PRIVATE shell32 ole32 uuid)
        target_compile_definitions(arcadia-wiiu-game-tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME wiiu-game COMMAND arcadia-wiiu-game-tests)
    add_executable(arcadia-console-settings-tests tests/console-settings.cpp src/console-settings.cpp src/settings-config.cpp)
    target_link_libraries(arcadia-console-settings-tests PRIVATE nlohmann_json::nlohmann_json yaml-cpp::yaml-cpp)
    add_test(NAME console-settings COMMAND arcadia-console-settings-tests "${CMAKE_CURRENT_SOURCE_DIR}")
    add_executable(arcadia-download-tests tests/download-limits.cpp src/download-limits.cpp
        src/archive.cpp src/paths.cpp)
    target_link_libraries(arcadia-download-tests PRIVATE miniz)
    if(WIN32)
        target_link_libraries(arcadia-download-tests PRIVATE shell32 ole32 uuid)
        target_compile_definitions(arcadia-download-tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME download-limits COMMAND arcadia-download-tests)
    add_executable(arcadia-update-tests tests/launcher-update.cpp src/launcher-update.cpp src/process.cpp
        src/release-signature.cpp src/paths.cpp third_party/monocypher/monocypher.c
        third_party/monocypher/monocypher-ed25519.c)
    target_include_directories(arcadia-update-tests PRIVATE third_party/monocypher)
    target_link_libraries(arcadia-update-tests PRIVATE nlohmann_json::nlohmann_json)
    if(WIN32)
        target_link_libraries(arcadia-update-tests PRIVATE shell32 ole32 uuid)
        target_compile_definitions(arcadia-update-tests PRIVATE _WIN32_WINNT=0x0A00 UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME launcher-update COMMAND arcadia-update-tests)
    add_executable(arcadia-playstation-disc-tests tests/playstation-disc.cpp src/playstation-disc.cpp src/paths.cpp)
    target_link_libraries(arcadia-playstation-disc-tests PRIVATE chdr-static)
    if(WIN32)
        target_link_libraries(arcadia-playstation-disc-tests PRIVATE shell32 ole32 uuid)
        target_compile_definitions(arcadia-playstation-disc-tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME playstation-disc COMMAND arcadia-playstation-disc-tests)
endif()
