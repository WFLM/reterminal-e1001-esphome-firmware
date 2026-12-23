# Troubleshooting

Watch the device logs: click **Logs** in the ESPHome dashboard or run
`esphome logs e1001.yaml`. Messages marked "when compiling" appear when you
install the firmware.

| Log message or symptom | Meaning |
|------------------------|---------|
| No display updates at all, and no `Rendering page` lines | Updates run at second 55 of every minute, by the clock. Until SNTP has synced the time, nothing happens. Let the device reach an NTP server, or set one it can reach in your file: `time: [{id: !extend sntp_time, servers: [192.0.2.1]}]` (your router or local NTP server). |
| `'pages' is a required option for [reterminal_e1001]` (when compiling) | Add the `reterminal_e1001: pages:` block to your file. |
| `Only plain http:// URLs are supported` (when compiling) | Use `http://` page URLs. |
| `The page URL needs a host and a valid port` (when compiling) | Write the URL in full, e.g. `http://192.0.2.10:5000/1`. |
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
| `Not enough memory for the display task` | Your own additions to the config use too much memory; the display stays off. |
| `Timed out while waiting for panel idle during …` | The panel did not respond; the update is retried on the next minute. |
