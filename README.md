# DriveSync for Files (Nautilus)

See which of your files are synchronized without leaving the GNOME file manager.

This optional extension adds [DriveSync](https://drivesync-org.github.io/) to **Files**, also
known as Nautilus.

<img src="docs/images/folders.png" alt="Three DriveSync folders in Files: two with the Google Drive logo and one with the Dropbox logo, each with an icon that shows its status" width="700">

## What it does

- Shows the logo of Google Drive or Dropbox on each synchronized folder.
- Shows an icon with the status of each folder and file.
- Opens DriveSync from the menu of a synchronized folder: right-click the folder.

DriveSync keeps synchronizing your files with or without the extension.

## Folders that match your theme

The logo is drawn on the folder of your icon theme, in a single color, like the symbols on
Documents or Downloads. If you change the theme, the folders change with it:

<img src="docs/images/themes.png" alt="The same three folders in two other icon themes: blue folders with a dark logo and beige folders with a brown logo" width="600">

If you already chose an icon for a folder, it stays as it is. The logos need DriveSync 0.1.4 or
later. To turn them off, open DriveSync and go to **Preferences → Desktop Integration → Show
Service Logos on Folders**.

## What the icons mean

<img src="docs/images/files.png" alt="Files in a synchronized folder: two are synchronized, one is being synchronized, one has a problem and one is only online" width="700">

| Icon | On a file | On a synchronized folder |
| :---: | --- | --- |
| <img src="docs/images/icons/synced.svg" alt="Green check mark" width="24"> | Synchronized and saved on this computer | Everything is synchronized |
| <img src="docs/images/icons/syncing.svg" alt="Two arrows in a circle" width="24"> | Being synchronized | Synchronizing |
| <img src="docs/images/icons/remote.svg" alt="Cloud with a down arrow" width="24"> | Only online: open it to download | |
| <img src="docs/images/icons/attention.svg" alt="Red exclamation mark" width="24"> | Has a conflict or another problem | Has a problem: open DriveSync to see it |
| <img src="docs/images/icons/pending.svg" alt="Yellow clock" width="24"> | | Waiting for a decision from you |
| <img src="docs/images/icons/inactive.svg" alt="Crossed-out cloud" width="24"> | | DriveSync is not running |

## Requirements

- Fedora 44 or 45
- DriveSync installed as a Flatpak

There are no packages for other distributions yet.

## Install

```sh
sudo dnf copr enable rafatosta/drivesync
sudo dnf install drivesync-nautilus
nautilus -q
```

The last command closes Files. Open it again to load the extension.

Then open DriveSync and turn on **Share Synchronization Details** under
**Preferences → Desktop Integration**. This also lets other apps in your session see
file names and local folder paths.

## Update

```sh
sudo dnf upgrade
nautilus -q
```

## Remove

1. With Files open, turn off **Show Service Logos on Folders** in DriveSync, under
   **Preferences → Desktop Integration**, so that the folders get their own icons back.
2. Run:

   ```sh
   sudo dnf remove drivesync-nautilus
   nautilus -q
   ```

DriveSync and your files are not affected.

## Something not working?

- **No icons appear:** check that DriveSync is open and that **Share Synchronization Details** is
  on. Then run `nautilus -q` and open Files again.
- **The folders have no logo:** update DriveSync to 0.1.4 or later and check that **Show Service
  Logos on Folders** is on.
- **The folders show a crossed-out cloud:** open DriveSync.

If the problem continues, [open an issue](https://github.com/drivesync-org/nautilus/issues).
[Installation and updates](docs/INSTALL.md) covers other ways to install.

## Development

See [Package builds](docs/BUILD.md) and the [D-Bus contract](docs/DBUS.md).

## License

[GPL-3.0 or later](LICENSE)
