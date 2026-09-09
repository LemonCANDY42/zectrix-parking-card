# Pinned references

- Official NOTE4 board/display baseline: https://github.com/itopinion/zectrix-note4-epd-demo at `ca285c98ed0641f86780edb1f5ec77b0335fe649`.
- Slate behavior review: https://github.com/qiujun8023/slate at `cf5b4ffb0b3db09cb44c058b425b77c4fa58d21e`. No source copied.
- ESP-IDF v5.5.1: `fcae32885b0296b32044cb99ecbdc50d98dddb83`.

Official board, EPD and self-test components are copied under `firmware/components/`. The canvas and ASCII font are a subset of the official demo UI. Board initialization gained an option to suppress the original background button task. Original MIT terms are retained in `firmware/components/LICENSE.zectrix`; font OFL terms are retained in `firmware/components/licenses/TRMNL_FONT_LICENSE.txt`. The legacy demo ASCII table remains in the canvas dependency; current clocks and device labels use the pinned GNU Unifont 17.0.05 and Fusion Pixel 2026.09.01 sources documented in `licenses/NOTE4_UI_FONT_LICENSE.txt`. `generate-ui-font.py` generates matching firmware/web clock subsets; `generate-web-fonts.py` generates complete embedded WOFF2 files for editable text and the console. `generate-clock-trig.py` generates the shared integer trigonometric table for analog clocks.

The repository's own code has no redistribution license granted yet; third-party licenses do not relicense the repository. Build dependencies retain their respective licenses in ESP-IDF, managed components and node_modules.

- Three-mode networking: managed `espressif/mdns` 1.9.1 and `espressif/qrcode` 0.1.0~2. Exact resolved hashes are in `firmware/dependencies.lock`; upstream license files remain in the managed components.

- Phone input: `libphonenumber-js` 1.13.12, https://github.com/catamphetamine/libphonenumber-js, using the minimal metadata bundle. MIT library and Apache-2.0 metadata notices are retained under `licenses/LIBPHONENUMBER_JS*`. Country labels come from the platform Intl.DisplayNames data; the selector does not infer or persist user location.
