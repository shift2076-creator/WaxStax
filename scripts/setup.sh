#!/usr/bin/env bash
# Run once on the host. Creates a Fedora Distrobox container with the build tools.
# Safe to run again. Remove everything with: distrobox rm waxstax
set -euo pipefail

name=waxstax
image=registry.fedoraproject.org/fedora-toolbox:45

if ! distrobox list | awk -F'|' '{gsub(/ /, "", $2); print $2}' | grep -qx "$name"; then
    distrobox create --yes --name "$name" --image "$image"
fi

distrobox enter "$name" -- sudo dnf install -y \
    gcc-c++ cmake ninja-build git pkgconf-pkg-config \
    'pkgconfig(freetype2)' 'pkgconfig(fontconfig)' \
    'pkgconfig(x11)' 'pkgconfig(xcomposite)' 'pkgconfig(xcursor)' 'pkgconfig(xext)' \
    'pkgconfig(xi)' 'pkgconfig(xinerama)' 'pkgconfig(xrandr)' 'pkgconfig(xrender)' \
    'pkgconfig(alsa)' pipewire-alsa
