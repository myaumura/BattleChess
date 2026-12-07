cmake_minimum_required(VERSION 3.20)
project(BattleChessRecompilation LANGUAGES CXX)

include(config/build.cmake)
include(src/game/targets.cmake)

include(CTest)
if(BC_BUILD_APP OR BUILD_TESTING)
    include(src/targets.cmake)
endif()

if(BC_BUILD_APP)
    add_executable(battlechess
        src/main.cpp
        src/core/Application.cpp
        src/core/ApplicationChecks.cpp
        src/actions/ApplicationFiles.cpp
        src/game/ApplicationGame.cpp
        src/entity/GameSession.cpp
        src/ui/ApplicationDialogs.cpp
        src/ui/ApplicationPanel.cpp
        src/interface/ApplicationInput.cpp
        src/actions/ApplicationMenus.cpp
        src/drawing/ApplicationRender.cpp
        src/interface/FileDialog.cpp
        src/object/GameTextures.cpp
        src/drawing/LaunchScreen.cpp
        src/ui/TextDialog.cpp
        src/actions/ApplicationRecord.cpp
        "${BC_DATA_DIR}/assets.hpp"
    )
    target_include_directories(battlechess PRIVATE src)
    target_link_libraries(battlechess PRIVATE
        sdl_ui
        board_ui
        animation_host
        sdl_platform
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
