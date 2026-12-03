ARG FEDORA=45
FROM registry.fedoraproject.org/fedora:${FEDORA}
RUN dnf install -y git rpm-build rust cargo gcc make nautilus-devel glib2-devel pkgconf-pkg-config tar gzip findutils && dnf clean all
WORKDIR /src
