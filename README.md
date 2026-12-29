# TuneView

TuneView shows the album art of a Home Assistant `media_player` on a 64×64 HUB75 LED matrix, driven by an ESP32-S3 running ESPHome. When playback starts or the artwork changes, Home Assistant sends the picture URL to the ESP32; the ESP32 downloads it, decodes and shrinks it, and draws it. When playback stops, the panel goes black.

Built and tested on one specific set of hardware (below). It works, with a few known rough edges (see [Status](#status)).

## How it works

```
Home Assistant                        ESP32-S3 (ESPHome + http_album_art component)
media_player plays / art changes
   |  esphome.<device>_update_album_art(url)
   +------------------------------->  1. HTTP GET the original album art (JPEG) into PSRAM
                                       2. JPEGDEC decodes it already scaled down (1/2, 1/4 or 1/8)
                                       3. centre-crop to square, area-average to 64x64, pack to RGB565
                                       4. hub75 display draws the pixels
playback stops
   |  esphome.<device>_clear_display
   +------------------------------->  panel goes black
```

Home Assistant only passes along the picture URL: no resize script and no files to host. The decoding lives in a small custom ESPHome component, [`components/http_album_art`](components/http_album_art/).

## Hardware this was built on

| Part | Notes |
|---|---|
| ESP32-S3-DevKitC-1, **N8R8** | The 8MB octal PSRAM matters: the component allocates its image buffers there. |
| P3 64×64 HUB75 panel (AliExpress) | 1/32 scan. Chips seen on it: ICN2037BP (colour drivers), SM5166PS (row driver), MW245BC (signal buffer). **The connector's silkscreen is wrong**: the pin printed "GND" between C and CLK is actually D. |
| 5V 8A power supply | Powers the panel and the ESP32 from one supply; see the power section of the plan. |
| 2 electrolytic capacitors | Across the panel's power input and the ESP32's 5Vin/GND, 10V or higher. |

Other panels will probably need a different `shift_driver` and may have different connector quirks.

## Quick start

1. **Wire it.** [`docs/project-plan.md`](docs/project-plan.md) has the shopping list, the power wiring (section 1a) and the pin table (section 4). Diagrams: [signal wiring](docs/images/signal-wiring-diagram.svg), [power wiring](docs/images/power-wiring-diagram.svg).
2. **Put the component in a repo ESPHome can reach.** If you've forked or cloned this repository to GitHub, nothing else is needed. In [`esphome/album-art-display.yaml`](esphome/album-art-display.yaml), replace `YOUR_USER` in the `external_components` block with your GitHub username (and the repository name, if you didn't call it `tuneview`). ESPHome fetches the component when it compiles, so only the YAML has to live on your Home Assistant machine. (Prefer a local copy? The same file has a commented `type: local` alternative.)
3. **Create `secrets.yaml`** next to the YAML, from [`esphome/secrets.yaml.example`](esphome/secrets.yaml.example). It is git-ignored; never commit it.
4. **Compile and flash** `album-art-display.yaml` with ESPHome. The YAML contains a `lib_ignore: [bb_spi_lcd]` entry that is required for the build to succeed under ESP-IDF; see [troubleshooting](docs/troubleshooting.md).
5. **Add the automations** from [`homeassistant/automations.yaml`](homeassistant/automations.yaml) to Home Assistant, after changing `media_player.living_room` to your player's entity ID and `album_art_display` to your device's name if you changed it.

Requires the **ESP-IDF** framework (not Arduino). Developed against ESPHome 2026.x.

## Repository layout

```
.
├── components/http_album_art/       # the custom ESPHome component (Python config + C++)
├── esphome/
│   ├── album-art-display.yaml       # device config (pins, panel, component)
│   └── secrets.yaml.example
├── homeassistant/
│   └── automations.yaml             # play / new track / stop automations
├── docs/
│   ├── project-plan.md              # hardware, power, wiring, status, next steps
│   ├── troubleshooting.md           # problems hit while building this, and fixes
│   └── images/                      # wiring diagrams
└── alternatives/
    └── ha-side-rendering/           # tried and dropped: resize on Home Assistant instead
```

## Status

- Working on the author's hardware: playback triggers, decode, scaling and display.
- **Known issue, unexplained:** with some firmware settings, areas that should be black showed up red. Not resolved; see section 6 of the plan for what was tried.
- Smooth gradients can show banding, and small text on album art is not legible at 64×64 whatever the resampling method (this is a limit of the panel's resolution).
- Open items and ideas are listed under *Next Steps* in the plan.

## Credits and licence

JPEG decoding uses [`bitbank2/JPEGDEC`](https://github.com/bitbank2/JPEGDEC); the panel is driven by ESPHome's built-in `hub75` display component.

No licence has been chosen for this repository yet. Add one before publishing if you want others to be able to reuse it.
