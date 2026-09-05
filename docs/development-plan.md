# Development plan

## Device target

This project targets the monochrome ZECTRIX NOTE4: ESP32-S3, 4.2-inch, 400 × 300 e-paper. It does not target NOTE4C.

## Delivery sequence

1. Generate a private card from ignored local configuration and push the image through the existing official firmware.
2. Build the independent parking-card firmware from the official ESP-IDF reference project.
3. Connect one device, identify its serial port, and create a complete 16 MiB Flash backup outside this repository.
4. Flash the independent firmware and verify boot, full refresh, QR readability, buttons, battery power latch, USB behavior, and recovery.

## Firmware requirements

- Assert the GPIO17 battery power latch before peripheral setup.
- Render a 400 × 300, 1bpp card on boot.
- Keep the primary number readable without scanning.
- Store both numbers and the parking message in the QR payload when no public URL exists.
- Use the public URL as the QR payload after publication approval.
- Establish a full 1bpp base image before a partial refresh.
- Release the power latch only through an intentional shutdown path.

## Flashing boundary

Flashing replaces the installed firmware. Confirm the device model, serial port, Flash size, PSRAM mode, partition layout, target image, and a complete backup before writing to the device.

The official reference project needs ESP-IDF 5.4 or later. Toolchain setup and build artifacts stay in ignored local paths.
