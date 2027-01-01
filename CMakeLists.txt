# skylanders-portal: Skylanders Portal of Power emulation for ReXGlue recompilations.
#
# skylanders_portal_core has no ReXGlue dependency and is unit-tested. It still needs the AES and
# MD5 sources the ReXGlue SDK vendors (for figure_stats), so REXSDK_DIR must point at an SDK tree.
# skylanders_portal_rex (added below when available) needs the rex::runtime target.

cmake_minimum_required(VERSION 3.25)
project(skylanders_portal LANGUAGES CXX C)

# Both the SDK and the standalone figure-files path below build tests from this, so it has to be
# defined before the standalone path returns.
option(SKYLANDERS_PORTAL_TESTS "Build skylanders-portal unit tests" ON)

# skylanders_game_icon(): the game's logo from its disc as the exe's icon (cmake/game_icon.cmake).
include(cmake/game_icon.cmake)
# skylanders_version_info(): who made the program, in the exe / DLL itself (cmake/version_info.cmake).
include(cmake/version_info.cmake)
# skylanders_game_xex(): a game's disc check, its installer CLI and tests (cmake/game_xex.cmake).
include(cmake/game_xex.cmake)

# skylanders_alchemy: readers for the games' Alchemy files (IGA archives in their versions, IGZ
# objects, Swap Force's IGX, the LZMA and deflate blocks inside), no SDK needed, for the games and
# the launcher. inflate.cpp takes stb_image's zlib decoder: the SDK's copy, or without an SDK the
# folder SKYLANDERS_STB_DIR names (the one holding stb_image.h).
if(REXSDK_DIR)
    set(SKYLANDERS_ALCHEMY_STB "${REXSDK_DIR}/thirdparty/stb")
elseif(SKYLANDERS_STB_DIR)
    set(SKYLANDERS_ALCHEMY_STB "${SKYLANDERS_STB_DIR}")
endif()
if(SKYLANDERS_ALCHEMY_STB)
    add_library(skylanders_alchemy STATIC
        src/alchemy/iga_archive.cpp
        src/alchemy/iga8_archive.cpp
        src/alchemy/iga11_archive.cpp
        src/alchemy/igx_reader.cpp
        src/alchemy/igz_file.cpp
        src/alchemy/igz6_file.cpp
        src/alchemy/igz8_file.cpp
        src/alchemy/inflate.cpp
        src/alchemy/lzma_decoder.cpp
        src/alchemy/xenos_dxt.cpp
    )
    target_include_directories(skylanders_alchemy PUBLIC src)
    target_include_directories(skylanders_alchemy PRIVATE "${SKYLANDERS_ALCHEMY_STB}")
    target_compile_features(skylanders_alchemy PUBLIC cxx_std_23)
endif()

# lang/<language>.txt, our texts in further languages, built into the program as bytes (src/portal/texts_files.h). In both
# libraries below; written again only when a file changes.
set(_skylanders_langs "")
set(_skylanders_lang_rows "")
file(GLOB _skylanders_lang_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lang/*.txt")
foreach(_file IN LISTS _skylanders_lang_files)
    get_filename_component(_name "${_file}" NAME_WE)
    file(READ "${_file}" _hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
    string(APPEND _skylanders_langs "const unsigned char k_${_name}[] = {${_bytes}};\n")
    string(APPEND _skylanders_lang_rows "    {\"${_name}\", k_${_name}, sizeof(k_${_name})},\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_file}")
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/texts_files.cpp.new"
     "#include \"portal/texts_files.h\"\n\nnamespace skylanders::texts {\nnamespace {\n${_skylanders_langs}}  // namespace\n"
     "extern const BuiltInFile kBuiltInFiles[] = {\n${_skylanders_lang_rows}    {nullptr, nullptr, 0},\n};\n}  // namespace skylanders::texts\n")
configure_file("${CMAKE_CURRENT_BINARY_DIR}/generated/texts_files.cpp.new"
               "${CMAKE_CURRENT_BINARY_DIR}/generated/texts_files.cpp" COPYONLY)
set(SKYLANDERS_TEXTS_SOURCES src/portal/texts.cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/texts_files.cpp")

# skylanders_portal_figures: only the figure files (catalog, names, elements, stats), for programs
# without the SDK such as the Core of Light launcher. On Windows it needs no SDK tree: AES and MD5
# come from Windows (CNG). Built whenever REXSDK_DIR isn't set. one_copy.cpp: the launcher looks up a
# game that runs already on a data folder (FindDataFolderHolder). shared_files.cpp and what it needs: a figure the
# launcher resets or replaces keeps out of the games' Shared progress (LeaveOutOfSharedProgress).
set(SKYLANDERS_PORTAL_FIGURE_SOURCES
    src/portal/whole_file.cpp
    src/portal/data_folder.cpp
    src/portal/edited_figures.cpp
    src/portal/figure_catalog.cpp
    src/portal/figure_crypto.cpp
    src/portal/figure_edit.cpp
    src/portal/figure_file.cpp
    src/portal/figure_info.cpp
    src/portal/figure_stats.cpp
    src/portal/figure_wish.cpp
    src/portal/figures_folder_use.cpp
    src/portal/menu_favourites.cpp
    src/portal/one_copy.cpp
    src/portal/own_beside_toy.cpp
    src/portal/save_area.cpp
    src/portal/shared_files.cpp
    src/portal/shared_progress.cpp
    src/portal/soul_gem_cache.cpp
    src/portal/soul_gem_view.cpp
    src/portal/trap_villain.cpp
)
if(NOT REXSDK_DIR)
    add_library(skylanders_portal_figures STATIC ${SKYLANDERS_PORTAL_FIGURE_SOURCES} ${SKYLANDERS_TEXTS_SOURCES})
    target_include_directories(skylanders_portal_figures PUBLIC src)
    if(WIN32)
        target_compile_definitions(skylanders_portal_figures PRIVATE SKYLANDERS_PORTAL_CRYPTO_CNG)
        target_link_libraries(skylanders_portal_figures PRIVATE bcrypt shell32 ole32)
    else()
        find_package(OpenSSL REQUIRED)
        target_compile_definitions(skylanders_portal_figures PRIVATE SKYLANDERS_PORTAL_CRYPTO_OPENSSL)
        target_link_libraries(skylanders_portal_figures PRIVATE OpenSSL::Crypto)
    endif()
    target_compile_features(skylanders_portal_figures PUBLIC cxx_std_23)
    if(SKYLANDERS_PORTAL_TESTS AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
        enable_testing()
        add_executable(skylanders_figure_crypto_test tests/figure_crypto_test.cpp)
        target_include_directories(skylanders_figure_crypto_test PRIVATE tests)
        target_link_libraries(skylanders_figure_crypto_test PRIVATE skylanders_portal_figures)
        add_test(NAME skylanders_figure_crypto_test COMMAND skylanders_figure_crypto_test)

        # A provider-failure test needs the crypto code built with its fault-injection seam, which
        # the library (deliberately) does not have: compile that one source again for the test. The
        # seam object satisfies the crypto symbols, so the linker never pulls the library's copy.
        add_executable(skylanders_figure_crypto_failure_test
            tests/figure_crypto_failure_test.cpp src/portal/figure_crypto.cpp)
        target_include_directories(skylanders_figure_crypto_failure_test PRIVATE src tests)
        target_compile_features(skylanders_figure_crypto_failure_test PRIVATE cxx_std_23)
        if(WIN32)
            target_compile_definitions(skylanders_figure_crypto_failure_test PRIVATE
                SKYLANDERS_PORTAL_CRYPTO_CNG SKYLANDERS_PORTAL_FIGURE_CRYPTO_TESTING)
            target_link_libraries(skylanders_figure_crypto_failure_test PRIVATE
                skylanders_portal_figures bcrypt)
        else()
            target_compile_definitions(skylanders_figure_crypto_failure_test PRIVATE
                SKYLANDERS_PORTAL_CRYPTO_OPENSSL SKYLANDERS_PORTAL_FIGURE_CRYPTO_TESTING)
            target_link_libraries(skylanders_figure_crypto_failure_test PRIVATE
                skylanders_portal_figures OpenSSL::Crypto)
        endif()
        add_test(NAME skylanders_figure_crypto_failure_test COMMAND skylanders_figure_crypto_failure_test)
    endif()
    return()
endif()

add_library(skylanders_portal_core STATIC
    ${SKYLANDERS_TEXTS_SOURCES}
    src/portal/audio.cpp
    src/portal/data_folder.cpp
    src/portal/edited_figures.cpp
    src/portal/figure_catalog.cpp
    src/portal/figure_crypto.cpp
    src/portal/figure_edit.cpp
    src/portal/figure_file.cpp
    src/portal/figure_info.cpp
    src/portal/figure_stats.cpp
    src/portal/figure_wish.cpp
    src/portal/figures_folder_use.cpp
    src/portal/g726.cpp
    src/portal/hybrid/real_portal_bridge.cpp
    src/portal/hybrid/toy_gate.cpp
    src/portal/hybrid/toy_save.cpp
    src/portal/menu_favourites.cpp
    src/portal/mod_list.cpp
    src/portal/mod_words.cpp
    src/portal/network_figures.cpp
    src/portal/guest_library.cpp
    src/portal/guest_marks.cpp
    src/portal/enlarge_picture.cpp
    src/portal/gone_pads.cpp
    src/portal/health_ledger.cpp
    src/portal/jpeg_file.cpp
    src/portal/old_portal_light.cpp
    src/portal/picture_grid.cpp
    src/portal/picture_ring.cpp
    src/portal/player_ring.cpp
    src/portal/portal_claim.cpp
    src/portal/portal_mode.cpp
    src/portal/problem_report_text.cpp
    src/portal/report_zip.cpp
    src/portal/zip_file.cpp
    src/portal/prompt_icons.cpp
    src/portal/prompt_tables.cpp
    src/portal/run_code.cpp
    src/portal/run_logic.cpp
    src/portal/run_way_text.cpp
    src/portal/save_area.cpp
    src/portal/save_wait.cpp
    src/portal/figure_saver.cpp
    src/portal/whole_file.cpp
    src/portal/run_seller.cpp
    src/portal/shop_page.cpp
    src/portal/save_medals.cpp
    src/portal/save_stars.cpp
    src/portal/settings_lines.cpp
    src/portal/shared_files.cpp
    src/portal/shared_progress.cpp
    src/portal/soul_gem_cache.cpp
    src/portal/soul_gem_view.cpp
    src/portal/soul_gem_names.cpp
    src/portal/one_copy.cpp
    src/portal/own_beside_toy.cpp
    src/portal/photo_camera.cpp
    src/portal/photo_file.cpp
    src/portal/photo_walls.cpp
    src/portal/player_columns.cpp
    src/portal/swap_wheel.cpp
    src/portal/tab_row.cpp
    src/portal/vv_save.cpp
    src/portal/xbox_frame.cpp
    src/portal/software/software_portal.cpp
    src/portal/traffic_log.cpp
    src/portal/trap_villain.cpp
    src/portal/twin_pads.cpp
    src/portal/xam_bridge.cpp
    src/portal_rex/font_letters.cpp
    "${REXSDK_DIR}/thirdparty/aes_128/aes.c"
    "${REXSDK_DIR}/thirdparty/libmspack/cabextract/md5.c"
)
target_include_directories(skylanders_portal_core PUBLIC src)
target_include_directories(skylanders_portal_core PRIVATE
    "${REXSDK_DIR}/thirdparty/aes_128"
    "${REXSDK_DIR}/thirdparty/libmspack/cabextract")
target_compile_features(skylanders_portal_core PUBLIC cxx_std_23)
if(WIN32)
    # data_folder.cpp: the Documents and AppData known folders.
    target_link_libraries(skylanders_portal_core PUBLIC shell32 ole32)
endif()

if(SKYLANDERS_PORTAL_TESTS)
    enable_testing()
    foreach(t portal_framing_test portal_claim_test portal_mode_test software_portal_test figure_file_test
              figure_catalog_test figure_crypto_test figure_stats_test audio_test xam_bridge_test
              trap_villain_test g726_test figure_info_test real_portal_bridge_test toy_save_test traffic_log_test
              old_portal_light_test finish_once_test prompt_icons_test run_logic_test save_medals_test save_stars_test soul_gem_names_test mod_list_test
              vv_save_test vv_tracker_bits_test menu_favourites_test problem_report_test centred_picture_test case_path_test font_file_test font_letters_test
              soul_gem_cache_test soul_gem_view_test slot_saves_test player_ring_test script_numbers_test tab_row_test imaginator_picture_test
              player_columns_test twin_pads_test gone_pads_test data_folder_test one_copy_test network_figures_test guest_library_test guest_marks_test network_pad_test
              settings_lines_test setting_look_test picture_preset_test picture_size_test swap_wheel_test screen_place_test object_toy_test
              health_ledger_test enlarge_picture_test toy_gate_test figure_wish_test toast_text_test figure_edit_test edited_figures_test shared_progress_test
              shared_files_test shared_files_review_test run_seller_test run_code_test run_way_text_test shop_page_test soul_gem_frame_test older_hint_test gem_picture_test
              photo_camera_test photo_file_test photo_gate_test photo_view_test photo_walls_test save_net_test save_wait_test figure_saver_test whole_file_test
              late_news_test texts_test picture_grid_test picture_ring_test report_zip_test own_beside_toy_test renderer_choice_test key_binds_test)
        add_executable(skylanders_${t} tests/${t}.cpp)
        target_include_directories(skylanders_${t} PRIVATE tests)
        target_link_libraries(skylanders_${t} PRIVATE skylanders_portal_core)
        add_test(NAME skylanders_${t} COMMAND skylanders_${t})
    endforeach()
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        # A problem report's ZIP opened by a reader that isn't ours.
        add_test(NAME skylanders_report_zip_opens_test
                 COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tests/report_zip_test.py"
                         "$<TARGET_FILE:skylanders_report_zip_test>")
        # The language files against the texts in the code (lang/README.md): no entry without a text, the same places for values.
        add_test(NAME skylanders_language_files_test
                 COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/lang/check.py")
    endif()
    # Where the player is needs the SDK for its log only: tests/stubs has that header, empty.
    add_executable(skylanders_where_test tests/where_test.cpp src/dev/where.cpp)
    target_include_directories(skylanders_where_test PRIVATE tests/stubs tests)
    target_link_libraries(skylanders_where_test PRIVATE skylanders_portal_core)
    add_test(NAME skylanders_where_test COMMAND skylanders_where_test)
    # Every case of the bridge and the portal test sits in main() with its own portal (16 figures of 1 KB and more each);
    # without optimization MSVC gives each scope its own stack space, more than Windows' default 1 MB together, and
    # the README's plain build stopped with a stack overflow. 8 MB, as Linux gives a main thread anyway.
    if(MSVC)
        target_link_options(skylanders_real_portal_bridge_test PRIVATE /STACK:8388608)
        target_link_options(skylanders_software_portal_test PRIVATE /STACK:8388608)
        target_link_options(skylanders_toy_gate_test PRIVATE /STACK:8388608)
    endif()
    # The alchemy library's own (only where it is built: an SDK tree or SKYLANDERS_STB_DIR for stb).
    if(TARGET skylanders_alchemy)
        foreach(t xenos_dxt_test alchemy_blocks_test)
            add_executable(skylanders_${t} tests/${t}.cpp)
            target_include_directories(skylanders_${t} PRIVATE tests)
            target_link_libraries(skylanders_${t} PRIVATE skylanders_alchemy)
            add_test(NAME skylanders_${t} COMMAND skylanders_${t})
        endforeach()
        # Read back with the same stb_image.
        add_executable(skylanders_jpeg_file_test tests/jpeg_file_test.cpp)
        target_include_directories(skylanders_jpeg_file_test PRIVATE tests "${SKYLANDERS_ALCHEMY_STB}")
        target_link_libraries(skylanders_jpeg_file_test PRIVATE skylanders_portal_core)
        add_test(NAME skylanders_jpeg_file_test COMMAND skylanders_jpeg_file_test)
        # Between the two libraries: the games compile it into skylanders_portal_rex.
        add_executable(skylanders_ui_pictures_test tests/ui_pictures_test.cpp src/portal/ui_pictures.cpp)
        target_include_directories(skylanders_ui_pictures_test PRIVATE tests)
        target_link_libraries(skylanders_ui_pictures_test PRIVATE skylanders_portal_core skylanders_alchemy)
        add_test(NAME skylanders_ui_pictures_test COMMAND skylanders_ui_pictures_test)
    endif()
endif()

# skylanders_portal_rex: ReXGlue glue (settings, XAM handler, F6 overlay, USB portal, audio).
# Only built when the including project provides the rex::runtime target.
if(TARGET rex::runtime)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/hidapi/CMakeLists.txt")
        message(FATAL_ERROR "skylanders-portal: thirdparty/hidapi missing; run git submodule update --init --recursive")
    endif()
    set(HIDAPI_WITH_TESTS OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF)
    add_subdirectory(thirdparty/hidapi)

    add_library(skylanders_portal_rex STATIC
        src/portal_rex/portal_rex.cpp
        src/portal_rex/one_copy_guard.cpp
        src/portal_rex/closing.cpp
        src/portal_rex/portal_overlay_dialog.cpp
        src/portal_rex/portal_menu.cpp
        src/portal_rex/portal_menu_input.cpp
        src/portal_rex/network_pad.cpp
        src/portal_rex/network_figures.cpp
        src/portal_rex/menu_draw.cpp
        src/portal_rex/portal_look.cpp
        src/portal_rex/figure_wish_look.cpp
        src/portal_rex/element_shape.cpp
        src/portal_rex/stone_portal.cpp
        src/portal_rex/achievements_ui.cpp
        src/portal_rex/discord_presence.cpp
        src/portal_rex/input_pictures.cpp
        src/portal_rex/photo_mode.cpp
        src/portal_rex/player_menu.cpp
        src/portal_rex/settings_file.cpp
        src/portal_rex/settings_menu.cpp
        src/portal_rex/settings_schema.cpp
        src/portal_rex/button_prompts.cpp
        src/portal_rex/sharper_pictures.cpp
        src/portal/ui_pictures.cpp
        src/portal_rex/title_music.cpp
        src/portal_rex/title_icon.cpp
        src/portal_rex/png_file.cpp
        src/portal_rex/pc_facts.cpp
        src/portal_rex/problem_note.cpp
        src/portal_rex/picture_check.cpp
        src/portal_rex/last_seconds.cpp
        src/portal_rex/problem_report.cpp
        src/portal_rex/movie_skip.cpp
        src/portal_rex/file_watch.cpp
        src/portal_rex/free_camera.cpp
        src/portal_rex/free_camera_page.cpp
        src/portal_rex/soul_gems.cpp
        src/portal_rex/run_files.cpp
        src/portal_rex/run_rules.cpp
        src/portal_rex/run_seller.cpp
        src/portal_rex/run_shop.cpp
        src/portal_rex/run_shop_look.cpp
        src/portal_rex/gem_mark.cpp
        src/portal_rex/no_healing.cpp
        src/portal_rex/shared_progress_play.cpp
        src/portal_rex/save_net.cpp
        src/portal_rex/mods.cpp
        src/portal_rex/remapper_check.cpp
        src/portal/usb/usb_portal.cpp
        src/portal/usb/xbox360_portal.cpp
        src/portal/usb/winusb_portal_io.cpp
        src/portal_rex/sdl_audio_sink.cpp
        src/portal_rex/speaker_overlay.cpp
        src/portal_rex/extra_player_hud.cpp
        src/portal_rex/player_places.cpp
        src/portal_rex/portal_driver_clock.cpp
        src/portal_rex/dev_overlay.cpp
        src/portal/system_locale.cpp
        # Test tools: scripted input, memory watches, the crash report, GPU crash diagnostics,
        # where the player is (for problem reports).
        src/dev/gpu_diagnostics.cpp
        src/dev/input_script.cpp
        src/dev/where.cpp
        src/dev/write_watch.cpp
    )
    target_include_directories(skylanders_portal_rex PUBLIC src)
    target_include_directories(skylanders_portal_rex PRIVATE "${REXSDK_DIR}/thirdparty/imgui")
    # The in-game menus' stone frame and the portal menu's button bar (morpheus284's art from Core of Light, CC BY 4.0;
    # assets/README.md) and the menus' own symbols, built into the program as bytes (menu_frame_png.inc and so on, included by
    # portal_menu.cpp); rewritten only when the picture changes.
    foreach(_name menu_frame menu_bar menu_symbols setting_resolution light_shards)
        set(_png "${CMAKE_CURRENT_SOURCE_DIR}/assets/${_name}.png")
        file(READ "${_png}" _hex HEX)
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/${_name}_png.inc.new" "${_bytes}\n")
        configure_file("${CMAKE_CURRENT_BINARY_DIR}/generated/${_name}_png.inc.new"
                       "${CMAKE_CURRENT_BINARY_DIR}/generated/${_name}_png.inc" COPYONLY)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_png}")
    endforeach()
    # The PlayStation button prompts by Laytonator2 (Core of Light #112, CC BY 4.0; assets/README.md), built in the
    # same way: one array per picture, named after its file (prompt_art_png.inc, included by button_prompts.cpp).
    set(_skylanders_art "")
    foreach(_name cross circle square triangle start select l1 r1 l2 r2 l3 r3)
        set(_png "${CMAKE_CURRENT_SOURCE_DIR}/assets/prompts_playstation/${_name}.png")
        file(READ "${_png}" _hex HEX)
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
        string(APPEND _skylanders_art "const uint8_t kArt_${_name}[] = {${_bytes}};\n")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_png}")
    endforeach()
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/prompt_art_png.inc.new" "${_skylanders_art}")
    configure_file("${CMAKE_CURRENT_BINARY_DIR}/generated/prompt_art_png.inc.new"
                   "${CMAKE_CURRENT_BINARY_DIR}/generated/prompt_art_png.inc" COPYONLY)
    target_include_directories(skylanders_portal_rex PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    # On Linux the libusb backend, not hidraw (hidapi::hidapi there): the portal takes commands only as a SET_REPORT on
    # the control channel (usb_portal.cpp SendRaw), and hidraw sends an output report over the interrupt OUT endpoint
    # whenever the device has one (drivers/hid/hidraw.c hidraw_send_report, unless the kernel quirk
    # NO_OUTPUT_REPORTS_ON_INTR_EP is set), which the portal ignores: on Linux the game sent R and only ever got status
    # reports back (Core of Light #128). hidapi's libusb backend makes hid_send_output_report a control SET_REPORT,
    # as on Windows. installer/70-portal-of-power.rules already opens the USB device to the logged-in user.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET hidapi::libusb)
        set(_skylanders_hidapi hidapi::libusb)
    else()
        set(_skylanders_hidapi hidapi::hidapi)
    endif()
    target_link_libraries(skylanders_portal_rex PUBLIC skylanders_portal_core rex::runtime ${_skylanders_hidapi} SDL3::SDL3)
    # ui_pictures.cpp reads a texture's blocks (Core of Light #282).
    target_link_libraries(skylanders_portal_rex PRIVATE skylanders_alchemy)
    # The SDK's FFmpeg decodes the title music from the disc (title_music.cpp).
    target_link_libraries(skylanders_portal_rex PRIVATE libavcodec libavutil)
    if(WIN32)
        target_link_libraries(skylanders_portal_rex PRIVATE windowscodecs ole32)
    else()
        find_package(ZLIB REQUIRED)
        target_include_directories(skylanders_portal_rex PRIVATE "${REXSDK_DIR}/thirdparty/stb")
        target_link_libraries(skylanders_portal_rex PRIVATE ZLIB::ZLIB)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            find_package(PkgConfig REQUIRED)
            pkg_check_modules(SKYLANDERS_LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
            target_link_libraries(skylanders_portal_rex PRIVATE PkgConfig::SKYLANDERS_LIBUSB)
        endif()
    endif()
    if(SKYLANDERS_PORTAL_TESTS)
        enable_testing()
        add_executable(skylanders_png_file_test tests/png_file_test.cpp)
        target_include_directories(skylanders_png_file_test PRIVATE tests)
        target_link_libraries(skylanders_png_file_test PRIVATE skylanders_portal_rex)
        add_test(NAME skylanders_png_file_test COMMAND skylanders_png_file_test)
        add_executable(skylanders_system_locale_test tests/system_locale_test.cpp src/portal/system_locale.cpp)
        target_include_directories(skylanders_system_locale_test PRIVATE src tests)
        target_compile_features(skylanders_system_locale_test PRIVATE cxx_std_23)
        add_test(NAME skylanders_system_locale_test COMMAND skylanders_system_locale_test)
    endif()
endif()
