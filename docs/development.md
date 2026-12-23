# Development

## Tests and builds

- Host tests, which need Linux (GNU ld), CMake, a C++17 compiler and network
  access the first time (to fetch pngle): `tests/host/run.sh`.
  - Golden tests replay fixed scenarios and compare every byte sent to the
    panel with traces in `tests/host/golden/`.
  - Unit tests cover the modules.
  - `thread_test` runs refreshes in a real thread under ThreadSanitizer.
  - After an intentional change of panel output, re-record the traces with
    `build/host/golden_test --write tests/host/golden` and review the diff.
- Firmware build in Docker: `tests/ci/compile.sh 2026.11.1` (or `latest`).
- Tool tests: `python3 -m unittest discover -s tools -p 'test_*.py'`.

## Source files

The component lives in `components/reterminal_e1001/`:

| File | Responsibility |
|------|----------------|
| `e1001_display` | component and update flow |
| `worker` | the background task that refreshes the display |
| `panel` | UC8179 driver |
| `gray_lut.h` | the waveform for gray windows |
| `frame` | pixels and gray conversions |
| `http_client` | downloading pages |
| `png_decoder` | decoding page images |
| `dirty_regions` | finding the changed windows, choosing full or partial refresh |
| `overlay` | header and status screens |

The register and LUT formats used by the custom partial-refresh waveforms come
from the UltraChip UC8179 controller documentation; see also
[hardware.md](hardware.md#gray-window-waveform).
