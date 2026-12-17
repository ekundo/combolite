# Переносимые файлы лежат этажом выше и общие со стендом: тот же ata.c и net.c
# собираются на маке против совместной симуляции. Копий не держим намеренно —
# разошедшиеся копии свели бы на нет всю проверку.
#
# JTAG проводами есть только у rev2 (классический ESP32). У rev4 (ESP32-S3) к
# ПЛИС ведёт SSPI, а выводы 26..32 у S3 — флеш модуля, трогать их нельзя: туда
# идёт честный отказ из jtag_fake.c. Мышь — наоборот, только у S3 (USB OTG).
# Цель берётся из свойства сборки: CONFIG_ в первом проходе ещё не известны.
idf_build_get_property(target IDF_TARGET)
if(target STREQUAL "esp32s3")
    # rev5 (CONFIG_COMBO_REV5): винт и квазидиск из образов на SD-карте. Файлы
    # собираются всегда, а нужное решают #ifdef внутри: ata.c — привод rev4,
    # ata_file.c — образ rev5 (CONFIG_ в первом проходе ещё не известны).
    # rev4 шьёт ПЛИС по SSPI (sspi_esp.c, jtag_fake.c), rev5 — по JTAG на
    # IO4..IO7 (jtag_esp.c, sspi_none.c; doc/NEXT.md, 14): собираются все четыре,
    # лишнее гасит #if CONFIG_COMBO_REV5 внутри.
    set(board_srcs "../../jtag_fake.c" "../../jtag_esp.c" "../../sspi_none.c" "../../mouse_esp.c" "../../hidmouse.c" "../../hidpad.c" "../../joy.c" "../../sspi_esp.c"
                   "../../ata_file.c" "../../hdd_fold.c" "../../hdd_emu.c" "../../hdd_esp.c" "../../kvaz_img.c" "../../setup_img.c" "../../fdd_snap.c" "../../vfd_mfm.c" "../../vfd_esp.c" "../../blepad_esp.c"
                   "../../pcm_play.c" "../../cpy.c" "../../pcm_src.c" "../../pcm_mp3.c" "../../pcm_mod.c" "../../music.c"
                   "../../mouse_tab.c" "../../board_tick_esp.c"
                   "../../blit_esp.c" "../../vendor/blit2/blit_core.c"
                   "../../vendor/micromod/micromod.c")
    set(board_reqs usb fatfs sdmmc esp_driver_i2s esp_driver_rmt bt esp_hid)
else()
    set(board_srcs "../../jtag_esp.c" "../../sspi_none.c")
    set(board_reqs "")
endif()

idf_component_register(
    SRCS "../../main_esp.c"
         "../../wifi.c"
         "../../eslog.c"
         "../../crashlog.c"
         "../../hangwd_core.c"
         "../../hangwd_esp.c"
         "../../ota.c"
         "../../netcfg.c"
         "../../manifest.c"
         "../../update.c"
         "../../roam.c"
         "../../net.c"
         "../../http.c"
         "../../sd_put.c"
         "../../srvwd.c" "../../srvwd_esp.c"
         "../../serve.c"
         "../../ata.c"
         "../../ata_fake.c"
         "../../combo.c"
         "../../board.c"
         "../../font866.c"
         "../../vchan.c"
         "../../vchan_esp.c"
         "../../stream_send_esp.c"
         "../../modem.c"
         "../../fetch_esp.c"
         "../../bbslist.c"
         "../../inflate.c"
         "../../modem_esp.c"
         "../../link_espidf.c"
         "../../sha256.c"
         "../../allow.c"
         "../../auth.c"
         "../../espsec.c"
         "../../jtag.c"
         "../../xvc.c"
         "../../sspi.c"
         "../../jtag_prog.c"
         "../../fpga.c"
         "../../soft_esp.c"
         "../../dav.c"
         ${board_srcs}
    INCLUDE_DIRS "../.."
    # Программы «Вектора» в самой прошивке (doc/NEXT.md, 12): обновляются по
    # воздуху вместе с ней, и SETUP.COM всегда понимает эту же ESP. Отдаёт их
    # /api/soft, на дискету кладёт морда.
    EMBED_FILES "../../../software/SETUP.COM" "../../../software/TERM.COM" "../../../software/IRC.COM"
                "../../../software/GOPHER.COM" "../../../software/CLAUDE.COM" "../../../software/PLAY.COM"
                "../../../software/MP3.COM"
                "../../../software/TEXT.COM" "../../../software/TXTDEMO.COM"
                "../../../software/TEST.COM"
    # esp_timer тут не для красоты: link_espidf.c берёт из него монотонные
    # микросекунды, и без объявления его заголовок просто не находится.
    REQUIRES driver esp_wifi esp_netif esp_event nvs_flash lwip spiffs console
             esp_timer wpa_supplicant app_update spiffs esp_http_client mbedtls
             ${board_reqs})

# micromod — чужой код (fw/vendor/micromod, BSD-3): его предупреждения не наши.
if(target STREQUAL "esp32s3")
    set_source_files_properties("../../vendor/micromod/micromod.c" PROPERTIES COMPILE_OPTIONS "-w")
endif()

# Причина падения переживает сброс: crashlog.c перехватывает обработчик паники.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")

# Каталог www/ уезжает в раздел SPIFFS образом, собранным при сборке проекта.
spiffs_create_partition_image(www ../../../www FLASH_IN_PROJECT)

# -O2 (CONFIG_COMPILER_OPTIMIZATION_PERF) находит в modem.c и vendor/blit2 то, чего -Og не видит; предупреждениями остаются (16.12.2026)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error=format-truncation -Wno-error=maybe-uninitialized)
