add_library(board_ui STATIC
    src/features/board/SetupUI.cpp
    src/features/board/hint_outline.cpp
)

target_include_directories(board_ui PUBLIC src)
target_link_libraries(board_ui PUBLIC recovered_core)

add_library(pgn_export STATIC
    src/features/pgn/PGNExport.cpp
    src/features/pgn/PGNImport.cpp
)
target_include_directories(pgn_export PUBLIC src)
target_link_libraries(pgn_export PUBLIC recovered_core)

add_library(gif_writer STATIC src/features/gif/GIFWriter.cpp)
target_include_directories(gif_writer PUBLIC src)

if(BC_BUILD_APP)
    add_library(sdl_ui STATIC
        src/core/FileDialog.cpp
        src/core/MacBitmapFont.cpp
        src/core/QuickDrawControl.cpp
        src/core/ResourceDialog.cpp
        src/core/SDLHelpers.cpp
        src/core/TextDialog.cpp
    )

    target_include_directories(sdl_ui PUBLIC src)
    target_link_libraries(sdl_ui PUBLIC
        presentation
        SDL3::SDL3
    )

    add_library(animation_host STATIC
        src/features/animation/AnimationHost.cpp
        "${BC_DATA_DIR}/animation_data.hpp"
    )

    target_include_directories(animation_host PUBLIC src)
    target_link_libraries(animation_host
        PUBLIC
            recovered_core
            SDL3::SDL3
        PRIVATE
            presentation
    )

    add_library(computer_player STATIC src/features/computer/ComputerPlayer.cpp)
    target_include_directories(computer_player PUBLIC src)
    target_link_libraries(computer_player
        PUBLIC
            recovered_core
            Threads::Threads
        PRIVATE
            presentation
    )

    add_library(modem_host STATIC src/features/modem/ModemHost.cpp)
    target_include_directories(modem_host PUBLIC src)
    target_link_libraries(modem_host PUBLIC
        recovered_core
        Threads::Threads
    )
endif()
