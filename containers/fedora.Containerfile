ARG FEDORA=45
FROM registry.fedoraproject.org/fedora:${FEDORA}
RUN dnf install -y python3 git rpm-build rust cargo gcc make nautilus-devel gtk4-devel glib2-devel pkgconf-pkg-config tar gzip findutils && dnf clean all
WORKDIR /src
