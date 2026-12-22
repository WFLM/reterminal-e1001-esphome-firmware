# Renderer on Home Assistant OS

The renderer also exists as a Home Assistant add-on in the upstream project
(`sibbl/hass-lovelace-kindle-screensaver`, see its `repository.yaml`). It was
**not tested by the author** of this firmware. Map the settings from
[`renderer/compose.yaml`](../renderer/compose.yaml) onto the add-on options:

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

