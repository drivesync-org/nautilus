# DriveSync Nautilus

DriveSync Nautilus integrates [DriveSync](https://github.com/rafatosta/drivesync) with the GNOME Files (Nautilus) file manager, providing visual identification of managed folders and direct access to the application.

## Features

- DriveSync emblems on managed root folders.
- **Open DriveSync** context menu action.
- Support for multiple synchronization roots.
- Dynamic updates of managed folders through D-Bus.

## Installation

Download the RPM for your Fedora version from [GitHub Actions](https://github.com/rafatosta/drivesync-nautilus/actions) and install it:

```bash
sudo dnf install ./drivesync-nautilus-*.rpm
nautilus -q
```

The extension requires a compatible DriveSync Files1 D-Bus service.

## Development

See [Package builds](docs/BUILD.md) for local build and packaging instructions.
