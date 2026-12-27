cmake_minimum_required(VERSION 3.16)
project(mall_outbreak VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL2 REQUIRED)
find_package(SDL2_mixer QUIET)

set(SOURCES
    src/main.cpp
)

if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    add_executable(mall_outbreak WIN32 ${SOURCES})
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/uwp/Package.appxmanifest
        ${CMAKE_CURRENT_BINARY_DIR}/Package.appxmanifest
        COPYONLY
    )
    file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/uwp/Assets DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
else()
    add_executable(mall_outbreak ${SOURCES})
endif()

target_include_directories(mall_outbreak PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SDL2_INCLUDE_DIRS}
)

if(TARGET SDL2::SDL2)
    target_link_libraries(mall_outbreak PRIVATE
        $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
        SDL2::SDL2
    )
else()
    target_link_libraries(mall_outbreak PRIVATE ${SDL2_LIBRARIES})
endif()

if(TARGET SDL2_mixer::SDL2_mixer)
    target_compile_definitions(mall_outbreak PRIVATE MALL_HAS_SDL2_MIXER=1)
    target_link_libraries(mall_outbreak PRIVATE SDL2_mixer::SDL2_mixer)
endif()

if(MSVC)
    target_compile_options(mall_outbreak PRIVATE /W4)
else()
    target_compile_options(mall_outbreak PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING AND NOT CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    add_executable(mall_outbreak_tests tests/smoke_test.cpp)
    target_include_directories(mall_outbreak_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_smoke COMMAND mall_outbreak_tests)

    add_executable(mall_outbreak_horde_tests tests/horde_test.cpp)
    target_include_directories(mall_outbreak_horde_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_horde_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_horde_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_horde COMMAND mall_outbreak_horde_tests)

    add_executable(mall_outbreak_clock_cases_tests tests/clock_cases_test.cpp)
    target_include_directories(mall_outbreak_clock_cases_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_clock_cases_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_clock_cases_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_clock_cases COMMAND mall_outbreak_clock_cases_tests)

    add_executable(mall_outbreak_wings_weapons_tests tests/wings_weapons_test.cpp)
    target_include_directories(mall_outbreak_wings_weapons_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_wings_weapons_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_wings_weapons_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_wings_weapons COMMAND mall_outbreak_wings_weapons_tests)

    add_executable(mall_outbreak_wave4_tunnels_evolutions_tests tests/wave4_tunnels_evolutions_test.cpp)
    target_include_directories(mall_outbreak_wave4_tunnels_evolutions_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_wave4_tunnels_evolutions_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_wave4_tunnels_evolutions_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_wave4_tunnels_evolutions COMMAND mall_outbreak_wave4_tunnels_evolutions_tests)

    add_executable(mall_outbreak_wave5_blenders_vehicles_tests tests/wave5_blenders_vehicles_test.cpp)
    target_include_directories(mall_outbreak_wave5_blenders_vehicles_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_wave5_blenders_vehicles_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_wave5_blenders_vehicles_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_wave5_blenders_vehicles COMMAND mall_outbreak_wave5_blenders_vehicles_tests)

    add_executable(mall_outbreak_wave6_scoops_escorts_tests tests/wave6_scoops_escorts_test.cpp)
    target_include_directories(mall_outbreak_wave6_scoops_escorts_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_wave6_scoops_escorts_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_wave6_scoops_escorts_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_wave6_scoops_escorts COMMAND mall_outbreak_wave6_scoops_escorts_tests)

    add_executable(mall_outbreak_xbox_cert_tests tests/xbox_cert_test.cpp)
    target_include_directories(mall_outbreak_xbox_cert_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_xbox_cert_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_xbox_cert_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_xbox_cert COMMAND mall_outbreak_xbox_cert_tests)

    add_executable(mall_outbreak_photography_tests tests/photography_test.cpp)
    target_include_directories(mall_outbreak_photography_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_photography_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_photography_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_photography COMMAND mall_outbreak_photography_tests)

    add_executable(mall_outbreak_audio_menus_polish_tests tests/audio_menus_polish_test.cpp)
    target_include_directories(mall_outbreak_audio_menus_polish_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${SDL2_INCLUDE_DIRS}
    )
    target_compile_definitions(mall_outbreak_audio_menus_polish_tests PRIVATE SDL_MAIN_HANDLED)
    if(TARGET SDL2::SDL2)
        target_link_libraries(mall_outbreak_audio_menus_polish_tests PRIVATE SDL2::SDL2)
    else()
        target_link_libraries(mall_outbreak_audio_menus_polish_tests PRIVATE ${SDL2_LIBRARIES})
    endif()
    if(MSVC)
        target_compile_options(mall_outbreak_audio_menus_polish_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_audio_menus_polish_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_audio_menus_polish COMMAND mall_outbreak_audio_menus_polish_tests)

    add_executable(mall_outbreak_achievements_tests tests/achievements_test.cpp)
    target_include_directories(mall_outbreak_achievements_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(mall_outbreak_achievements_tests PRIVATE /W4)
    else()
        target_compile_options(mall_outbreak_achievements_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME mall_outbreak_achievements COMMAND mall_outbreak_achievements_tests)
endif()
