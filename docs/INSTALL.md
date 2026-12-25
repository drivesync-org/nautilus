# Installing and updating on Fedora

Supported packaging targets are Fedora 44, 45 and Rawhide (x86_64). Rawhide is experimental. The extension uses the native Nautilus 4 ABI and the production DriveSync Flatpak; it does not require the application to be running or installed to load.

For repository installation, after the first tagged COPR build:

```sh
sudo dnf copr enable rafatosta/drivesync
sudo dnf install drivesync-nautilus
nautilus -q
```

Update with `sudo dnf upgrade`. COPR signs repository packages. [GitHub Releases](https://github.com/drivesync-org/nautilus/releases) provide standalone RPMs and SHA256 checksums; those RPMs are unsigned. Branch artifacts are for development.

Download the RPM artifact matching your Fedora release and architecture from [GitHub Actions](https://github.com/drivesync-org/nautilus/actions/workflows/rpm.yml) and extract the ZIP archive. Open a terminal in the extracted directory. Install only the main `drivesync-nautilus` package; `debuginfo` and `debugsource` packages are optional and intended for debugging.

## Downloading the ZIP artifact

1. Open the RPM workflow linked above.
2. Select a successful workflow run for the desired branch or commit.
3. In the Artifacts section, download the archive matching your Fedora release (for example, `drivesync-nautilus-fc45`). GitHub may require you to sign in.
4. Extract the ZIP and open a terminal in the extracted directory.

The archive can contain the following RPM packages:

| Package | Purpose | Required |
| --- | --- | --- |
| `drivesync-nautilus` | Nautilus extension | Yes |
| `drivesync-nautilus-debuginfo` | Debugging symbols | No |
| `drivesync-nautilus-debugsource` | Source files for debugging | No |

Do not install all RPMs with `./*.rpm` for normal use. If you intentionally install debugging packages, update them alongside the main package to the matching build. Otherwise, they can be omitted or removed independently.

The examples below use Fedora 45, x86_64 and version 0.1.0-1. Substitute the actual filename for your build.

## Installation

For a signed package with a trusted signing key:

```bash
sudo dnf install ./drivesync-nautilus-0.1.0-1.fc45.x86_64.rpm
```

## Updating or reinstalling

For a newer signed RPM:

```bash
sudo dnf upgrade ./drivesync-nautilus-0.1.0-1.fc45.x86_64.rpm
```

For a rebuild with the same version and release:

```bash
sudo rpm -Uvh --replacepkgs ./drivesync-nautilus-0.1.0-1.fc45.x86_64.rpm
```

## Unsigned development RPMs

GitHub Actions development artifacts may be unsigned. If RPM reports `does not verify: no signature`, and you have verified the artifact's provenance and trust the build, use the following command for initial installation, upgrade or same-version reinstall:

```bash
sudo rpm -Uvh --replacepkgs --nosignature ./drivesync-nautilus-0.1.0-1.fc45.x86_64.rpm
```

`--nosignature` bypasses signature verification for this invocation only; it does not permanently change Fedora's security configuration. Do not use it for untrusted packages or as a workaround for an invalid signature. RPM does not automatically resolve missing dependencies; install any required dependencies through DNF first. Signed packages are preferable for public distribution.

## Restart and verify

Close Nautilus windows and restart the file manager after installation or update:

```bash
nautilus -q
rpm -q drivesync-nautilus
```

Open Files again from the desktop or run `nautilus`. No system reboot or prior uninstall is required. Live status depends on the compatible D-Bus service being available and synchronization details being shared in DriveSync preferences. Cached roots may remain visible when the service is stopped.

## Uninstalling

First turn off **Show Service Logos on Folders** in DriveSync → Preferences → Desktop Integration, with Files open, so that the folders get their own icons back. Without the extension, the logos stay until you remove each custom icon in the folder's Properties.

Remove the extension:

```bash
sudo dnf remove drivesync-nautilus
nautilus -q
```

If you previously installed the optional debugging packages, remove those as well (specify only installed packages):

```bash
sudo dnf remove drivesync-nautilus-debuginfo drivesync-nautilus-debugsource
```

Check which packages remain installed:

```bash
rpm -qa 'drivesync-nautilus*'
```

No signature bypass is needed for removal. Uninstalling the extension does not uninstall DriveSync itself or delete synchronized files.

Enable **Share Synchronization Details** under DriveSync → Preferences → Desktop Integration for roots and per-file status. This shares local paths and names with session applications. Turning it off clears published roots and live file details; cached root markers are cleared after a successful empty root reply. GNOME Shell basic health does not require this option.

With the production Flatpak, verify window close (background status remains), application quit (only inactive cached root markers remain), restart (fresh owner revisions), privacy off (no managed roots or file details), and absence before opening Files (no automatic DriveSync launch). Removing this extension does not interrupt synchronization.
