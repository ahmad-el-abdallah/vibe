#!/bin/bash
# Builds the binary for a release, inside a Debian 12 container, into /dist.
# Debian 12 has the oldest glibc and Qt (6.4) Vibe supports, so the binary
# runs there and on everything newer.
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends g++ make cmake qt6-base-dev qt6-declarative-dev libqt6svg6-dev >/dev/null

cmake -S /src -B /tmp/build -DCMAKE_BUILD_TYPE=Release -DVIBE_TESTS=OFF
cmake --build /tmp/build -j"$(nproc)"
version="$(sed -n 's/^project(vibe VERSION \([0-9.]*\).*/\1/p' /src/CMakeLists.txt)"
name="vibe-$version-linux-$(uname -m)"
cmake --install /tmp/build --prefix "/tmp/$name"
cp /src/uninstall.sh "/tmp/$name/"
"/tmp/$name/bin/vibe" --version
tar -C /tmp -czf "/dist/$name.tar.gz" --owner=0 --group=0 "$name"
ls -l /dist
