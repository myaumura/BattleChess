cmake_minimum_required(VERSION 3.20)
project(BattleChessRecompilation LANGUAGES CXX)

include(config/build.cmake)
include(lib/targets.cmake)

include(CTest)
if(BC_BUILD_APP OR BUILD_TESTING)
    include(src/targets.cmake)
endif()

if(BC_BUILD_APP)
    add_executable(battlechess
        src/main.cpp
        src/core/Application.cpp
        src/core/ApplicationChecks.cpp
        src/core/ApplicationGame.cpp
        src/core/ApplicationRender.cpp
        src/core/ApplicationUI.cpp
        src/core/GameSession.cpp
        src/features/gif/ApplicationRecord.cpp
        "${BC_DATA_DIR}/assets.hpp"
    )
    target_include_directories(battlechess PRIVATE src)
    target_link_libraries(battlechess PRIVATE
        sdl_ui
        board_ui
        animation_host
        computer_player
        modem_host
        pgn_export
        gif_writer
        recovered_core
        presentation
        SDL3::SDL3
    )
    configure_file(resources/icon.png "${CMAKE_CURRENT_BINARY_DIR}/battlechess-icon.png" COPYONLY)
endif()

if(BUILD_TESTING)
    include(tests/targets.cmake)
endif()
