# Installing and updating on Fedora

Download the RPM artifact matching your Fedora release and architecture from [GitHub Actions](https://github.com/rafatosta/drivesync-nautilus/actions/workflows/rpm.yml) and extract the ZIP archive. Open a terminal in the extracted directory. Install only the main `drivesync-nautilus` package; `debuginfo` and `debugsource` packages are optional and intended for debugging.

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

Open Files again from the desktop or run `nautilus`. No system reboot or prior uninstall is required. DriveSync-specific functionality depends on the compatible D-Bus service being available.
