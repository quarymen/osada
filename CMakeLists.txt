cmake_minimum_required(VERSION 3.18)
project(ZoneEngine LANGUAGES C CXX)

# --- Lua 5.4 (vendored) + sol2 (header-only) ---
file(GLOB LUA_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua/*.c")
add_library(lua STATIC ${LUA_SOURCES})
target_include_directories(lua PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua")
if(UNIX)
    target_link_libraries(lua PUBLIC ${CMAKE_DL_LIBS} m)
endif()
add_library(sol2 INTERFACE)
target_include_directories(sol2 INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sol2/include")

add_executable(zone-engine src/main.cpp src/lua_host.cpp src/lua_world.cpp)
target_link_libraries(zone-engine PRIVATE lua sol2)
target_compile_features(zone-engine PRIVATE cxx_std_17)
set_target_properties(zone-engine PROPERTIES CXX_EXTENSIONS OFF)
find_package(OpenGL REQUIRED)
target_link_libraries(zone-engine PRIVATE OpenGL::GL)

if(APPLE)
    enable_language(OBJCXX)
    target_sources(zone-engine PRIVATE src/platform_mac.mm)
    set_target_properties(zone-engine PROPERTIES OBJCXX_STANDARD 17)
    find_library(COCOA Cocoa REQUIRED)
    target_link_libraries(zone-engine PRIVATE ${COCOA})
    install(PROGRAMS Start.command DESTINATION .)
else()
    target_sources(zone-engine PRIVATE src/platform_sdl.cpp)
    if(WIN32)
        find_package(SDL2 CONFIG REQUIRED)
        find_package(SDL2_ttf CONFIG REQUIRED)
        target_compile_definitions(zone-engine PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        if(MSVC)
            target_compile_options(zone-engine PRIVATE /utf-8)
        endif()
        target_link_libraries(zone-engine PRIVATE SDL2::SDL2 SDL2_ttf::SDL2_ttf)
        add_custom_command(TARGET zone-engine POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE:SDL2_ttf::SDL2_ttf>
                $<TARGET_FILE_DIR:zone-engine>
            VERBATIM)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SDL REQUIRED IMPORTED_TARGET sdl2 SDL2_ttf)
        target_link_libraries(zone-engine PRIVATE PkgConfig::SDL)
    endif()
endif()

add_custom_command(TARGET zone-engine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:zone-engine>/assets"
    VERBATIM)
# Lua-контент: уровни, самотесты и плагины нужны рядом с бинарником.
add_custom_command(TARGET zone-engine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/levels" "$<TARGET_FILE_DIR:zone-engine>/levels"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts" "$<TARGET_FILE_DIR:zone-engine>/scripts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins" "$<TARGET_FILE_DIR:zone-engine>/plugins"
    VERBATIM)
# --- Юнит-тесты (Шаг 6): Catch2 amalgamated ---
enable_testing()
add_executable(unit_tests tests/unit/test_core.cpp third_party/catch2/catch_amalgamated.cpp src/lua_host.cpp)
target_include_directories(unit_tests PRIVATE third_party/catch2 third_party/sol2/include src)
target_compile_features(unit_tests PRIVATE cxx_std_17)
target_link_libraries(unit_tests PRIVATE lua sol2)
add_test(NAME unit COMMAND unit_tests)

install(TARGETS zone-engine RUNTIME DESTINATION .)
install(DIRECTORY assets levels scripts plugins DESTINATION .)
install(FILES CREDITS.md README.md DESTINATION .)
if(WIN32)
    install(FILES $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE:SDL2_ttf::SDL2_ttf> DESTINATION .)
endif()
