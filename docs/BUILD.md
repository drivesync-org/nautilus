# Package builds

The local build and GitHub Actions use the same Podman image definition and scripts. The host needs Podman, Git, Bash and Make. The container supplies the target distribution's native development libraries.

## Fedora

From the repository root:

```sh
make rpm # Fedora 45 (default)
make rpm FEDORA=44
make rpm FEDORA=rawhide
make packages
```

Alternatively, run `bash scripts/build.sh fedora 45` without Make.

The first invocation downloads the Fedora base image and installs build dependencies. Subsequent builds reuse cached image layers. The container is removed after each run. Binary RPMs are copied to `dist/fedora-45/`, `dist/fedora-44/` or `dist/fedora-rawhide/`. The source tree is mounted read-only; compilation takes place in a temporary RPM build directory. On SELinux hosts the bind mounts use shared container labels.

The source archive includes tracked working-tree files, including uncommitted edits. Stage new source files before building; untracked files are excluded. A tracked file missing from disk causes the build to fail. The scripts do not require a clean Git tree.

## Visual Studio Code

Open the repository folder in VS Code. Select **Build RPM (Podman)** in Run and Debug and press F5. This runs `make rpm` in the integrated terminal using the built-in JavaScript debugger's no-debug launch mode; it does not debug Nautilus or require Node.js as a build dependency.

Alternatively, press Ctrl+Shift+B to run the default **Build RPM** task without the launch configuration. Both commands use the default Fedora target from the Makefile. Packages appear in the same `dist/` directory. Podman and Make must be accessible from the VS Code environment.

## Installation and verification

Install only the main package matching the host distribution and architecture, not debug packages:

```sh
sudo dnf install ./dist/fedora-45/drivesync-nautilus-0.1.0-1.fc45.x86_64.rpm
nautilus -q
```

Replace the example filename with the actual package for your architecture. For unsigned local builds or same-version reinstalls, follow [Installation and updates](INSTALL.md#unsigned-development-rpms).

For a standalone integration test, stop DriveSync and run `python3 tests/mock_service.py ~/DriveSync-Teste` after creating that directory (requires python3-gobject). Open its parent in Nautilus and check the emblem and context menu. Stop the mock to check inactive emblems.

## Build organization

- `containers/`: distribution-specific dependencies.
- `scripts/build.sh`: container target selection and execution.
- `scripts/build-rpm.sh`: RPM source archive, build, tests and artifact collection.
- `packaging/rpm/`: RPM metadata and installation layout.
- `dist/`: generated packages, excluded from Git.

Supported targets are Fedora 44, 45 and Rawhide, using the host CPU architecture. Other targets are rejected. Rawhide is experimental: its CI job is allowed to fail without blocking numbered Fedora builds. Matrix jobs run independently. The image tags and distribution repositories are not pinned to immutable snapshots; local and CI builds share the procedure, not a guarantee of byte-identical artifacts. Native Nautilus runtime validation is separate from package compilation.

## AppStream metadata and package icon

The add-on metadata is in `data/com.rtosta.DriveSync.Nautilus.metainfo.xml`. The package icon is stored at `data/icons/hicolor/scalable/apps/com.rtosta.DriveSync.Nautilus.svg`; keep its filename when replacing the artwork. The Makefile and RPM spec install both files into the standard AppStream and hicolor directories. No desktop launcher is installed. Software-center visibility depends on the store and repository AppStream catalog support; installing the RPM alone does not guarantee a catalog listing.
