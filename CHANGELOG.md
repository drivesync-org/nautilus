# Changelog

## Unreleased

- Take the logo and the status from folders that were disconnected while Files was closed, or just before DriveSync stopped. Needs the DriveSync version that follows 0.1.7.
- Follow the DriveSync preference that hides the status on synchronized folders.

## 0.1.2 — 2026-12-25

- Show the logo of the service on each managed root folder, in the color and size of the symbols of the current icon theme. Needs DriveSync 0.1.4 or later.
- Fix the synchronizing emblem that could stay on a file after its download.

## 0.1.1 — 2026-12-21

- Show the synchronized emblem on local files that are synchronized.

## 0.1.0-alpha.2 — 2026-12-14

- Use symbolic, theme-aware emblems with distinct shapes for synchronization states.
- Show descendant emblems only for syncing, conflicts, attention, and online-only files.
- Update cached file states from DriveSync notifications, avoiding repeated polling and unnecessary queries.
- Prune unused file state entries so large folders can continue to receive updates.

## 0.1.0-alpha.1 — 2026-12-12

- First alpha release of the DriveSync Nautilus integration.
