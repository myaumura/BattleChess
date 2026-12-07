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
        src/ui/MoveList.cpp
        src/ui/MenuBar.cpp
        src/interface/ApplicationInput.cpp
        src/actions/ApplicationMenus.cpp
        src/drawing/ApplicationRender.cpp
        src/drawing/BoardLayout.cpp
        src/drawing/BoardRenderer.cpp
        src/drawing/FigureRenderer.cpp
        src/interface/FileDialog.cpp
        src/object/GameTextures.cpp
        src/drawing/LaunchScreen.cpp
        src/ui/TextDialog.cpp
        src/actions/ApplicationRecord.cpp
        src/features/lichess/ApplicationLichess.cpp
        src/features/lichess/LichessLobbyUI.cpp
        src/features/lichess/LichessConnection.cpp
        src/features/lichess/LichessState.cpp
        src/features/lichess/LichessToken.cpp
        src/native/SavedGame.cpp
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
        lichess_protocol
        pgn_export
        gif_writer
        recovered_core
        presentation
        SDL3::SDL3
    )
    if(TARGET lichess_client)
        target_link_libraries(battlechess PRIVATE lichess_client)
        target_compile_definitions(battlechess PRIVATE BC_HAVE_LICHESS=1)
        if(APPLE)
            target_link_libraries(battlechess PRIVATE "-framework Security" "-framework CoreFoundation")
        endif()
    endif()
    configure_file(resources/icon.png "${CMAKE_CURRENT_BINARY_DIR}/battlechess-icon.png" COPYONLY)
endif()

if(BUILD_TESTING)
    include(tests/targets.cmake)
endif()
