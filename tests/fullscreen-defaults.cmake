# SPDX-License-Identifier: GPL-2.0-or-later
# Read the shipped descriptors. The native settings have different spelling,
# casing and value formats in each emulator.
function(check_fullscreen id file section assignment)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/../consoles/${id}.json" descriptor)
    string(JSON profile GET "${descriptor}" initial_files "${file}")
    string(FIND "\n${profile}\n" "\n[${section}]\n${assignment}\n" match)
    if(match EQUAL -1)
        message(FATAL_ERROR "${id} must start fullscreen with a fresh ${file}")
    endif()
endfunction()

check_fullscreen(dreamcast emu.cfg window "fullscreen = yes")
check_fullscreen(n64 reality.cfg Video-Reality "Fullscreen = True")
check_fullscreen(ps1 scarab.cfg Video-Scarab "Fullscreen = True")
check_fullscreen(saturn Titan.toml Video "FullScreen = true")
check_fullscreen(xbox coppermine.toml display.window "fullscreen_on_startup = true")
check_fullscreen(gamecube Config/Gekko.ini Display "Fullscreen = True")
check_fullscreen(wii Config/Gekko.ini Display "Fullscreen = True")
check_fullscreen(ps2 inis/Wyvern.ini UI "StartFullscreen = true")

# Kraken's config.yml is YAML: Miscellaneous holds the setting, two spaces in.
file(READ "${CMAKE_CURRENT_LIST_DIR}/../consoles/ps3.json" ps3_descriptor)
string(JSON ps3_profile GET "${ps3_descriptor}" initial_files "config/config.yml")
string(FIND "\n${ps3_profile}\n" "\nMiscellaneous:\n  Start games in fullscreen mode: true\n" ps3_match)
if(ps3_match EQUAL -1)
    message(FATAL_ERROR "ps3 must start fullscreen with a fresh config/config.yml")
endif()
