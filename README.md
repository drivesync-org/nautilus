# DriveSync Nautilus

Initial native integration for Nautilus 4 extension ABI. Rust owns root state and exact matching; a small C adapter implements GObject interfaces and asynchronous GIO transport. No per-file D-Bus calls. The emblem indicates management, not synchronization health.

## Features

- Custom DriveSync emblem on configured synchronization root folders, indicating that they are managed by DriveSync.
- **Open DriveSync** context menu action for a single selected synchronization root.
- Support for multiple synchronization roots.
- Asynchronous D-Bus integration with dynamic root updates and removal of emblems when the service disconnects.
- In-memory root matching without per-file D-Bus requests or independent filesystem scans.

The current prototype does not display individual file synchronization states. Root discovery requires a compatible Files1 service; a mock service is provided for testing.

## Fedora build
Install rust, cargo, gcc, make, nautilus-devel, glib2-devel, pkgconf-pkg-config and rpm-build. Run make and make test. GitHub Actions builds RPMs for Fedora 43 and 44. For a local RPM, create ~/rpmbuild/SOURCES, archive HEAD with git archive --prefix=drivesync-nautilus-0.1.0/ HEAD | gzip > ~/rpmbuild/SOURCES/drivesync-nautilus-0.1.0.tar.gz, then run rpmbuild -ba packaging/rpm/drivesync-nautilus.spec. Install the matching binary RPM using sudo dnf install ./PACKAGE.rpm and restart Nautilus with nautilus -q.

## Test
Stop DriveSync before running python3 tests/mock_service.py ~/Drive (requires python3-gobject). Open the parent directory in Nautilus. Only the exact root should receive the emblem and Open DriveSync menu. Stop the mock to verify removal. The menu launches the installed production desktop application via GIO. No real Files1 producer is implemented here.

## Contract
Session bus com.rtosta.DriveSync.Desktop, object /com/rtosta/DriveSync/Files, interface com.rtosta.DriveSync.Files1. GetSyncRoots returns (tas); SyncRootsChanged carries (tas). Revision is monotonic per owner. No auto-start. Root paths are exposed by the producer, which must enforce its privacy policy. This prototype does not yet negotiate ApiVersion.

## Status
Initial proof of concept; native build and runtime compatibility must be validated before release. The RPM is not a Flatpak. No Engine changes.
