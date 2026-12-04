# DriveSync Nautilus

DriveSync Nautilus integrates [DriveSync](https://github.com/rafatosta/drivesync) with the GNOME Files (Nautilus) file manager, providing visual identification of managed folders and direct access to the application.

## Features

- Synchronized, pending, attention and inactive emblems on managed root folders.
- State-aware context actions on root folders and their backgrounds.
- Cached root identification when the service is stopped.
- Support for multiple synchronization roots.
- Dynamic updates of managed folders through D-Bus.

## Installation

Download the RPM matching your Fedora release from [GitHub Actions](https://github.com/drivesync-org/nautilus/actions/workflows/rpm.yml).

See [Installation and updates](docs/INSTALL.md) for installation, upgrades, same-version reinstalls, unsigned development RPMs, removal and restarting Nautilus.

Live status requires a compatible DriveSync Files1 D-Bus service. Enable **Share Synchronization Details** in DriveSync preferences under Background → Desktop Integration. Cached roots can still be identified when the service is stopped.

## Development

Clone the repository with `git clone https://github.com/drivesync-org/nautilus.git` and enter `nautilus`.

See [D-Bus contract](docs/DBUS.md) and [Package builds](docs/BUILD.md) for local build and packaging instructions.
