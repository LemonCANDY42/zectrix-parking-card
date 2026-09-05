# Privacy guide

The public repository contains only placeholder contact details. The real values live in `local/parking-card.config.json`, which `.gitignore` excludes from Git.

Use this sequence:

1. Copy `config/parking-card.example.json` into `local/parking-card.config.json`.
2. Enter the primary number, backup number, message, and optional public page URL in the local file.
3. Run `npm run render:local`.
4. Push the generated PNG or SVG to the device from `local/generated/`.

Check these commands before every commit:

```bash
git status --short
git check-ignore local/parking-card.config.json
```

`git status --short` must not list files below `local/`. The `git check-ignore` command must report that the local configuration is ignored.
