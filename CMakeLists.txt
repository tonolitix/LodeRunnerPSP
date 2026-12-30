cmake_minimum_required(VERSION 2.6)

if(NOT DEFINED ENV{PSPDEV})
  message(WARNING "PSPDEV environment variable is not set. Build will likely fail unless the PSPSDK toolchain file is already configured.")
endif()

set(CMAKE_TOOLCHAIN_FILE "$ENV{PSPDEV}/psp/share/pspdev.cmake" CACHE PATH "toolchain")

project(LodeRunnerPSP C)

set(PSP_EBOOT_TITLE "Lode Runner PSP")
set(PSP_FW_VERSION 500)

include("${PSPSDK}/psp.cmake" OPTIONAL)
include_directories(${PSPDEV}/psp/include)

set(SOURCES
    src/main.c
    src/game.c
    src/render.c
    src/levels.c
)

add_executable(loderunner ${SOURCES})

target_link_libraries(loderunner
    pspgu
    pspge
    pspdisplay
    pspctrl
    psppower
    pspdebug
    pspkernel
    psprtc
    m
)

create_pbp_file(
    TARGET loderunner
    ICON_PATH NULL
    BACKGROUND_PATH NULL
    PREVIEW_PATH NULL
    TITLE "Lode Runner PSP"
    VERSION 01.00
)
