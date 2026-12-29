# TuneView troubleshooting

Problems hit while building this project, with the fix for each. The last entry is still unresolved.

## Config validation

**`[width] is an invalid option for [display.hub75]`, `[pin_r1] is an invalid option…`**
The `hub75` display uses `panel_width` / `panel_height` and pin options with a `_pin` suffix (`r1_pin`, `a_pin`, `lat_pin`, …), not `width` / `height` / `pin_*`. See `esphome/TuneView.yaml`.

**`Component online_image requires component http_request`** *(only the archived Home Assistant-side variant)*
`online_image` downloads through `http_request`, which must be declared explicitly: add `http_request:` at the top level.

## Build errors

**`esp_http_client.h: No such file or directory`**
Newer ESPHome versions (2026.2.0 and later) leave out built-in ESP-IDF components that nothing in the config uses, and an external component has to ask for the ones it needs. `components/http_album_art/__init__.py` requests `esp_http_client` itself (and ignores the request on older ESPHome versions). A YAML-only alternative is:

```yaml
esp32:
  framework:
    advanced:
      include_builtin_idf_components:
        - esp_http_client
```

**`bb_spi_lcd … 'SPIClass' has not been declared` / `Arduino.h: No such file or directory`**
JPEGDEC pulls in a display library, `bb_spi_lcd`, that needs the Arduino framework and cannot build under ESP-IDF. Only the decoder is used, so exclude it in the device YAML:

```yaml
esphome:
  platformio_options:
    lib_ignore:
      - bb_spi_lcd
```

## Crashes

**Reboot with `Reason: Abort` and a backtrace through `operator new`** (in `download_()`, or in `decode_buffer_` allocation)
The buffers for the downloaded JPEG and the decoded pixels can be hundreds of KB, more than the free internal SRAM, and a failed `new` aborts the device (C++ exceptions are off). The component allocates these buffers explicitly from PSRAM (`PsramBuffer`, `heap_caps_malloc` with `MALLOC_CAP_SPIRAM`) and treats allocation failure as a logged error instead of a crash. This needs `psram:` configured in the YAML.

## Image problems

**Colours scrambled, picture unrecognisable**
JPEGDEC must be set to `RGB565_LITTLE_ENDIAN`. The component reads the pixel array as native 16-bit values; the big-endian setting byte-swaps every pixel on this chip.

**Only the upper-left corner of the album art appears**
The JPEGDEC scale constants are `JPEG_SCALE_HALF = 2`, `JPEG_SCALE_QUARTER = 4`, `JPEG_SCALE_EIGHTH = 8`. With the wrong values the decoder produced a larger image than the buffer was sized for, and the overflow was clipped to the top-left region.

## Hardware

**Connector has no "D" pin**
On this panel the pin silkscreened "GND" between C and CLK is not ground: it has no continuity to the real GND pins, so it is the D address line with a mislabeled silkscreen. Connect `d_pin` there. The pin labeled "E" is a real, separate fifth address line. See the signal wiring diagram.

**ESP32 resets, Wi-Fi drops, or flicker when sharing one supply**
See the power section of `project-plan.md`: star wiring, a capacitor at each load, and a thick short ground lead for the panel.

## Unresolved

**Areas that should be black showed up red**
Seen after adding gamma and black-level adjustments. It was not fixed by the settings suggested at the time (different `gamma_correct` modes, `latch_blanking`, `clock_speed`, `shift_driver`, and switching the black-level and dithering features off), so the firmware was reverted to the earlier build instead. The cause was never found. The cheapest first check is to command every pixel black (`esphome.<device>_clear_display`) and see whether the red remains: if it does, the cause is the panel, driver or power rather than the image code.
