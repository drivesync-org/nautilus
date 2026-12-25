# DriveSync Nautilus

DriveSync Nautilus integrates [DriveSync](https://github.com/drivesync-org/drivesync) with the GNOME Files (Nautilus) file manager, providing visual identification of managed folders and direct access to the application.

## Features

- Synchronized, synchronizing, pending, attention and inactive emblems on managed root folders.
- The logo of Google Drive, Dropbox or OneDrive on each managed root folder, drawn over the folder of your icon theme in a single color, like the symbols on Documents or Downloads.
- Emblems on files: synchronized local files, synchronizing, conflict or attention, and online-only.
- Symbolic emblems recolored by the GTK theme, legible in light and dark styles.
- State-aware context actions on root folders and their backgrounds.
- Cached root identification when the service is stopped.
- Support for multiple synchronization roots.
- Dynamic updates of managed folders through D-Bus.

## Installation

For Fedora 44, 45 and Rawhide, enable `rafatosta/drivesync` with `sudo dnf copr enable rafatosta/drivesync`, then install with `sudo dnf install drivesync-nautilus`. Packages require the first successful tagged COPR build. Tagged RPMs and checksums are also published to [GitHub Releases](https://github.com/drivesync-org/nautilus/releases); branch artifacts remain available in [Actions](https://github.com/drivesync-org/nautilus/actions/workflows/rpm.yml).

See [Installation and updates](docs/INSTALL.md) for installation, upgrades, same-version reinstalls, unsigned development RPMs, removal and restarting Nautilus.

Live status requires a compatible DriveSync Files1 D-Bus service. Enable **Share Synchronization Details** in DriveSync preferences under Desktop Integration. Cached roots can still be identified when the service is stopped.

## Service logos

Each managed root folder shows the logo of its service as the folder's custom icon in Nautilus. A folder that already has a custom icon keeps it, and an icon you choose or remove later in the folder's Properties is respected. The folder gets its own icon back when the account is disconnected. To turn the logos off, use **Show Service Logos on Folders** in DriveSync preferences under Desktop Integration.

## Development

Clone the repository with `git clone https://github.com/drivesync-org/nautilus.git` and enter `nautilus`.

See [D-Bus contract](docs/DBUS.md) and [Package builds](docs/BUILD.md) for local build and packaging instructions.

The production `com.rtosta.DriveSync` Flatpak works independently of the extension. Closing the window keeps live status while the background process runs. Quitting clears live states and leaves only cached root markers with an inactive emblem; restarting reconnects automatically. Queries never launch DriveSync. The Devel profile and KDE/Dolphin are outside this Alpha.

To publish a release from a clean `main`, run `make publish-tag 0.1.0`
with the desired version. The command updates release metadata, runs the tests
in the Fedora 45 build container, creates a commit and annotated tag, then
pushes both to `origin` atomically. Retry the same command if the push fails.
