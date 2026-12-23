#!/bin/bash
# Builds Vibe and runs its tests in a clean container, on Debian 12 (the
# oldest Qt it supports, 6.4) or Arch (the newest):
#   podman run --rm -v "$PWD:/src:ro" docker.io/library/debian:12 bash /src/ci/test.sh
set -euo pipefail

if command -v apt-get >/dev/null; then
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -qq
  apt-get install -y -qq --no-install-recommends g++ make cmake git curl ca-certificates python3 procps dbus locales >/dev/null \
    qt6-base-dev qt6-declarative-dev libqt6svg6-dev \
    qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-templates \
    qml6-module-qtquick-window qml6-module-qtqml qml6-module-qtqml-workerscript qml6-module-qtqml-models
else
  pacman -Syu --noconfirm --needed base-devel cmake git curl python qt6-base qt6-declarative qt6-svg procps-ng dbus >/dev/null
fi

# Root can write anywhere, so the tests run as an ordinary user.
useradd -m tester
cp -a /src /home/tester/vibe
rm -rf /home/tester/vibe/build
chown -R tester /home/tester/vibe
su tester -c 'cd ~/vibe && LANG=C.UTF-8 bin/test'
