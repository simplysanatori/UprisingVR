# Uprising VR: a second program from Azahar VR's libraries, for Kid Icarus: Uprising only.
if (NOT ENABLE_QT OR NOT ENABLE_FRAME_XR OR NOT (LINUX OR WIN32 OR ANDROID))
    message(FATAL_ERROR "ENABLE_UPRISING_VR needs ENABLE_QT, ENABLE_FRAME_XR and Linux, Windows or Android")
endif()
if (ANDROID AND NOT AZAHARVR_QUEST)
    message(FATAL_ERROR "Uprising VR on Android needs AZAHARVR_QUEST")
endif()
if (WIN32 AND NOT AZAHARVR_PC)
    message(FATAL_ERROR "Uprising VR on Windows needs AZAHARVR_PC: it looks for Azahar VR's folder")
endif()

# What the program does before the shared code takes over. No Qt.
add_library(uprising_vr_core STATIC
    cheats/own_cheats.cpp
    cheats/own_cheats.h
    data/azahar_copy.cpp
    data/azahar_copy.h
    data/settings_part.cpp
    data/settings_part.h
    display/values.cpp
    display/values.h
    display/webcam_list.cpp
    display/webcam_list.h
    identity.h
    instance_lock.cpp
    instance_lock.h
    launcher/azahar_config.cpp
    launcher/azahar_config.h
    launcher/game_check.cpp
    launcher/game_check.h
    launcher/game_finder.cpp
    launcher/game_finder.h
    launcher/own_start.cpp
    launcher/own_start.h
    launcher/page_process.cpp
    launcher/page_process.h
    launcher/start_flow.cpp
    launcher/start_flow.h
    one_screen/aim/aimer.cpp
    one_screen/aim/aimer.h
    one_screen/aim/hands.cpp
    one_screen/aim/hands.h
    one_screen/aim/reticle.h
    one_screen/aim/values.cpp
    one_screen/aim/values.h
    one_screen/hud/battle_plan.cpp
    one_screen/hud/battle_plan.h
    one_screen/hud/dim.cpp
    one_screen/hud/dim.h
    one_screen/hud/make_room.cpp
    one_screen/hud/make_room.h
    one_screen/hud/places.cpp
    one_screen/hud/places.h
    one_screen/hud/pointer_moved.h
    one_screen/hud/power_tap.cpp
    one_screen/hud/power_tap.h
    one_screen/hud/shown_parts.cpp
    one_screen/hud/shown_parts.h
    one_screen/menus/layouts.cpp
    one_screen/menus/layouts.h
    one_screen/menus/layouts_lists.cpp
    one_screen/menus/layouts_match.cpp
    one_screen/menus/layouts_questions.cpp
    one_screen/menus/layouts_results.cpp
    one_screen/menus/layouts_rooms.cpp
    one_screen/menus/layouts_street.cpp
    one_screen/menus/pages.cpp
    one_screen/menus/pages.h
    one_screen/menus/pointer.cpp
    one_screen/menus/pointer.h
    one_screen/shape/hud_place.cpp
    one_screen/shape/hud_place.h
    one_screen/shape/picture_shape.cpp
    one_screen/shape/picture_shape.h
    one_screen/shape/view_angle.cpp
    one_screen/shape/view_angle.h
    one_screen/ways/way_values.cpp
    one_screen/ways/way_values.h
    one_screen/ways/ways.cpp
    one_screen/ways/ways.h
    platform.cpp
    platform.h
    read_number.h
    play/code.cpp
    play/code.h
    play/dodge.cpp
    play/dodge.h
    play/one_eye.cpp
    play/one_eye.h
    play/values.h
    refresh/game_code.cpp
    refresh/game_code.h
    refresh/pace.h
    refresh/patch.h
    shaders/gently.cpp
    shaders/gently.h
    shaders/prepared.cpp
    shaders/prepared.h
    standalone.cpp
    standalone.h
)
target_link_libraries(uprising_vr_core PUBLIC citra_common citra_core PRIVATE frame_xr fmt)
if (WIN32)
    target_link_libraries(uprising_vr_core PRIVATE ole32 shell32 uuid) # shortcuts (platform.cpp)
endif()

# The menu: its look, and what it has for each way to play. No emulator in it, so its pages can be
# drawn without one (menu/dump.cpp).
add_library(uprising_vr_menu STATIC
    display/rows.cpp
    display/rows.h
    look/colours.h
    look/look.cpp
    look/look.h
    look/look_fonts.h
    look/paint.cpp
    look/paint.h
    menu/about.cpp
    menu/about.h
    menu/aim_rows.cpp
    menu/controls.cpp
    menu/controls.h
    menu/general_rows.cpp
    menu/place_rows.cpp
    menu/main_page.cpp
    menu/menu.h
    menu/play_rows.cpp
    menu/reticle.cpp
    menu/reticle.h
    menu/rooms_page.cpp
    menu/rows.cpp
    one_screen/prompts/prompts.cpp
    one_screen/prompts/prompts.h
    one_screen/prompts/sheets.cpp
    window/message.cpp
    window/message.h
    window/pad_gate.h
    window/place.cpp
    window/place.h
    window/stats_card.cpp
    window/stats_card.h
    window/quiet.cpp
    window/quiet.h
    window/room_words.cpp
    window/room_words.h
    rooms/room_code.cpp
    rooms/room_code.h
    rooms/router_words.cpp
    rooms/router_words.h
)
target_link_libraries(uprising_vr_menu PUBLIC frame_xr_menu PRIVATE citra_common)

# The lists of the game's shaders, and what puts them together from the player's game.
add_library(uprising_vr_shaders STATIC
    shaders/game_files.cpp
    shaders/game_files.h
    shaders/lists.cpp
    shaders/shader_list.cpp
    shaders/shader_list.h
)
target_link_libraries(uprising_vr_shaders PUBLIC video_core citra_core citra_common vulkan-headers PRIVATE fmt)
include(${PROJECT_SOURCE_DIR}/CMakeModules/EmbedBytes.cmake)
embed_bytes(uprising_vr_shaders shader_lists.inc
    kEurope ${CMAKE_CURRENT_SOURCE_DIR}/shaders/lists/europe.shaders
    kAmerica ${CMAKE_CURRENT_SOURCE_DIR}/shaders/lists/america.shaders)

# On Android the program is a library (libuprising_vr.so) that android/uprising's activity runs.
if (ANDROID)
    add_library(uprising_vr SHARED android/app.cpp android/app.h)
else()
    add_executable(uprising_vr)
endif()
target_sources(uprising_vr PRIVATE
    cheats/app.cpp
    cheats/app.h
    display/app.cpp
    display/app.h
    display/second_window.cpp
    display/second_window.h
    display/webcam.cpp
    display/webcam.h
    launcher/problem_page.h
    launcher/raise.cpp
    launcher/raise.h
    launcher/start_page.cpp
    launcher/start_page.h
    main.cpp
    game_patch.cpp
    game_patch.h
    play/app.cpp
    play/app.h
    refresh/app.cpp
    refresh/app.h
    refresh/bench.cpp
    refresh/bench.h
    rooms/router.cpp
    rooms/router.h
    rooms/session.cpp
    rooms/session.h
    shaders/headset_watch.cpp
    shaders/prepare.cpp
    shaders/prepare.h
    menu/keys.cpp
    menu/reticle_reader.cpp
    one_screen/aim/app.cpp
    one_screen/aim/app.h
    one_screen/aim/pointer_hold.cpp
    one_screen/aim/pointer_hold.h
    one_screen/aim/shared.h
    one_screen/aim/window.cpp
    one_screen/hud/app.cpp
    one_screen/hud/app.h
    one_screen/menus/app.cpp
    one_screen/menus/app.h
    one_screen/prompts/app.cpp
    one_screen/prompts/app.h
    one_screen/ways/app.cpp
    one_screen/ways/app.h
    one_screen/ways/pick.cpp
    one_screen/ways/pick.h
    window/dialog_frame.cpp
    window/dialog_frame.h
    window/general.cpp
    window/general.h
    window/host.cpp
    window/host.h
    window/let_go.cpp
    window/let_go.h
    window/rooms.cpp
    window/rooms.h
    window/rooms_in_vr.cpp
    window/rooms_in_vr.h
    window/state_mods.cpp
    window/state_mods.h
    window/typing.cpp
    window/typing.h
    window/window.qrc
)
set_target_properties(uprising_vr PROPERTIES OUTPUT_NAME "uprising-vr" AUTORCC ON)
if (ANDROID)
    set_target_properties(uprising_vr PROPERTIES OUTPUT_NAME "uprising_vr")
    target_link_libraries(uprising_vr PRIVATE android log)
endif()

# The mouse on Wayland (one_screen/aim/pointer_hold.cpp). Without these it's built without.
if (LINUX)
    find_package(PkgConfig)
endif()
if (LINUX AND PkgConfig_FOUND)
    pkg_check_modules(UPRISING_WAYLAND IMPORTED_TARGET wayland-client)
endif()
find_program(UPRISING_WAYLAND_SCANNER wayland-scanner)
set(WAYLAND_XML ${PROJECT_SOURCE_DIR}/externals/sdl2/SDL/wayland-protocols)
if (UPRISING_WAYLAND_FOUND AND UPRISING_WAYLAND_SCANNER AND EXISTS ${WAYLAND_XML})
    enable_language(C)
    foreach (NAME pointer-constraints-unstable-v1 relative-pointer-unstable-v1)
        set(OUT ${CMAKE_CURRENT_BINARY_DIR}/wayland/${NAME})
        add_custom_command(
            OUTPUT ${OUT}-client-protocol.h ${OUT}-protocol.c
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/wayland
            COMMAND ${UPRISING_WAYLAND_SCANNER} client-header ${WAYLAND_XML}/${NAME}.xml ${OUT}-client-protocol.h
            COMMAND ${UPRISING_WAYLAND_SCANNER} private-code ${WAYLAND_XML}/${NAME}.xml ${OUT}-protocol.c
            DEPENDS ${WAYLAND_XML}/${NAME}.xml)
        target_sources(uprising_vr PRIVATE ${OUT}-client-protocol.h ${OUT}-protocol.c)
        set_source_files_properties(${OUT}-protocol.c PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    endforeach()
    target_include_directories(uprising_vr PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/wayland)
    target_link_libraries(uprising_vr PRIVATE PkgConfig::UPRISING_WAYLAND)
    target_compile_definitions(uprising_vr PRIVATE UPRISING_VR_WAYLAND)
elseif (LINUX)
    message(WARNING "Uprising VR: no wayland-client or wayland-scanner, mouse look on Wayland can stop at the window's edge")
endif()

find_package(Qt6 REQUIRED COMPONENTS Network) # the socket a second start asks on (launcher/raise.h)
target_link_libraries(uprising_vr PRIVATE uprising_vr_core uprising_vr_menu uprising_vr_shaders citra_qt frame_xr video_core citra_core
                                          citra_common network fmt Qt6::Network)
if (NOT LINUX)
    target_link_libraries(uprising_vr PRIVATE Qt6::Multimedia) # is there a webcam (display/webcam.cpp)
endif()
if (ENABLE_WEB_SERVICE)
    target_compile_definitions(uprising_vr PRIVATE UPRISING_VR_PUBLIC_ROOMS) # window/rooms.cpp
endif()

if (ENABLE_TESTS)
    add_executable(uprising_vr_tests
        tests/aim.cpp
        tests/app.cpp
        tests/cheats.cpp
        tests/copy.cpp
        tests/display.cpp
        tests/hud.cpp
        tests/launcher.cpp
        tests/menu.cpp
        tests/menus.cpp
        tests/panel.cpp
        tests/prompts.cpp
        tests/places.cpp
        tests/play.cpp
        tests/raise.cpp
        tests/refresh.cpp
        tests/refresh_code.cpp
        tests/rooms.cpp
        tests/settings_part.cpp
        tests/shaders.cpp
        tests/shape.cpp
        tests/standalone.cpp
        tests/start_flow.cpp
        tests/updates.cpp
        tests/ways.cpp
        tests/window.cpp
        launcher/raise.cpp
        rooms/router.cpp
        rooms/session.cpp
        window/let_go.cpp
        one_screen/ways/pick.cpp
        window/typing.cpp
    )
    target_link_libraries(uprising_vr_tests PRIVATE uprising_vr_core uprising_vr_menu uprising_vr_shaders citra_qt frame_xr citra_common citra_core network catch2 fmt Qt6::Network)
    add_test(NAME uprising_vr_tests COMMAND uprising_vr_tests)
endif()

# LibreSSL is linked in statically. Where the system's Qt takes OpenSSL's, which has the same names,
# the program would export its own and Qt would call those and crash, in the updater's SHA-256 too.
if (LINUX)
    set(UPRISING_KEEP_SSL "LINKER:--exclude-libs,libcrypto.a:libssl.a")
    target_link_options(uprising_vr PRIVATE ${UPRISING_KEEP_SSL})
    if (ENABLE_TESTS)
        target_link_options(uprising_vr_tests PRIVATE ${UPRISING_KEEP_SSL})
    endif()
endif()

if (WIN32)
    include(windows/package.cmake)
endif()

# Makes the lists of the game's shaders (shaders/shader_list.h) from an app's store and the game.
# Not part of a release.
add_executable(uprising_vr_shader_list EXCLUDE_FROM_ALL
    shaders/game_files.cpp
    shaders/list_tool.cpp
    shaders/shader_list.cpp
)
target_link_libraries(uprising_vr_shader_list PRIVATE video_core citra_core citra_common fmt)

# Builds the game's shaders without a window or a headset, for measuring it with any driver. Not part
# of a release.
add_executable(uprising_vr_prepare EXCLUDE_FROM_ALL shaders/prepare_tool.cpp)
target_link_libraries(uprising_vr_prepare PRIVATE uprising_vr_core uprising_vr_shaders fmt)

# Draws the menu's pages into PNGs, for looking at them on the desktop. Not part of a release.
set(FRAME_XR_DIR ${PROJECT_SOURCE_DIR}/src/frame_xr)
add_executable(uprising_vr_menu_dump EXCLUDE_FROM_ALL
    menu/dump.cpp
    menu/keyboard_dump.cpp
    one_screen/aim/hands.cpp
    ${FRAME_XR_DIR}/input/gamepads.cpp
    ${FRAME_XR_DIR}/input/key_device.cpp
    ${FRAME_XR_DIR}/input/mouse.cpp
    ${FRAME_XR_DIR}/menu/texparts_dump.cpp
    ${FRAME_XR_DIR}/vis/controller_diagram.cpp
    ${FRAME_XR_DIR}/vis/controls_picture.cpp
    ${FRAME_XR_DIR}/vis/help_content.cpp
    ${FRAME_XR_DIR}/vis/help_layout.cpp
    ${FRAME_XR_DIR}/vis/menu_diagram.cpp
    ${FRAME_XR_DIR}/vis/model_file.cpp
    ${FRAME_XR_DIR}/vis/scheme_models.cpp
    ${PROJECT_SOURCE_DIR}/src/core/frame_controller_models.cpp
)
target_include_directories(uprising_vr_menu_dump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(uprising_vr_menu_dump PRIVATE uprising_vr_menu lodepng citra_common
                                                    json-headers fmt)
if (AZAHARVR_PC OR AZAHARVR_QUEST)
    embed_bytes(uprising_vr_menu_dump controls_pictures.inc
        kControlsQuestPng ${PROJECT_SOURCE_DIR}/docs/images/controls-quest.png
        kControlsXrElitePng ${PROJECT_SOURCE_DIR}/docs/images/controls-xr-elite.png)
endif()
