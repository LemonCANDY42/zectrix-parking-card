# Zectrix Parking Card

Public, privacy-safe templates for a ZECTRIX NOTE4 windshield parking-contact card.

The repository contains placeholder contact details only. Personal numbers belong in the ignored `local/` directory and are rendered into local files that Git never tracks.

## Generate a private card

```bash
npm install
mkdir -p local
cp config/parking-card.example.json local/parking-card.config.json
# Edit local/parking-card.config.json with your own details.
npm run render:local
```

The generator creates these untracked files:

- `local/generated/parking-contact.html`
- `local/generated/parking-card-400x300.svg`

If `rsvg-convert` is installed, it also writes `local/generated/parking-card-400x300.png`.

The SVG and PNG use the NOTE4's 400 × 300 black-and-white canvas. The primary number remains visible on the card. The QR code uses `publicPageUrl` when configured; without a URL, it stores the parking message and both numbers as offline text.

## Repository layout

```text
config/     Safe example configuration
docs/       Privacy, device, and flashing boundaries
firmware/   Reserved ESP-IDF application directory
scripts/    Local renderer and public-template checks
templates/  Placeholder HTML and SVG source files
examples/   Generated placeholder outputs only
```

## Privacy boundary

Do not commit files from `local/`, API keys, Wi-Fi credentials, Flash backups, NVS dumps, or generated files that contain personal contact details. Read [the privacy guide](docs/privacy.md) before publishing a fork.

## Firmware boundary

The page and card templates do not flash the device. The future independent firmware must begin with a full 16 MiB Flash backup and target the monochrome NOTE4 only. See [the development plan](docs/development-plan.md).

## License

No license has been granted for this repository yet. Do not redistribute or reuse its contents beyond GitHub's default terms without the repository owner's permission.
