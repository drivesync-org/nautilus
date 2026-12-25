PREFIX ?= /usr
EXTDIR ?= $(shell pkg-config --variable=extensiondir libnautilus-extension-4)
PKGS = libnautilus-extension-4 gtk4 gio-unix-2.0 gmodule-2.0
SOURCES = src/adapter.c src/folder_logos.c
.PHONY: all test install clean
all: build/libdrivesync-nautilus.so
build/libdrivesync-nautilus.so: $(SOURCES) src/folder_logos.h src/lib.rs src/folder_icon.rs $(wildcard src/providers/*.svg) Cargo.toml Cargo.lock
	cargo build --release --locked --offline
	mkdir -p build
	$(CC) $(CFLAGS) -fPIC -shared -o $@ $(SOURCES) $$(pkg-config --cflags $(PKGS)) target/release/libdrivesync_nautilus.a $$(pkg-config --libs $(PKGS)) -ldl -lpthread -lm $(LDFLAGS) -Wl,-z,defs
test: all
	cargo test --locked --offline
	$(CC) $(CFLAGS) -DSOURCE_DIR='"$(CURDIR)"' -o build/test-adapter tests/adapter.c src/folder_logos.c $$(pkg-config --cflags $(PKGS)) target/release/libdrivesync_nautilus.a $$(pkg-config --libs $(PKGS)) -ldl -lpthread -lm $(LDFLAGS)
	build/test-adapter
	python3 -m unittest discover -s tests -p 'test_release.py'
install: all
	test -n "$(EXTDIR)"
	install -Dm755 build/libdrivesync-nautilus.so "$(DESTDIR)$(EXTDIR)/libdrivesync-nautilus.so"
	install -d "$(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/emblems"
	install -m644 data/emblem-drivesync*.svg "$(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/emblems/"
	install -Dm644 data/com.rtosta.DriveSync.Nautilus.metainfo.xml "$(DESTDIR)$(PREFIX)/share/metainfo/com.rtosta.DriveSync.Nautilus.metainfo.xml"
	install -Dm644 data/icons/hicolor/scalable/apps/com.rtosta.DriveSync.Nautilus.svg "$(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/com.rtosta.DriveSync.Nautilus.svg"
clean:
	cargo clean
	rm -rf build

FEDORA ?= 45
.PHONY: rpm packages
rpm:
	bash scripts/build.sh fedora $(FEDORA)
packages:
	bash scripts/build.sh fedora 44
	bash scripts/build.sh fedora 45
	bash scripts/build.sh fedora rawhide

.PHONY: live-test
live-test: all
	$(CC) $(CFLAGS) -o build/test-live tests/live.c src/folder_logos.c $$(pkg-config --cflags $(PKGS)) target/release/libdrivesync_nautilus.a $$(pkg-config --libs $(PKGS)) -ldl -lpthread -lm $(LDFLAGS)
	build/test-live

ifeq ($(firstword $(MAKECMDGOALS)),publish-tag)
release_version := $(word 2,$(MAKECMDGOALS))
ifneq ($(words $(MAKECMDGOALS)),2)
$(error Usage: make publish-tag <version>)
endif
ifeq ($(filter 0% 1% 2% 3% 4% 5% 6% 7% 8% 9%,$(release_version)),)
$(error Expected a numeric SemVer version)
endif
export DRIVESYNC_RELEASE_VERSION := $(release_version)
.PHONY: $(release_version)
$(release_version): ;
endif

.PHONY: publish-tag
publish-tag:
	@python3 scripts/publish-tag.py "$$DRIVESYNC_RELEASE_VERSION"
