#!/bin/bash
# Installs Vibe the way a person would, in a clean container of a distribution:
#   ci/distro-test.sh debian:12        (podman, or ENGINE=docker)
# The release comes from this checkout: the binary is built on Debian 12 like
# the published one, and Alpine builds the same source itself.
set -euo pipefail
image="$1"
engine="${ENGINE:-podman}"
root="$(cd "$(dirname "$0")/.." && pwd)"
version="$(sed -n 's/^project(vibe VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")"
full="$image"
[ "$engine" = podman ] && case "$image" in opensuse/*) full="docker.io/$image" ;; *) full="docker.io/library/$image" ;; esac

release="$root/dist/releases/download/v$version"
if [ ! -s "$release/SHA256SUMS" ]; then
  mkdir -p "$release"
  debian=debian:12
  [ "$engine" = podman ] && debian=docker.io/library/debian:12
  "$engine" run --rm -v "$root:/src:ro" -v "$release:/dist" "$debian" bash /src/ci/build-release.sh
  git -C "$root" archive --format=tar.gz --prefix="vibe-$version/" HEAD >"$release/vibe-$version-source.tar.gz"
  (cd "$release" && sha256sum -- *.tar.gz >SHA256SUMS)
fi

"$engine" run --rm -v "$root:/src:ro" "$full" sh -c '
  set -e
  if command -v apt-get >/dev/null; then apt-get update -qq; apt-get install -y -qq sudo curl >/dev/null
  elif command -v pacman >/dev/null; then pacman -Sy --noconfirm sudo >/dev/null
  elif command -v dnf >/dev/null; then dnf install -y -q sudo tar gzip >/dev/null
  elif command -v zypper >/dev/null; then zypper -nq install sudo tar gzip gawk >/dev/null
  elif command -v apk >/dev/null; then apk add -q bash sudo curl shadow
  fi
  useradd -m -s /bin/bash person
  mkdir -p /etc/sudoers.d
  echo "person ALL=(ALL) NOPASSWD: ALL" >/etc/sudoers.d/person
  cat >/tmp/person.sh <<"END"
set -eo pipefail
export VIBE_RELEASES=file:///src/dist/releases
# Through a pipe, like the command in the README.
cat /src/install.sh | bash -s -- --version '"$version"' | grep -v "^ *Get:\|^Unpacking\|^Selecting\|^Setting up"
[ "$(cat ~/.local/share/vibe/setup.status)" = ok ]
export PATH="$HOME/.local/bin:$PATH"
vibe --version
vibe --selftest
report="$(vibe doctor || true)"
echo "$report"
grep -E "ok +(Git|GitHub CLI|Vibe folder) " <<<"$report"
test -d ~/Vibe
echo "--- again"
cat /src/install.sh | bash -s -- --version '"$version"' | tail -n 12
bash ~/.local/share/vibe/uninstall.sh
[ ! -e ~/.local/bin/vibe ] && [ -d ~/Vibe ]
echo "INSTALLED AND REMOVED"
END
  exec sudo -u person -i bash /tmp/person.sh'
