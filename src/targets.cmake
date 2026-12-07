add_library(board_ui STATIC
    src/ui/SetupUI.cpp
    src/drawing/HintOutline.cpp
)

target_include_directories(board_ui PUBLIC src)
target_link_libraries(board_ui PUBLIC recovered_core)

add_library(pgn_export STATIC
    src/util/PGNExport.cpp
    src/util/PGNImport.cpp
)
target_include_directories(pgn_export PUBLIC src)
target_link_libraries(pgn_export PUBLIC recovered_core)

add_library(gif_writer STATIC src/util/GIFWriter.cpp)
target_include_directories(gif_writer PUBLIC src)
target_link_libraries(gif_writer PUBLIC native_files)

add_library(lichess_protocol STATIC
    src/features/lichess/LichessProtocol.cpp
    src/features/lichess/Json.cpp
)
target_link_libraries(lichess_protocol PUBLIC pgn_export)

if(BC_LICHESS)
    find_package(CURL QUIET)
    if(CURL_FOUND)
        find_package(Threads REQUIRED)
        add_library(lichess_client STATIC src/features/lichess/LichessClient.cpp)
        target_include_directories(lichess_client PUBLIC src)
        target_link_libraries(lichess_client PRIVATE CURL::libcurl Threads::Threads)
    else()
        message(STATUS "libcurl not found: building without Lichess online play")
    endif()
endif()

if(BC_BUILD_APP)
    add_library(sdl_platform STATIC
        src/system/SDLHelpers.cpp
        src/system/TextureRenderer.cpp
    )
    target_include_directories(sdl_platform PUBLIC src)
    target_link_libraries(sdl_platform PUBLIC SDL3::SDL3)

    add_library(sdl_ui STATIC
        src/ui/MacCursor.cpp
        src/ui/components/MacBitmapFont.cpp
        src/ui/components/QuickDrawControl.cpp
        src/ui/components/ResourceDialog.cpp
    )

    target_include_directories(sdl_ui PUBLIC src)
    target_link_libraries(sdl_ui PUBLIC
        presentation
        sdl_platform
    )

    add_library(animation_host STATIC
        src/audio/AnimationAudio.cpp
        src/drawing/AnimationHost.cpp
        src/drawing/AnimationRenderer.cpp
        src/features/idle/IdleAnimator.cpp
        "${BC_DATA_DIR}/animation_data.hpp"
    )

    target_include_directories(animation_host PUBLIC src)
    target_link_libraries(animation_host
        PUBLIC
            recovered_core
            SDL3::SDL3
        PRIVATE
            presentation
            sdl_platform
    )

    add_library(computer_player STATIC src/management/ComputerPlayer.cpp)
    target_include_directories(computer_player PUBLIC src)
    target_link_libraries(computer_player
        PUBLIC
            recovered_core
            Threads::Threads
        PRIVATE
            presentation
    )

    add_library(modem_host STATIC src/management/ModemHost.cpp)
    target_include_directories(modem_host PUBLIC src)
    target_link_libraries(modem_host PUBLIC
        recovered_core
        Threads::Threads
    )
endif()
