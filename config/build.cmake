set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BC_SANITIZE "Enable address/undefined-behavior sanitizers" OFF)
option(BC_BUILD_APP "Build the SDL application with externally supplied game data" OFF)
option(BC_LICHESS "Build Lichess online play when libcurl is available" ON)

set(BC_DATA_DIR "" CACHE PATH "Prepared game data directory outside this repository")

if(MSVC)
    add_compile_options(/utf-8 /UNDEBUG)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    add_compile_options(-Wall -Wextra -Wpedantic)
    # Keep assertion-based checks active in Release builds.
    add_compile_options(-UNDEBUG)

    if(BC_SANITIZE)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

if(BC_BUILD_APP)
    if(NOT BC_DATA_DIR)
        message(FATAL_ERROR "BC_BUILD_APP requires -DBC_DATA_DIR=/path/to/prepared-data. Original game data is not included.")
    endif()

    get_filename_component(BC_DATA_DIR "${BC_DATA_DIR}" REALPATH BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

    foreach(input assets.hpp original.hpp bitmap_fonts.hpp animation_data.hpp animation_pixels.bin opening_book.bin)
        if(NOT EXISTS "${BC_DATA_DIR}/${input}")
            message(FATAL_ERROR "BC_DATA_DIR is incomplete: missing ${input}. See docs/DATA.md.")
        endif()
    endforeach()

    if(NOT IS_DIRECTORY "${BC_DATA_DIR}/assets")
        message(FATAL_ERROR "BC_DATA_DIR is incomplete: missing assets/. See docs/DATA.md.")
    endif()

    find_package(SDL3 3.4 REQUIRED CONFIG)
    find_package(Threads REQUIRED)
endif()
