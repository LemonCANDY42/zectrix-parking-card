# Pinned references

- Official NOTE4 board/display baseline: https://github.com/itopinion/zectrix-note4-epd-demo at `ca285c98ed0641f86780edb1f5ec77b0335fe649`.
- Slate behavior review: https://github.com/qiujun8023/slate at `cf5b4ffb0b3db09cb44c058b425b77c4fa58d21e`. No source copied.
- ESP-IDF v5.5.1: `fcae32885b0296b32044cb99ecbdc50d98dddb83`.

Official board, EPD and self-test components are copied under `firmware/components/`. The canvas and ASCII font are a subset of the official demo UI. Board initialization gained an option to suppress the original background button task. Original MIT terms are retained in `firmware/components/LICENSE.zectrix`; font OFL terms are retained in `firmware/components/licenses/TRMNL_FONT_LICENSE.txt`. The web clock bitmap JSON is derived from the same font table.

The repository's own code has no redistribution license granted yet; third-party licenses do not relicense the repository. Build dependencies retain their respective licenses in ESP-IDF, managed components and node_modules.

- Three-mode networking: managed `espressif/mdns` 1.9.1 and `espressif/qrcode` 0.1.0~2. Exact resolved hashes are in `firmware/dependencies.lock`; upstream license files remain in the managed components.
