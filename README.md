# DriveSync Nautilus

DriveSync Nautilus integrates [DriveSync](https://github.com/rafatosta/drivesync) with the GNOME Files (Nautilus) file manager, providing visual identification of managed folders and direct access to the application.

## Features

- Synchronized, pending, attention and inactive emblems on managed root folders.
- State-aware context actions on root folders and their backgrounds.
- Cached root identification when the service is stopped.
- Support for multiple synchronization roots.
- Dynamic updates of managed folders through D-Bus.

## Installation

Download the RPM matching your Fedora release from [GitHub Actions](https://github.com/rafatosta/drivesync-nautilus/actions/workflows/rpm.yml).

See [Installation and updates](docs/INSTALL.md) for installation, upgrades, same-version reinstalls, unsigned development RPMs, removal and restarting Nautilus.

The extension requires a compatible DriveSync Files1 D-Bus service.

## Development

See [D-Bus contract](docs/DBUS.md) and [Package builds](docs/BUILD.md) for local build and packaging instructions.
