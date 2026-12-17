# reTerminal E1001 ESPHome firmware

ESPHome firmware that turns a Seeed reTerminal E1001
(ESP32-S3 with a 7.5" 800×480 e-paper panel) into a Home Assistant wall display:

- shows Home Assistant dashboard pages, rendered as 4-gray images;
- updates once a minute;
- refreshes only what changed, without the full-screen flash: values (a
  temperature, a counter) in black and white, changed images (a weather icon)
  in 4 grays;
- has buttons for the next page, the previous page and a full refresh;
- has a sleep mode and a dead-battery screen;
- shows battery, Wi-Fi and time in a header bar drawn by the device.

## How it works

```
Home Assistant dashboard ──► renderer (headless browser) ──► PNG pages ──► E1001 (ESPHome)
```

1. A **renderer**, [`sibbl/hass-lovelace-kindle-screensaver`](https://github.com/sibbl/hass-lovelace-kindle-screensaver),
   opens your dashboard views in a headless browser every minute and serves
   them as 800×480 2-bit grayscale PNGs (`http://<renderer host>:5000/1`, `/2`, …).
2. The **firmware**, this repo, downloads the current page every minute and
   compares it with what is on the panel. It refreshes only the spots that
   changed, or does a full 4-gray refresh when that is better (see
   [How the display updates](#how-the-display-updates)). The list of pages is
   in your device YAML.

## Quick start

You need Home Assistant with [HACS](https://hacs.xyz/), ESPHome (2026.11.1 or
newer), a machine that can run Docker for the renderer, and a USB-C cable that
carries data for the first flash. On Home Assistant OS, see
[Home Assistant OS users](#home-assistant-os-users).

Get this repository first:

```bash
git clone https://github.com/WFLM/reterminal-e1001-esphome-firmware.git
cd reterminal-e1001-esphome-firmware
```

### 1. Dashboard

Create a dashboard with the URL `e1001-display` and one view per page, with
the view paths `page-1` and `page-2`. Give them a **white background**, and
keep the bottom 31 px free: the device draws its header bar there (time, page,
Wi-Fi, battery). You can move the bar to the top or turn it off (`header:`,
see [Configuration](#configuration)). Judge the layout by the rendered page
(step 2), not in a desktop browser: the renderer draws at 800×480 with
`SCALING=0.9`.
Install [kiosk-mode](https://github.com/NemesisRE/kiosk-mode) from HACS, so
that `?kiosk` hides the header and the sidebar.

Create a long-lived access token: your profile → Security → Long-lived access
tokens. Consider a separate non-admin Home Assistant user for the renderer, and
create the token while logged in as that user.

### 2. Renderer

```bash
cd renderer
cp .env.example .env      # set HA_BASE_URL and HA_ACCESS_TOKEN
docker compose up -d
```

Open `http://<renderer host>:5000/1` in a browser: you should see your first
page in shades of gray. The settings in `renderer/compose.yaml` (scaling,
black/white levels, contrast) are tuned for this panel.

`HA_BASE_URL` may use HTTPS; only the device talks plain HTTP, to the
renderer. Use an IP address or a name that resolves inside Docker (`.local`
names often do not).

More or fewer pages: add or remove a view `page-N`, a line
`HA_SCREENSHOT_URL_N=/e1001-display/page-N?kiosk` in `renderer/compose.yaml`
(numbers without gaps), and an entry under `pages:` in step 3.

### 3. ESPHome config

Copy `example/e1001.yaml` into your ESPHome config directory and add the keys
from `example/secrets.yaml.example` to your `secrets.yaml` (create it if you
have none; do not overwrite an existing one). Set your `timezone`, the page
URLs of your renderer, and the secret values. The part that matters:

```yaml
substitutions:
  name: e1001
  friendly_name: E1001
  timezone: Europe/London

esphome:
  name: ${name}
  friendly_name: ${friendly_name}

packages:
  e1001: github://WFLM/reterminal-e1001-esphome-firmware/packages/e1001.yaml@1.0.0

reterminal_e1001:
  pages:
    - name: Home
      url: http://192.0.2.10:5000/1
    - name: Energy
      url: http://192.0.2.10:5000/2

# wifi, captive_portal, api and ota as in example/e1001.yaml
```

### 4. Flash

Flash the first time over USB (USB-C on the E1001), from the ESPHome
dashboard or with `esphome run e1001.yaml`. Later updates go over the air.
After boot the display shows the first page within a minute; press the green
button to show it at once.

Home Assistant then discovers the device (Settings → Devices & services); add
it with the `api_encryption_key` from your secrets.

## Updating

Change the tag after `@` in `packages:` to the new release and install again.
The package takes the component from the same tag unless you set
`component_source`. Releases are listed under
[Tags](https://github.com/WFLM/reterminal-e1001-esphome-firmware/tags).

## Configuration

Options of the display, set under `reterminal_e1001:` in your file (ESPHome
merges that block with the package's). [docs/configuration.md](docs/configuration.md)
describes each one in detail.

| Option | Default | Meaning |
|--------|---------|---------|
| `pages` | — (required) | At least one page: `url` (plain `http://`, an 800×480 PNG) and an optional `name` for the header (default `Page 1`, `Page 2`, …). |
| `header` | `bottom` | Header bar: `bottom` (y 449–479), `top` (y 0–30) or `none`. |
| `header_time_format` | `%H:%M` | `strftime` format of the header clock. |
| `image_gray_limit` | `75` | A changed spot whose content is at least this many percent gray is treated as an image (1–100). |
| `partial_gray_updates` | `3` | How many updates between full refreshes may refresh images in gray locally (0–10; 0 = an image change always does a full refresh). |
| `full_refresh_every` | `10` | Every N-th update is a full refresh (1 = always full). |
| `full_refresh_interval` | `1h` | Also do a full refresh after this much time (`0s` = never by time). |
| `rotation_deg` | `0` | `180` turns the page image for a device mounted upside down. The header is not turned yet, so use `header: none` with it. |

Page names use the header font: A–Z, 0–9, space and `- : / _` (lowercase is
shown in capitals).

Set these in your file's `substitutions:`:

| Substitution | Default | Meaning |
|--------------|---------|---------|
| `timezone` | `UTC` | Time zone for the header clock, e.g. `Europe/London`. The package default overrides ESPHome's automatic detection, so set it. |
| `full_refresh_every` | `"10"` | Same as the option above. |
| `full_refresh_interval` | `1h` | Same as the option above. |
| `component_source` | this repo at the release tag | Where the component comes from; point it to a fork if you have one. |

The package sets the pins; you do not need to.

## Buttons and entities

| Button | Action |
|--------|--------|
| Green | Full refresh of the current page |
| Right | Next page |
| Left | Previous page |

Entities in Home Assistant (with `friendly_name: E1001`):

- `Battery Voltage`, `Battery Level` (sensors, measured once a minute);
- `Display Sleep Mode` (switch);
- `Beep` (button, a short buzzer beep);
- `Green Button`, `Right Button`, `Left Button` (binary sensors you can use in
  automations).

Every entity has an id (`battery_voltage`, `battery_level`, `display_sleep_mode`,
`beep_button`, `green_button`, `right_button`, `left_button`). Home Assistant
keys ESPHome entities by their names, so if you move from an older config, keep
your old names and your automations keep working:

```yaml
sensor:
  - id: !extend battery_level
    name: "E1001 Battery Level"
```

## Sleep mode and dead battery

- **Sleep mode.** Turning on `Display Sleep Mode` draws a crescent moon and
  stops page updates. Wi-Fi, the API, battery measurements and the buzzer keep
  working. The buttons do not change the display while asleep (they still
  report to Home Assistant). Turning it off brings the current page back with
  a full refresh. The switch keeps its state across reboots (off on the first
  boot). Use it from automations, for example at night or when nobody is home.
- **Dead battery.** At 1 % or less the display shows a dead-battery screen and
  stops updating. This takes priority over sleep mode. It leaves that screen
  when the battery is back at 3 % or more, and then returns to sleep or to the
  page.
- **Power.** Wi-Fi stays on all the time, so the E1001 is meant for USB power;
  on a full battery it runs for about a day.

## How the display updates

A full refresh of e-paper flashes black and white for about 3.5 seconds. To
avoid it, the firmware compares every new page with what is on the panel and
refreshes only the spots that changed:

1. It splits the panel into 8×8-pixel tiles and finds the tiles that changed.
   Changed tiles that touch, or that have at most one unchanged tile between
   them, form one **window**.
2. It looks at what is inside each window, before and after. If at least
   `image_gray_limit` percent (default 75 %) of the non-white pixels are
   gray, or gray covers at least half of the window (a gray card or
   background), the window is an **image** (an icon, a chart); otherwise it
   holds a **value** (text, digits).
3. **Values** are refreshed in black and white, without a flash. Their gray
   edges (anti-aliasing) turn black until the next full refresh, and stay
   stable in the meantime.
4. **Images** are refreshed in 4 grays: only the window flashes, the rest of
   the screen stays as it is. The waveform for this is the firmware's own (see
   [docs/hardware.md](docs/hardware.md#gray-window-waveform)); it may leave a
   slight speckle inside the window until the next full refresh. At most
   `partial_gray_updates` updates (default 3) may do this between two full
   refreshes; after that, an image change does a full refresh.

A **full refresh** happens instead:

- at boot, on a page change, and when you press the green button;
- every `full_refresh_every`-th update and after `full_refresh_interval`, to
  clear the ghosting that partial refreshes leave and to restore true grays;
- when an update has more than 16 windows, windows covering more than a third
  of the screen, or more than 4 images (each gray window takes about 3 s);
- when an image changed and no gray update is left.

For the best result:

- **Keep the page background pure white, and put values on white.** On a gray
  background or card every change counts as an image: it is refreshed in gray
  and uses up the gray updates (see [Troubleshooting](#troubleshooting)).
- **Keep often-changing elements black**, like numbers. A gray element that
  changes every minute uses up the gray updates and causes frequent full
  refreshes, whatever the settings.
- **Use the clock in the header, not one on the dashboard.** The renderer
  draws the pages at the start of each minute and the device shows them at
  second 55, so a dashboard clock shows the minute that is ending. The header
  clock shows the minute that is beginning.

## Limitations

- The device fetches the page images over plain HTTP only (Home Assistant
  itself may use HTTPS, see the renderer step).
- Responses need a `Content-Length` header or must end with the connection
  close; chunked transfer encoding is rejected.
- Page images: PNG, exactly 800×480. Any PNG color type works; transparency is
  drawn over white.
- Size limit: 2 MB per page image.
- Changing the list of pages needs a new flash (over the air, about a minute).
- One device model: the reTerminal E1001.
- No authentication: the renderer (port 5000) can be read by anyone on your
  network. Do not expose it to the internet.

## Home Assistant OS users

The renderer also exists as a Home Assistant add-on in the upstream project
(`sibbl/hass-lovelace-kindle-screensaver`, see its `repository.yaml`). It was
**not tested by the author** of this firmware. Map the settings from
`renderer/compose.yaml` onto the add-on options:

| Add-on option | Value |
|---------------|-------|
| `HA_BASE_URL` | your Home Assistant URL |
| `HA_SCREENSHOT_URL` | `/e1001-display/page-1?kiosk` |
| `HA_ACCESS_TOKEN` | your long-lived access token |
| `CRON_JOB` | `*/1 * * * *` |
| `RENDERING_SCREEN_WIDTH` | `800` (the add-on defaults to 600) |
| `RENDERING_SCREEN_HEIGHT` | `480` (the add-on defaults to 800) |
| `ROTATION` | `0` |
| `SCALING` | `0.9` |
| `GRAYSCALE_DEPTH` | `2` (the add-on defaults to 8) |
| `IMAGE_FORMAT` | `png` |
| `COLOR_MODE` | `GrayScale` |
| `REMOVE_GAMMA` | `true` |
| `CONTRAST` | `2` |
| `ADDITIONAL_ENV_VARS` | `HA_SCREENSHOT_URL_2` = `/e1001-display/page-2?kiosk`, `BLACK_LEVEL` = `25%`, `WHITE_LEVEL` = `87%` |

The add-on serves the pages on port 5000 of your Home Assistant host.

## Troubleshooting

Watch the device logs (`esphome logs e1001.yaml` or the ESPHome dashboard).

| Log message or symptom | Meaning |
|------------------------|---------|
| No display updates at all, and no `Rendering page` lines | Updates run at second 55 of every minute, by the clock. Until SNTP has synced the time, nothing happens. Let the device reach an NTP server, or set one it can reach in your file: `time: [{id: !extend sntp_time, servers: [192.0.2.1]}]` (your router or local NTP server). |
| `'pages' is a required option for [reterminal_e1001]` (when compiling) | Add the `reterminal_e1001: pages:` block to your file. |
| `Only plain http:// URLs are supported` (when compiling) | Use `http://` page URLs. |
| `Unable to connect to <host>:<port>` | The renderer is not reachable from the device. |
| `Unable to read HTTP status line` | The renderer accepted the connection but did not answer within 20 s. |
| `Unexpected HTTP status line: HTTP/1.1 404 …` | Wrong page URL. |
| `Chunked HTTP responses are not supported` | The server sends chunked responses; serve the pages from a server that sends `Content-Length`. |
| `HTTP body exceeds 2097152-byte limit` | A page image over 2 MB. |
| `HTTP body is not a PNG image` | The page URL returns something else (an HTML error page, a JPEG). |
| `PNG decoder error: …` | The page image is not a valid PNG (cut off or corrupt). |
| `PNG dimensions do not match configured display 800x480` | Set the renderer to 800×480. |
| `Display update failed` | Follows any error above. The panel keeps its last image; the next minute retries. |
| `Partial refresh: N windows (G gray)` | Normal: N spots changed, G of them images refreshed in gray. |
| `Image change, gray window update K/N` | Normal: the K-th of `partial_gray_updates` gray updates since the last full refresh. |
| `Window x0,y0 - x1,y1: image, content N% gray, area N% gray` | Debug detail: how each window was judged (`value` or `image`). |
| `Starting full 4-gray refresh (…)` | A full refresh, with the reason: `page change` (also at boot), `forced or scheduled`, `changes too large`, `image change, no gray window update left`, or `status screen`. |
| `Full refresh: … (limit …)` / `Full refresh: … changed tiles` | The detail behind `changes too large`: too many windows, too large an area, too many images, or too much changed at once. |
| Every change flashes the whole screen | The page background is not pure white (raise the renderer's `WHITE_LEVEL` or use a white theme), many images change at once, or `partial_gray_updates: 0`. The `Window …` lines show how each window was judged. |
| `Timed out while waiting for panel idle during …` | The panel did not respond; the update is retried on the next minute. |

## Development

- Host tests, which need Linux (GNU ld), CMake, a C++17 compiler and network
  access the first time (to fetch pngle): `tests/host/run.sh`.
  - Golden tests replay fixed scenarios and compare every byte sent to the
    panel with traces in `tests/host/golden/`.
  - Unit tests cover the modules.
  - After an intentional change of panel output, re-record the traces with
    `build/host/golden_test --write tests/host/golden` and review the diff.
- Firmware build in Docker: `tests/ci/compile.sh 2026.11.1` (or `latest`).
- Tool tests: `python3 -m unittest discover -s tools -p 'test_*.py'`.

The component lives in `components/reterminal_e1001/`:

| File | Responsibility |
|------|----------------|
| `e1001_display` | component and update flow |
| `panel` | UC8179 driver |
| `gray_lut.h` | the waveform for gray windows |
| `frame` | pixels and gray conversions |
| `http_client` | downloading pages |
| `png_decoder` | decoding page images |
| `dirty_regions` | finding the changed windows, choosing full or partial refresh |
| `overlay` | header and status screens |

## Acknowledgements

- Waveshare's `EPD_7in5_V2` reference driver: the 4-gray init and the
  power-off/deep-sleep sequences in `panel.cpp` follow it (its permission
  notice is at the top of that file).
- UltraChip UC8179 controller documentation: the register and LUT formats
  used by the custom partial-refresh waveforms.
- Adafruit GFX library: the classic 5×7 font in `overlay.cpp` (BSD notice at
  the top of that file).
- [pngle](https://github.com/kikuchan/pngle) (MIT) for PNG decoding.
- [hass-lovelace-kindle-screensaver](https://github.com/sibbl/hass-lovelace-kindle-screensaver)
  for rendering dashboards.

## License

MIT, except for the third-party code named in [LICENSE](LICENSE), which
stays under its own notice.
