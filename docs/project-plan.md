# TuneView — Project Plan

**Goal:** A 64×64 HUB75 LED matrix, driven by an ESP32, that shows the currently-playing album art from a Home Assistant `media_player`, and turns off/idles when nothing is playing.

---

## 1. Hardware Shopping List (AliExpress-friendly)

| Item | Spec to look for | Notes |
|---|---|---|
| **MCU board** | ESP32-S3 DevKitC-1, **N8R8** (8MB flash / 8MB PSRAM) or better | Get PSRAM — plain ESP32 or non-PSRAM S3 will be tight on RAM for image decode + double buffering. Search "ESP32-S3-DevKitC-1 N8R8". |
| **LED matrix panel** | 64×64 HUB75(E), indoor, **P2.5 or P3 pitch**, 1/32 scan | P2.5 (~160mm×160mm) gives a denser, more "album cover" look for its size; P3 is cheaper and easier to source. Confirm it's specifically 64×64 in one panel, not 4×32×32 tiled — simpler wiring. |
| **Power supply** | 5V, **8A — in hand** | Powers both the panel AND the ESP32-S3 (see §1a below). 8A sits at the lower end of the recommended 8–10A range: worst-case combined draw (~3–4A panel + ~0.5–1A ESP32) leaves ~60–75% headroom, which is adequate — but makes the under-load validation step in §1a worth actually doing rather than skipping. |
| **Ribbon cable** | Standard 16-pin IDC HUB75 cable | Usually included with the panel. Grab a spare. |
| **Power cabling** | 18–20 AWG wire, or a barrel-jack-to-terminal adapter | For the 5V run from PSU to panel — don't rely on thin jumper wires for power. |
| **Capacitors** | Electrolytic, **×2**, low-ESR, 105°C, **10V minimum**. Panel: 1000–2200µF. ESP32: 470–1000µF | One across the panel's 5V/GND input, one across the ESP32's 5Vin/GND pins — a single shared supply needs decoupling at both loads. 10V rather than 6.3V because a 6.3V part leaves little margin on a 5V rail. No ceramics (decision below). |
| **Enclosure/frame** | 3D printed or a picture-frame-style mount | Optional but the panel + driver board looks a lot better mounted than bare. Search "64x64 HUB75 frame" if you don't want to design your own. |
| **USB cable** | USB-C, data-capable | For flashing the ESP32-S3. |

**Budget ballpark:** ESP32-S3 (~$6–10), 64×64 P3 panel (~$20–35), PSU (~$8–15), misc cabling (~$5–10). Roughly **$40–70 total**, before enclosure.

---

## 1a. Power Architecture — Single Shared Supply

**Decision:** both the ESP32-S3 and the panel run off one 5V PSU, rather than two separate supplies. This is more demanding than powering the panel alone, so it's done deliberately rather than just wired straight across:

1. **Size the supply generously.** Budget for the panel's peak draw (3–4A at full white/full brightness on a 64×64 P3 panel) plus the ESP32-S3's peak draw (WiFi TX bursts can spike toward 0.5–1A). **Using the 5V 8A supply already on hand** — this gives ~60–75% headroom over worst-case combined draw, adequate but closer to the edge than a 10A+ supply would be, so step 6 (validate under load) matters more here.
2. **Wire it as a star, not a daisy chain.** Two separate wire pairs from the PSU's output terminals — one straight to the panel, one straight to the ESP32. Don't feed the ESP32 off the panel's screw terminals or vice versa; a shared wire run lets one load's current spikes show up as voltage noise on the other.
3. **Decouple at both loads, electrolytics only.** C2 (1000–2200µF) across the panel's 5V/GND input and C1 (470–1000µF) across the ESP32's 5Vin/GND pins, both rated 10V or higher and low-ESR where possible. This smooths each load's transients locally instead of relying on the PSU and wiring to absorb them from a distance. Placement and polarity are covered under the diagram below.
4. **Use adequately thick wire for the panel leg.** 18 AWG minimum, 16 AWG if the run exceeds ~30cm — thin wire adds resistance, which under 3–4A becomes voltage sag at the far end.
5. **Power the ESP32 via its 5Vin pin, on its own wire pair.** The board's silkscreen has a 5Vin/GND pin pair near the USB-C ports, separate from the USB connectors. Feed the shared supply in there. (An earlier version of this plan said USB works against a shared supply; that was overstated — other builds feed the DevKit's second USB-C port from the same 5V supply without trouble — but 5Vin is the pin this board's silkscreen provides, so stay with it.) Don't have USB connected to another power source at the same time as 5Vin unless the board is confirmed to safely OR the two; for flashing, disconnect the 5Vin feed and use USB alone.
6. **Validate under real load.** Once wired, drive the panel with a bright/full-white test image (worst case for current draw) and watch for ESP32 resets or WiFi drops. The ESP32-S3's brownout detector is on by default, so a supply problem shows up as a clean, visible reset rather than silent corruption — if you see resets under load, that's a signal to add more bulk capacitance or increase PSU headroom, not a sign to abandon the single-supply approach.

### Wiring diagram

![Shared 5V power wiring: star layout with a capacitor at each load](images/power-wiring-diagram.svg)

*(Text version of the same diagram:)*

```
  ESP32-S3                  5V 8A PSU                  HUB75 panel
  5Vin / GND                (star wiring)              power input

  [5Vin]--+---------------[+5V]    [+5V]---------+---[VCC]
          |                                      |
         C1 470-1000uF                          C2 1000-2200uF
          |                                      |
  [GND]---+---------------[GND]    [GND]---------+---[GND]

  Ribbon cable (14 signals + GND) also ties ESP32 GND to panel GND:
  [ESP32] =================================================== [panel]
```

### Capacitor specs and placement

| | Part | Where it goes |
|---|---|---|
| **C2 — panel** | 1000–2200µF, 10V+, low-ESR, 105°C | Across 5V and GND at the panel's power input, leads as short as possible (e.g. soldered to the VCC/GND pads or power connector). A capacitor only at the PSU end doesn't help: the wire between PSU and panel can't deliver fast current spikes. |
| **C1 — ESP32** | 470–1000µF, 10V+, low-ESR, 105°C | Across the 5Vin and GND pins on the board, legs right at the pins. |

- **Polarity:** the stripe on the can marks the negative leg. A reversed electrolytic on an 8A supply can vent violently — check it twice before powering on.
- **Voltage rating:** an earlier version of this plan said "6.3V+". Use 10V minimum (16V or 25V is fine); 6.3V leaves very little margin on a 5V rail.
- **No ceramic capacitors (decision):** a 0.1µF ceramic in parallel at each location is common practice but optional, and none of the example builds reviewed mention one. If flicker, ghost rows, or glitches that line up with Wi-Fi activity show up once everything is installed, adding one across the same pads is the cheapest next step.

### Grounds and protection

- **Two ground paths:** the ribbon cable carries GND, so the ESP32 and panel are grounded through both their power leads and the ribbon. Keep the panel's power ground lead thick and short so its return current prefers that route rather than the ribbon.
- **Optional fuse:** the ESP32's wire pair is thin but the PSU can deliver 8A into a fault. A small inline fuse (1–2A) on the ESP32's +5V lead is worth considering. This is a suggestion, not something taken from the reference builds.
- **Open question:** the red-where-black-should-be problem (see §6) was never explained. Power noise is one of the few causes not ruled out, so note whether it changes once C1 and C2 are fitted.

## 1b. Perfboard Power Distribution Hub Construction Guide

**Materials:**
- Small perfboard (e.g. 1x3 or 2x4 inches).
- 18 AWG wire (for panel branch).
- 22 AWG wire (for ESP32 branch).
- C1 (470–1000µF) and C2 (1000–2200µF) electrolytic capacitors.
- Terminal block or screw terminals for PSU input.

**Layout:**
- **Input:** Connect the 5V and GND from the 8A PSU to a terminal block on one side of the perfboard.
- **Hub:** Run the 5V and GND from the terminal block to a central "star" point on the perfboard.
- **Branch 1 (Panel):** From the star point, run the 18 AWG wires to a second terminal block (or just solder to wires) for the panel. Solder C2 (1000-2200µF) across these wires as close to the output as possible.
- **Branch 2 (ESP32):** From the star point, run the 22 AWG wires to a third terminal block (or just solder to wires) for the ESP32. Solder C1 (470–1000µF) across these wires as close to the output as possible.

**Soldering Tips:**
- Ensure all connections are solid; the panel can draw several amps.
- Keep the capacitor leads as short as possible to maintain their effectiveness.
- Use thick traces (or solder bridges) for the high-current panel branch.

---

## 2. Software Architecture

```
Home Assistant                         ESP32-S3 (ESPHome + http_album_art component)
media_player plays / artwork changes
   |  esphome.tuneview_update_display(url = picture URL)
   +------------------------------->   1. HTTP GET the original album art (JPEG) into PSRAM
                                       2. JPEGDEC decodes it already scaled down (1/2, 1/4 or 1/8)
                                       3. centre-crop to square, area-average to 64x64, pack to RGB565
                                       4. hub75 display draws the pixels
playback stops
   |  esphome.tuneview_clear_display
   +------------------------------->   panel goes black
```

**Key design decision:** decode and resize on the ESP32 using JPEGDEC's scaled decode, so Home Assistant only passes along the picture URL — no resize script and no files to host.

**Why a custom component instead of ESPHome's `online_image`:** when this project started, `online_image` decoded JPEGs at full resolution and only scaled when drawing (it passed a scale of 0 to JPEGDEC), so a large cover cost a full-size decode. The component asks JPEGDEC for a scaled decode instead and does the crop and downscale itself. (This was checked against the ESPHome source at the time and may have changed since.)

**Tried and dropped:** doing the resize on Home Assistant (Pillow, then a 64×64 PNG fetched by `online_image`). It gave no visible improvement on the real panel or the time taken to render and display the image.

---

## 3. Build Phases and Status

| Phase | Status |
|---|---|
| Hardware chosen, panel chips identified, pinout verified | Done (§1, §4) |
| ESPHome bring-up: `hub75` display driving the panel | Done |
| Album-art pipeline: on-device fetch, decode, crop and scale | Done; problems met on the way are in `troubleshooting.md` |
| Home Assistant automations (play, new track, stop) | In use: `homeassistant/automations.yaml` |
| Shared 5V power with decoupling capacitors | Designed (§1a); fitting and load test still to confirm |
| Polish and open questions | See *Next Steps* |

Brightness control from Home Assistant is done: a template `number` in `esphome/tuneview.yml` exposes `number.tuneview_brightness` (0–100%, default 18%), stored on the device with `restore_value: true` and applied via `hub75.set_brightness` — no Home Assistant helper or automation needed. Ideas not started: a crossfade between album arts instead of a hard cut, and an enclosure or frame.

---

## 4. HUB75 Pinout Reference (for your `hub75:` config)

Panel confirmed: **P3 pitch, 64×64, 1/32 scan** (chips identified: ICN2037BP color drivers, SM5166PS row drivers, MW245BC level-shift buffer, 74HC04D clock inverter — all present on the panel's own PCB).

Current GPIO mapping, as used in `esphome/TuneView.yaml`:

![ESP32-S3 to HUB75 signal wiring](images/signal-wiring-diagram.svg)

| HUB75 Pin | Function | ESPHome field | GPIO |
|---|---|---|---|
| R1 / G1 / B1 | Top-half color data | `r1_pin` / `g1_pin` / `b1_pin` | GPIO4 / GPIO5 / GPIO6 |
| R2 / G2 / B2 | Bottom-half color data | `r2_pin` / `g2_pin` / `b2_pin` | GPIO7 / GPIO8 / GPIO9 |
| A / B / C / D | Row address bits 0–3 | `a_pin` / `b_pin` / `c_pin` / `d_pin` | GPIO15 / GPIO16 / GPIO17 / GPIO21 |
| E | Row address bit 4 | `e_pin` | GPIO18 |
| LAT | Latch | `lat_pin` | GPIO40 |
| OE | Output Enable | `oe_pin` | GPIO41 |
| CLK | Clock | `clk_pin` | GPIO39 |
| GND | Ground | n/a | GND |

**Physically verified against the real board's silkscreen** (photo confirmed Oct 2026): every GPIO above is broken out on the header and none fall on a strapping pin (0/3/45/46).

⚠️ **GPIO35, 36, 37 trap:** these ARE broken out on this board's header and look like ordinary usable pins — but this is the **N8R8** variant (octal PSRAM), which internally wires GPIO33–37 to the in-package PSRAM. Using any of them for anything else can crash/corrupt the PSRAM. The DevKitC-1 silkscreen is shared across the whole N8/N16/R2/R8 family, so it does not warn you about this — it's a fact about the specific chip, not the board. We are not using any of these pins currently; just don't reach for them later without checking first.

Two minor (non-blocking) reset-timing quirks on pins we are using: GPIO39 (`clk_pin`) goes HIGH after reset rather than LOW like most GPIOs, and GPIO21 (`d_pin`) transitions low more slowly than other pins during reset. Neither is expected to cause problems once the firmware is actively driving them, but they're the first thing to suspect if boot-time display glitches show up.

**Silkscreen bug discovered and confirmed during wiring:** this panel's connector prints "GND" at the position between C and CLK (where D belongs on a standard HUB75 layout) — but a continuity test against the panel's real ground pins showed **no connection**, meaning that pin is not actually ground. It's almost certainly the genuine D address line with a mislabeled silkscreen (a likely copy-paste error from a 1/16-scan reference design where that position legitimately is GND). The separately-labeled "E" pin (next to B2 in the color-data block) checked out as a real, distinct signal too. **Net result: the panel does have the standard full 5-line address bus (A/B/C/D/E) after all** — `d_pin` (GPIO21) just physically connects to the pin silkscreened "GND," not to a pin labeled "D." Worth remembering if this board is ever reworked or re-documented later, since the connector's own printing is actively misleading at that one position.

`shift_driver: FM6126A` is the current config value, based on ICN2037BP being in the same ChipOne family as ICN2038S (which ESPHome treats as an alias for FM6126A). If the panel lights up wrong or not at all, `GENERIC` is the next thing to try.

---

## 5. Open Items — Updated Status

- ~~Confirm actual scan rate~~ — **Resolved:** 1/32 scan, confirmed by panel height (64 rows) and the 5-address-line chip family.
- ~~Confirm whether a separate level shifter is needed~~ — **Resolved:** No — the panel has an onboard `MW245BC` buffer (functionally a 74HCT245-style 3.3V/5V transceiver, marketed by its maker specifically for LED displays). Skip that purchase.
- Confirm RGB vs RBG color order — still only resolvable by testing (not an upfront fact).
- ~~Decide on brightness default~~ — **Resolved:** `number.tuneview_brightness` defaults to 18% (≈45/255) and is adjustable from Home Assistant; the value is stored on the device and re-applied on boot. P3 64×64 panels are very bright at full power, so treat 100% as a daytime-only setting.
- Confirm `shift_driver: FM6126A` is actually correct for this panel, vs. falling back to `GENERIC` — only resolvable once powered on.

---

## 6. Image Quality Notes

**Current firmware:** the on-device build (`esphome/TuneView.yaml` + the `components/http_album_art` component): JPEGDEC scaled decode, area-average downscale, then truncation to RGB565 (no dithering — see below). The pipeline is stable (PSRAM-backed buffers, correct scale flags and pixel format); the remaining complaints are banding and unreadable small text.

**`bit_depth` (hub75 driver, untested on this panel):** not set in the current YAML, so the driver runs at its default of 8. Per the ESPHome docs it accepts 4–12; higher gives finer brightness steps at the cost of refresh rate and DMA memory. Try `bit_depth: 10` next to `shift_driver` in the `hub75` block (the `brightness` there is a static 45 fallback only — the installed ESPHome version does not allow it to be templated; the persisted value is applied by `on_boot`/`on_value`), and drop back to 8–9 if flicker or instability appears.

**Known ceiling:** the component currently hands the driver colours already reduced to RGB565 (32 levels for red and blue, 64 for green). A higher `bit_depth` cannot add levels that aren't in the data, so it can only stop the driver losing more precision on its own side — expect a modest improvement at most. Keeping full 8-bit colour in the component instead of the RGB565 buffer is the change that would actually raise the ceiling (not done yet).

**Already tried:**
- Floyd-Steinberg dithering (to RGB565, with a `dither:` toggle): banding was still reported with it on, and the build without it was preferred, so the current bundle has no dithering.
- Rendering the image on Home Assistant instead (Pillow, Lanczos downscale, light sharpening, lossless 64×64 PNG, full 8-bit): no visible improvement on the real panel, so it was dropped (files kept in `alternatives/ha-side-rendering/`). Banding is therefore likely limited by the panel's 64×64 resolution and the driver's depth, not by the resampling method.
- Gamma and black-level adjustments: reverted after blacks showed up red. The cause was never found, so it is still open; the one check that would separate panel/driver causes from image-pipeline causes is commanding every pixel black and seeing whether the red glow persists.

**Physical limit:** small text on album art (anything under roughly 8–10 pixels tall once scaled to 64×64) will not be legible regardless of the resampling method. If track info matters, drawing it as real text with an ESPHome font would work where the art cannot.

---

## Next Steps

### Where things stand

- **Hardware:** ESP32-S3 N8R8, P3 64×64 panel, 5V 8A supply, all in hand and wired. The pin mapping is physically verified (§4), including the connector's mislabeled D pin.
- **Firmware:** the on-device build (`esphome/TuneView.yaml` plus `components/http_album_art/`) is the one in use. Home Assistant sends the media_player's picture URL; the ESP32 downloads it, decodes it scaled-down, area-averages it to 64×64 and displays it. The crashes, colour, and cropping problems are fixed.
- **Build requirement:** the ESPHome YAML needs `platformio_options: lib_ignore: [bb_spi_lcd]` under `esphome:`, otherwise the build fails compiling a display library that needs `Arduino.h`. This was confirmed in a working copy and is included in `esphome/TuneView.yaml` (that exact file has not been compiled yet).
- **Dropped:** rendering the image on Home Assistant instead (no visible improvement), and the gamma/black-level adjustments (they made blacks look red). Both are described in §6.

### Open items, roughly in order of value

1. **Fit C1 and C2 (§1a) and run a load test.** Show a bright image and watch the ESPHome logs for brownout messages or Wi-Fi drops. Note whether anything else changes — see the next item.
2. **Red where black should be is still unexplained.** The cheapest first check: run `esphome.tuneview_clear_display` (all pixels black) and see whether the red glow remains. If it does, the cause is the panel, driver or power rather than the image code.
3. **Try `bit_depth: 10`** in the `hub75` block (§6). One line, untested; expect a modest effect at most because of the RGB565 ceiling.
4. **Optional image changes**, both untested and likely small: keep full 8-bit colour in the component instead of the RGB565 buffer, and add light sharpening after the downscale.
5. **Optional:** show the track title and artist as real text using an ESPHome font, since small text on the art itself can't be read at 64×64.
6. **Housekeeping:** make sure only the three on-device automations (`homeassistant/automations.yaml`) are enabled and the Home Assistant-side set is disabled. The `render_album_art` shell command, `album_art_render.py` and `albumart.png` can be removed.
7. **Unconfirmed guess:** `shift_driver: FM6126A` was chosen because the panel's ICN2037BP is in the same chip family. `GENERIC` was tried during the red-black debugging with no effect, so neither is confirmed.
