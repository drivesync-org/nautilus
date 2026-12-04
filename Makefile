PREFIX ?= /usr
EXTDIR ?= $(shell pkg-config --variable=extensiondir libnautilus-extension-4)
PKGS = libnautilus-extension-4 gio-unix-2.0 gmodule-2.0
.PHONY: all test install clean
all: build/libdrivesync-nautilus.so
build/libdrivesync-nautilus.so: src/adapter.c src/lib.rs Cargo.toml Cargo.lock
	cargo build --release --locked --offline
	mkdir -p build
	$(CC) $(CFLAGS) -fPIC -shared -o $@ src/adapter.c $$(pkg-config --cflags $(PKGS)) target/release/libdrivesync_nautilus.a $$(pkg-config --libs $(PKGS)) -ldl -lpthread -lm $(LDFLAGS) -Wl,-z,defs
test:
	cargo test --locked --offline
install: all
	test -n "$(EXTDIR)"
	install -Dm755 build/libdrivesync-nautilus.so "$(DESTDIR)$(EXTDIR)/libdrivesync-nautilus.so"
	for icon in data/emblem-drivesync*.svg; do install -Dm644 "$icon" "$(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/emblems/${icon##*/}"; done
clean:
	cargo clean
	rm -rf build

FEDORA ?= 45
.PHONY: rpm packages
rpm:
	bash scripts/build.sh fedora $(FEDORA)
packages:
	bash scripts/build.sh fedora 43
	bash scripts/build.sh fedora 44
	bash scripts/build.sh fedora 45
	bash scripts/build.sh fedora rawhide
