Name: drivesync-nautilus
Version: 0.1.3
Release: 1%{?dist}
Summary: DriveSync integration for Nautilus
License: GPL-3.0-or-later
URL: https://github.com/drivesync-org/nautilus
Source0: %{name}-%{version}.tar.gz
BuildRequires: rust
BuildRequires: cargo
BuildRequires: gcc
BuildRequires: make
BuildRequires: python3
BuildRequires: pkgconfig(libnautilus-extension-4)
BuildRequires: pkgconfig(gtk4)
BuildRequires: pkgconfig(gio-unix-2.0)
BuildRequires: pkgconfig(gmodule-2.0)
Requires: nautilus
%description
Native Nautilus extension showing DriveSync managed roots.
%prep
%autosetup
%build
%make_build
%check
make test
%install
%make_install EXTDIR=%{_libdir}/nautilus/extensions-4
%files
%license LICENSE
%doc README.md CHANGELOG.md docs/DBUS.md docs/INSTALL.md
%{_libdir}/nautilus/extensions-4/libdrivesync-nautilus.so
%{_datadir}/icons/hicolor/scalable/emblems/emblem-drivesync*.svg
%{_datadir}/metainfo/com.rtosta.DriveSync.Nautilus.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/com.rtosta.DriveSync.Nautilus.svg

%changelog
* Tue Dec 29 2026 DriveSync Project <rafa.ecomp@gmail.com> - 0.1.3-1
- Take the logo and the status from folders that were disconnected.
- Follow the DriveSync preference that hides the status on synchronized folders.

* Fri Dec 25 2026 DriveSync Project <rafa.ecomp@gmail.com> - 0.1.2-1
- Show the logo of the service on each managed root folder.
- Fix the synchronizing emblem that could stay on a file after its download.

* Mon Dec 21 2026 DriveSync Project <rafa.ecomp@gmail.com> - 0.1.1-1
- Show the synchronized emblem on local files that are synchronized.

* Mon Dec 14 2026 DriveSync Project <rafa.ecomp@gmail.com> - 0.1.0~alpha.2-1
- Update symbolic emblems and file state notifications.
