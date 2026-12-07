add_executable(setup_board_check tests/game/SetupBoardCheck.cpp)
target_link_libraries(setup_board_check PRIVATE recovered_core)
add_test(NAME setup_board_recovery COMMAND setup_board_check)

add_executable(save_game_check tests/game/SaveGameCheck.cpp)
target_link_libraries(save_game_check PRIVATE recovered_core native_files)
add_test(NAME save_game_recovery COMMAND save_game_check)

add_executable(search_moves_check tests/game/SearchMovesCheck.cpp)
target_link_libraries(search_moves_check PRIVATE recovered_core)
add_test(NAME search_moves_recovery COMMAND search_moves_check)

add_executable(evaluation_check tests/game/EvaluationCheck.cpp)
target_link_libraries(evaluation_check PRIVATE recovered_core)
add_test(NAME evaluation_recovery COMMAND evaluation_check)

add_executable(search_check tests/game/SearchCheck.cpp)
target_link_libraries(search_check PRIVATE recovered_core)
add_test(NAME search_recovery COMMAND search_check)

add_executable(time_control_check tests/game/TimeControlCheck.cpp)
target_link_libraries(time_control_check PRIVATE recovered_core)
add_test(NAME time_control_recovery COMMAND time_control_check)

add_executable(game_check tests/game/GameCheck.cpp)
target_link_libraries(game_check PRIVATE recovered_core)
add_test(NAME game_recovery COMMAND game_check)

add_executable(adjudication_check tests/game/AdjudicationCheck.cpp)
target_link_libraries(adjudication_check PRIVATE recovered_core)
add_test(NAME adjudication_recovery COMMAND adjudication_check)

if(NOT WIN32)
    add_executable(modem_session_test tests/management/ModemSessionTest.cpp)
    target_compile_definitions(modem_session_test PRIVATE
        _XOPEN_SOURCE=600
        _DEFAULT_SOURCE
    )
    target_link_libraries(modem_session_test PRIVATE recovered_core)
    add_test(NAME modem_session_recovery COMMAND modem_session_test)
endif()

add_executable(modem_protocol_test tests/management/ModemProtocolTest.cpp)
target_link_libraries(modem_protocol_test PRIVATE recovered_core)
add_test(NAME modem_protocol_recovery COMMAND modem_protocol_test)

add_executable(lichess_protocol_check tests/management/LichessProtocolCheck.cpp)
target_link_libraries(lichess_protocol_check PRIVATE lichess_protocol)
add_test(NAME lichess_protocol COMMAND lichess_protocol_check)

if(TARGET lichess_client AND NOT WIN32)
    add_executable(lichess_client_check tests/management/LichessClientCheck.cpp)
    target_link_libraries(lichess_client_check PRIVATE lichess_client)
    add_test(NAME lichess_client COMMAND lichess_client_check)
endif()

add_executable(hint_outline_check tests/drawing/HintOutlineCheck.cpp)
target_link_libraries(hint_outline_check PRIVATE board_ui)
add_test(NAME hint_outline_recovery COMMAND hint_outline_check)

add_executable(setup_ui_check tests/ui/SetupUICheck.cpp)
target_link_libraries(setup_ui_check PRIVATE board_ui)
add_test(NAME setup_ui_recovery COMMAND setup_ui_check)

add_executable(pgn_export_check tests/util/PGNExportCheck.cpp)
target_link_libraries(pgn_export_check PRIVATE pgn_export)
add_test(NAME pgn_export COMMAND pgn_export_check)

add_executable(pgn_import_check tests/util/PGNImportCheck.cpp)
target_link_libraries(pgn_import_check PRIVATE pgn_export)
add_test(NAME pgn_import COMMAND pgn_import_check)

add_executable(gif_writer_check tests/util/GIFWriterCheck.cpp)
target_link_libraries(gif_writer_check PRIVATE gif_writer)
add_test(NAME gif_writer COMMAND gif_writer_check)

add_executable(animation_check tests/drawing/AnimationCheck.cpp)
target_link_libraries(animation_check PRIVATE recovered_core)
add_test(NAME animation_runtime COMMAND animation_check)

add_executable(animation_mate_test tests/drawing/AnimationMateTest.cpp)
target_link_libraries(animation_mate_test PRIVATE recovered_core)
add_test(NAME animation_checkmate COMMAND animation_mate_test)

add_executable(animation_plan_test tests/drawing/AnimationPlanTest.cpp)
target_link_libraries(animation_plan_test PRIVATE recovered_core)
add_test(NAME animation_graphs COMMAND animation_plan_test)

add_executable(core_check src/game/RecoveredCore.cpp)
target_compile_definitions(core_check PRIVATE BC_SELF_TEST)
add_test(NAME recovered_core COMMAND core_check)

add_executable(board_check tests/game/BoardCheck.cpp)
target_link_libraries(board_check PRIVATE recovered_core)
add_test(NAME board_recovery COMMAND board_check)

if(BC_BUILD_APP)
    add_executable(computer_player_check tests/management/ComputerPlayerCheck.cpp)
    target_link_libraries(computer_player_check PRIVATE computer_player)
    add_test(NAME computer_player_recovery COMMAND computer_player_check)

    add_executable(book_check tests/game/BookCheck.cpp)
    target_link_libraries(book_check PRIVATE recovered_core)
    if(MINGW)
        target_link_options(book_check PRIVATE -municode)
    endif()
    add_test(NAME original_book COMMAND book_check "${BC_DATA_DIR}/opening_book.bin")

    add_executable(resource_dialog_check tests/ui/resource_dialog_check.cpp)
    target_link_libraries(resource_dialog_check PRIVATE sdl_ui)
    add_test(NAME resource_dialog_recovery COMMAND resource_dialog_check)
    set_tests_properties(resource_dialog_recovery PROPERTIES
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software"
    )

    add_executable(cursor_check tests/ui/CursorCheck.cpp)
    target_link_libraries(cursor_check PRIVATE sdl_ui)
    add_test(NAME cursor_resources COMMAND cursor_check "${BC_DATA_DIR}")
    set_tests_properties(cursor_resources PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")

    add_executable(launch_screen_check
        tests/drawing/LaunchScreenCheck.cpp
        src/drawing/LaunchScreen.cpp
    )
    target_link_libraries(launch_screen_check PRIVATE sdl_platform)
    add_test(NAME launch_screen
        COMMAND launch_screen_check "${BC_DATA_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/launch.png"
    )
    set_tests_properties(launch_screen PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")

    add_executable(presentation_check tests/drawing/PresentationCheck.cpp)
    target_link_libraries(presentation_check PRIVATE presentation)
    add_test(NAME presentation_recovery COMMAND presentation_check)

    add_test(NAME animation_integration COMMAND battlechess --data "${BC_DATA_DIR}" --animation-check)
    add_test(NAME native_smoke
        COMMAND battlechess --data "${BC_DATA_DIR}" --smoke --check-assets
            --screenshot "${CMAKE_CURRENT_BINARY_DIR}/smoke.png"
    )

    set_tests_properties(animation_integration native_smoke PROPERTIES
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;SDL_RENDER_DRIVER=software"
    )
endif()
