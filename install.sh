#!/bin/bash
# Installs Vibe for the current user, with everything it needs, and gives the
# Vibe folder its own icon. Safe to run again: it repairs or updates.
#
#   curl -fsSL https://raw.githubusercontent.com/ahmad-el-abdallah/vibe/main/install.sh | bash
#
# Options, after `bash -s --` when piped:
#   --folder DIR       where clones go (default ~/Vibe)
#   --no-folder-icon   leave the folder's icon alone
#   --source [DIR]     also clone Vibe's own code (default ~/Documents/vibe)
#   --name NAME        install the command as NAME instead of vibe
#   --version X.Y.Z    this version instead of the newest
#   --build            build from the release's source instead of the binary
#   --help
#
# sudo is only used for system packages. CoolPilot follows the setup through
# ~/.local/share/vibe/setup.status (running, ok or failed) and install.log.
set -uo pipefail

repo="https://github.com/ahmad-el-abdallah/vibe"
# Tests point this at a folder of their own.
releases="${VIBE_RELEASES:-$repo/releases}"

folder="" folder_icon=1 source_dir="" name="" version="" build=0
bin="$HOME/.local/bin"
share="$HOME/.local/share"
data="$share/vibe"
manifest="$data/installed"
work=""
finished=0
manager="" distro="this system"

usage() {
  cat <<'END'
Installs or repairs Vibe for the current user.

  --folder DIR       where clones go (default ~/Vibe)
  --no-folder-icon   leave the folder's icon alone
  --source [DIR]     also clone Vibe's own code (default ~/Documents/vibe)
  --name NAME        install the command as NAME instead of vibe
  --version X.Y.Z    this version instead of the newest
  --build            build from the release's source instead of the binary
END
}
step() { printf '[%s/5] %-13s %s\n' "$1" "$2" "$3"; }
detail() { printf '      %-13s %s\n' "" "$1"; }
fail() {
  printf '\nVibe was not installed: %s\n' "$1" >&2
  exit 1
}
have() { command -v "$1" >/dev/null 2>&1; }
tilde() { case "$1" in "$HOME") echo "~" ;; "$HOME"/*) printf '~%s\n' "${1#"$HOME"}" ;; *) printf '%s\n' "$1" ;; esac; }
# Asks in the terminal, also when this script itself arrives through a pipe.
# 0 yes, 1 no, 2 there is nobody to ask.
ask() {
  local answer
  [ -n "${VIBE_TTY:-}" ] && { : </dev/tty; } 2>/dev/null || return 2
  read -r -p "$1 " answer </dev/tty
  [[ "$answer" =~ ^([Yy]|$) ]]
}

# ------------------------------------------------------------ this computer

find_system() {
  if [ -r /etc/os-release ]; then
    # shellcheck disable=SC1091
    distro="$(. /etc/os-release && printf '%s' "${PRETTY_NAME:-${NAME:-$distro}}")"
  fi
  local m
  for m in pacman apt-get dnf zypper xbps-install apk; do
    if have "$m"; then manager="$m"; break; fi
  done
}

# The packages for a job, by the distribution's own names.
packages() {
  case "$1:$manager" in
    gh:pacman | gh:xbps-install | gh:apk) echo github-cli ;;
    gh:*) echo gh ;;
    run:pacman) echo qt6-base qt6-declarative qt6-svg qt6-wayland ;;
    run:apt-get) echo libqt6svg6 libqt6quickcontrols2-6 libqt6concurrent6 libqt6dbus6 qt6-wayland \
      qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-templates \
      qml6-module-qtquick-window qml6-module-qtqml qml6-module-qtqml-workerscript qml6-module-qtqml-models ;;
    run:dnf) echo qt6-qtbase-gui qt6-qtdeclarative qt6-qtsvg qt6-qtwayland ;;
    run:zypper) echo libQt6Svg6 libQt6QuickControls2-6 libQt6Concurrent6 libQt6DBus6 libQt6Network6 qt6-declarative-imports qt6-wayland ;;
    run:xbps-install) echo qt6-base qt6-declarative qt6-svg qt6-wayland ;;
    run:apk) echo qt6-qtbase-x11 qt6-qtdeclarative qt6-qtsvg qt6-qtwayland ;;
    build:pacman) echo base-devel cmake qt6-base qt6-declarative qt6-svg qt6-wayland ;;
    build:apt-get) echo g++ make cmake qt6-base-dev qt6-declarative-dev libqt6svg6-dev ;;
    build:dnf) echo gcc-c++ make cmake qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg-devel ;;
    build:zypper) echo gcc-c++ make cmake qt6-base-devel qt6-declarative-devel qt6-svg-devel qt6-concurrent-devel qt6-quickcontrols2-devel ;;
    build:xbps-install) echo base-devel cmake qt6-base-devel qt6-declarative-devel qt6-svg-devel ;;
    build:apk) echo g++ make cmake qt6-qtbase-dev qt6-qtdeclarative-dev qt6-qtsvg-dev ;;
  esac
}

# The Qt this distribution offers, before anything is installed.
qt_version() {
  local found=""
  case "$manager" in
    pacman) found="$({ LC_ALL=C pacman -Si qt6-base || LC_ALL=C pacman -Qi qt6-base; } 2>/dev/null | sed -n 's/^Version *: *//p' | head -n1)" ;;
    apt-get) found="$(LC_ALL=C apt-cache policy qml6-module-qtquick 2>/dev/null | sed -n 's/^ *Candidate: *//p')" ;;
    dnf) found="$(LC_ALL=C dnf -q info qt6-qtbase 2>/dev/null </dev/null | sed -n 's/^Version *: *//p' | head -n1)" ;;
    zypper) found="$(LC_ALL=C zypper --non-interactive info libQt6Core6 2>/dev/null </dev/null | sed -n 's/^Version *: *//p' | head -n1)" ;;
    xbps-install) found="$(xbps-query -R --property pkgver qt6-base 2>/dev/null | sed 's/^qt6-base-//')" ;;
    apk) found="$(apk policy qt6-qtbase 2>/dev/null | sed -n '2s/^ *\([0-9][^:]*\):*$/\1/p')" ;;
  esac
  sed -n 's/^\([0-9]*:\)\{0,1\}\([0-9][0-9]*\.[0-9][0-9]*\).*/\2/p' <<<"$found"
}
at_least() { [ "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -n1)" = "$2" ]; }

as_root() {
  if have sudo; then sudo "$@" </dev/null
  elif have doas; then doas "$@" </dev/null
  else return 127
  fi
}
install_packages() {
  local -a command
  case "$manager" in
    pacman) command=(pacman -S --needed --noconfirm) ;;
    apt-get) command=(env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends) ;;
    dnf) command=(dnf install -y) ;;
    zypper) command=(zypper --non-interactive install --no-recommends) ;;
    xbps-install) command=(xbps-install -Sy) ;;
    apk) command=(apk add) ;;
    *) return 1 ;;
  esac
  detail "sudo ${command[*]} $*"
  as_root "${command[@]}" "$@"
}

# --------------------------------------------------------------- downloads

fetch() { curl -fsSL --retry 2 --connect-timeout 20 -o "$2" "$1"; }

# Downloads one file of the release and checks it against SHA256SUMS.
fetch_release() {
  local base="$releases/download/v$version" wanted
  [ -s "$work/SHA256SUMS" ] || fetch "$base/SHA256SUMS" "$work/SHA256SUMS" || return 1
  fetch "$base/$1" "$work/$1" || return 1
  wanted="$(awk -v file="$1" '$2 == file || $2 == "*" file { print $1 }' "$work/SHA256SUMS")"
  [ -n "$wanted" ] && [ "$(sha256sum "$work/$1" | cut -d' ' -f1)" = "$wanted" ] ||
    fail "$1 does not match its checksum. Nothing of it was used. Try again later."
}

newest_version() {
  local url
  url="$(curl -fsSLI -o /dev/null -w '%{url_effective}' "$releases/latest")" || return 1
  url="${url##*/v}"
  [[ "$url" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] && printf '%s' "$url"
}

# -------------------------------------------------------------- the folder

json_text() { local t="${1//\\/\\\\}"; printf '%s' "${t//\"/\\\"}"; }
uri() {
  local text="$1" out="" i c LC_ALL=C
  for ((i = 0; i < ${#text}; i++)); do
    c="${text:i:1}"
    case "$c" in
      [a-zA-Z0-9/._~-]) out+="$c" ;;
      *) printf -v c '%%%02X' "$(($(printf '%d' "'$c") & 255))"; out+="$c" ;;
    esac
  done
  printf 'file://%s' "$out"
}
installed_by_us() { [ -f "$manifest" ] && grep -qxF -- "$1" "$manifest"; }
note_installed() { mkdir -p "$data"; installed_by_us "$1" || printf '%s\n' "$1" >>"$manifest"; }

# The next functions answer 0 when the icon is set, 3 when the user already
# chose another one, which stays, and 1 when it did not work.

# GNOME Files, Nemo and Caja keep a folder's icon in GIO metadata.
set_metadata() {
  local key="$1" value="$2" now
  have gio || return 1
  now="$(gio info -a "metadata::$key" "$folder" 2>/dev/null | sed -n "s/^ *metadata::$key: //p")"
  [ "$now" = "$value" ] && return 0
  [ -n "$now" ] && return 3
  gio set "$folder" "metadata::$key" "$value" 2>/dev/null || return 1
  note_installed "metadata:$key:$folder"
}

# Dolphin and PCManFM-Qt read Icon= from a .directory file. Whatever else an
# existing one says stays as it is.
set_directory_file() {
  local file="$folder/.directory"
  if [ -f "$file" ]; then
    grep -qx 'Icon=folder-vibe' "$file" && return 0
    grep -q '^Icon=' "$file" && return 3
    awk '{ print } /^\[Desktop Entry\]/ && !done { print "Icon=folder-vibe"; done = 1 }
         END { if (!done) print "\n[Desktop Entry]\nIcon=folder-vibe" }' "$file" >"$work/directory" && cat "$work/directory" >"$file"
  else
    printf '[Desktop Entry]\nIcon=folder-vibe\n' >"$file"
  fi
}

# Folio (Omarchy) takes icons for its places from plugins.
set_folio() {
  local plugin="$share/folio/plugins/vibe" shown file
  shown="$(json_text "$(tilde "$folder")")"
  if [ -e "$plugin/places" ]; then
    grep -qF "\"$shown\"" "$plugin/places" && return 0
    installed_by_us "$plugin/places" || return 3
  fi
  mkdir -p "$plugin" || return 1
  printf '{\n  "folio": 1,\n  "poll": { "command": ["./places"], "every": 3600 }\n}\n' >"$plugin/manifest.json"
  {
    printf '#!/bin/sh\n# Gives the Vibe folder its own icon in the Folio sidebar.\ncat <<%sEND%s\n' "'" "'"
    printf '{"places":[{"path":"%s","icon":"vibe.svg"}]}\nEND\n' "$shown"
  } >"$plugin/places"
  cat >"$plugin/vibe.svg" <<'SVG'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#000" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">
  <path d="M3 19V5h6l2 2.5h10V19zM9.5 10.8L7 13.3l2.5 2.5M14.5 10.8L17 13.3l-2.5 2.5"/>
</svg>
SVG
  chmod +x "$plugin/places"
  for file in manifest.json places vibe.svg; do note_installed "$plugin/$file"; done
}

# For file managers without folder icons: a sidebar bookmark, once.
add_bookmark() {
  local file="${XDG_CONFIG_HOME:-$HOME/.config}/gtk-3.0/bookmarks" address
  address="$(uri "$folder")"
  if [ -f "$file" ] && awk -v a="$address" '{ sub(/\/$/, "", $1) } $1 == a { found = 1 } END { exit !found }' "$file"; then return 0; fi
  mkdir -p "$(dirname "$file")"
  [ -s "$file" ] && [ -n "$(tail -c1 "$file")" ] && echo >>"$file"
  printf '%s\n' "$address" >>"$file" && note_installed "bookmark:$address"
}

listed() { local out; printf -v out '%s, ' "$@"; printf '%s' "${out%, }"; }

# Sets the icon for every file manager found, and says what each one got.
set_folder_icon() {
  local -a shown=() bookmarked=() kept=() refused=()
  local target="$share/icons/hicolor/scalable/places/folder-vibe.svg" thunar
  mkdir -p "$(dirname "$target")"
  cp "$1" "$target" && chmod 644 "$target" && note_installed "$target"
  touch "$share/icons/hicolor" 2>/dev/null
  result() { case "$2" in 0) shown+=("$1") ;; 3) kept+=("$1") ;; *) refused+=("$1") ;; esac; }
  have folio && { set_folio; result Folio $?; }
  have nautilus && { set_metadata custom-icon-name folder-vibe; result "GNOME Files" $?; }
  have nemo && { set_metadata custom-icon-name folder-vibe; result Nemo $?; }
  # Caja only knows icons by address, not by name.
  have caja && { set_metadata custom-icon "$(uri "$target")"; result Caja $?; }
  have dolphin && { set_directory_file; result Dolphin $?; }
  have pcmanfm-qt && { set_directory_file; result PCManFM-Qt $?; }
  if have thunar; then
    # Folder icons came with Thunar 4.22, whose test versions are 4.21.
    thunar="$(thunar --version 2>/dev/null | sed -n 's/^[Tt]hunar \([0-9.]*\).*/\1/p')"
    if [ -n "$thunar" ] && at_least "$thunar" 4.21.1; then
      set_metadata thunar-custom-icon-name folder-vibe; result Thunar $?
    else
      add_bookmark && bookmarked+=(Thunar)
    fi
  fi
  have pcmanfm && { add_bookmark && bookmarked+=(PCManFM); }

  if [ ${#shown[@]} -gt 0 ]; then step 2 "Folder icon" "set for $(listed "${shown[@]}")"
  elif [ ${#bookmarked[@]} -gt 0 ]; then step 2 "Folder icon" "not possible in your file manager"
  elif [ ${#kept[@]} -gt 0 ]; then step 2 "Folder icon" "left as it is"
  else step 2 "Folder icon" "installed, but not shown yet"; fi
  if [ ${#bookmarked[@]} -gt 0 ]; then detail "$(listed "${bookmarked[@]}") can't show folder icons, so the folder is a bookmark there"; fi
  if [ ${#kept[@]} -gt 0 ]; then detail "$(listed "${kept[@]}") already has another icon for it, which stays"; fi
  if [ ${#refused[@]} -gt 0 ]; then detail "$(listed "${refused[@]}") did not take the icon. Run this again from the desktop"; fi
  if [ $((${#shown[@]} + ${#bookmarked[@]} + ${#kept[@]} + ${#refused[@]})) = 0 ]; then detail "no file manager Vibe knows was found"; fi
  return 0
}

# ----------------------------------------------------------------- the app

runs_here() { "$1/bin/vibe" --version >/dev/null 2>&1 && "$1/bin/vibe" --selftest >"$work/selftest" 2>&1; }

from_source() {
  local jobs
  detail "building version $version from source, which takes a few minutes"
  # shellcheck disable=SC2046
  install_packages $(packages build) $(packages run) || return 1
  fetch_release "vibe-$version-source.tar.gz" || return 1
  tar -C "$work" -xzf "$work/vibe-$version-source.tar.gz" --no-same-owner || return 1
  jobs="$(nproc 2>/dev/null || echo 2)"
  { cmake -S "$work/vibe-$version" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DVIBE_TESTS=OFF &&
    cmake --build "$work/build" -j"$jobs" &&
    cmake --install "$work/build" --prefix "$app"; } >"$work/build.log" 2>&1 || { tail -n 20 "$work/build.log"; return 1; }
  cp "$work/vibe-$version/uninstall.sh" "$app/"
}

get_app() {
  local machine archive
  machine="$(uname -m)"
  if [ "$build" = 0 ]; then
    case "$machine" in
      x86_64 | aarch64) if [[ "$(ldd --version 2>&1)" == *musl* ]]; then build=1; fi ;;
      *) build=1 ;;
    esac
  fi
  if [ "$build" = 0 ]; then
    archive="vibe-$version-linux-$machine.tar.gz"
    app="$work/ready"
    fetch_release "$archive" || fail "The download failed. Check your internet connection and try again."
    mkdir -p "$app"
    tar -C "$app" --strip-components=1 -xzf "$work/$archive" --no-same-owner || fail "The download could not be unpacked."
    runs_here "$app" && return 0
    # shellcheck disable=SC2046
    install_packages $(packages run)
    runs_here "$app" && return 0
    detail "the ready-made program does not run here"
    [ -s "$work/selftest" ] && tail -n 5 "$work/selftest"
  fi
  app="$work/built"
  from_source || fail "It could not be built. The messages above say why."
  runs_here "$app" || { cat "$work/selftest"; fail "It was built, but its window can't open here."; }
}

# Which name the command gets. Another program called vibe is never replaced.
choose_name() {
  [ -n "$name" ] && [ "$name" != vibe ] && return
  local other="" path answer
  if [ -e "$bin/vibe" ] || [ -L "$bin/vibe" ]; then
    installed_by_us "$bin/vibe" || other="$bin/vibe"
  fi
  while IFS= read -r path; do
    [ "$path" -ef "$bin/vibe" ] || other="${other:-$path}"
  done < <(type -aP vibe 2>/dev/null)
  if [ -z "$other" ]; then name=vibe; return; fi
  detail "another program named vibe is already here: $(tilde "$other")"
  ask "Install Vibe as vibe-app instead? [Y/n]"
  answer=$?
  [ "$answer" = 1 ] && fail "Your other vibe was left as it is. Run this again with --name to choose a name."
  name=vibe-app
}

put() { # from, to, mode
  mkdir -p "$(dirname "$2")"
  # Written beside it and renamed, so a running Vibe is never cut in half.
  cp "$1" "$2.vibe-new" && chmod "$3" "$2.vibe-new" && mv -f "$2.vibe-new" "$2" || fail "$(tilde "$2") could not be written."
  note_installed "$2"
}

install_app() {
  local other old
  if { [ -e "$bin/$name" ] || [ -L "$bin/$name" ]; } && ! installed_by_us "$bin/$name"; then
    fail "$(tilde "$bin/$name") belongs to another program and was left as it is."
  fi
  put "$app/bin/vibe" "$bin/$name" 755
  put "$app/share/icons/hicolor/scalable/apps/vibe.svg" "$share/icons/hicolor/scalable/apps/vibe.svg" 644
  put "$app/share/icons/hicolor/symbolic/apps/vibe-symbolic.svg" "$share/icons/hicolor/symbolic/apps/vibe-symbolic.svg" 644
  put "$app/uninstall.sh" "$data/uninstall.sh" 755
  # The full path: a desktop session often lacks ~/.local/bin on its PATH.
  VIBE_EXEC="\"${bin//%/%%}/$name\"" awk '/^Exec=vibe/ { sub(/^Exec=vibe/, ""); print "Exec=" ENVIRON["VIBE_EXEC"] $0; next } /^TryExec=/ { next } { print }' \
    "$app/share/applications/vibe.desktop" >"$work/vibe.desktop" || fail "The menu entry could not be made."
  put "$work/vibe.desktop" "$share/applications/vibe.desktop" 644
  have update-desktop-database && update-desktop-database "$share/applications" >/dev/null 2>&1
  # Our copy under the other name, from an earlier setup.
  other=vibe-app
  [ "$name" = vibe-app ] && other=vibe
  old="${bin:?}/$other"
  if installed_by_us "$old"; then
    rm -f -- "${bin:?}/${other:?}"
    grep -vxF -- "$old" "$manifest" >"$work/installed"
    cat "$work/installed" >"$manifest"
  fi
  return 0
}

path_help() {
  case ":$PATH:" in *":$bin:"*) return ;; esac
  detail "$(tilde "$bin") is not on your PATH, so a terminal does not find $name yet."
  detail "Run this, then open a new terminal:"
  case "$(basename "${SHELL:-bash}")" in
    fish) detail "  fish_add_path ~/.local/bin" ;;
    zsh) detail "  echo 'export PATH=\"\$HOME/.local/bin:\$PATH\"' >> ~/.zshrc" ;;
    *) detail "  echo 'export PATH=\"\$HOME/.local/bin:\$PATH\"' >> ~/.bashrc" ;;
  esac
}

# --------------------------------------------------------------------- run

finish() {
  local code=$?
  trap - EXIT
  [ -n "$work" ] && [ -d "$work" ] && rm -rf -- "${work:?}"
  if [ "$finished" = 1 ] && [ "$code" = 0 ]; then
    echo ok >"$data/setup.status"
  else
    echo failed >"$data/setup.status"
    [ "$code" = 0 ] && code=1
  fi
  # Lets the log catch up before the shell goes.
  exec >&- 2>&-
  [ -n "${logger:-}" ] && wait "$logger" 2>/dev/null
  exit "$code"
}

main() {
  local value text qt gh_path got old
  local -a tools=() wanted=()
  while [ $# -gt 0 ]; do
    case "$1" in
      --folder) folder="${2:-}"; [ -n "$folder" ] || { echo "--folder needs a folder" >&2; exit 2; }; shift ;;
      --no-folder-icon) folder_icon=0 ;;
      --source) source_dir="$HOME/Documents/vibe"; if [ -n "${2:-}" ] && [ "${2#--}" = "$2" ]; then source_dir="$2"; shift; fi ;;
      --name) name="${2:-}"; [[ "$name" =~ ^[a-z][a-z0-9-]*$ ]] || { echo "--name needs a plain name, such as vibe-app" >&2; exit 2; }; shift ;;
      --version) version="${2:-}"; [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "--version needs a version, such as 1.0.0" >&2; exit 2; }; shift ;;
      --build) build=1 ;;
      -h | --help) usage; exit 0 ;;
      *) echo "Unknown option $1. --help lists them." >&2; exit 2 ;;
    esac
    shift
  done
  if [ "$(id -u)" = 0 ]; then
    echo "Run this as yourself, not as root: Vibe is installed for one user, and sudo is only asked for packages." >&2
    exit 1
  fi
  for value in folder source_dir; do
    text="${!value}"
    # shellcheck disable=SC2088
    case "$text" in "~") text="$HOME" ;; "~/"*) text="$HOME/${text#"~/"}" ;; esac
    [ -n "$text" ] && [ "${text#/}" = "$text" ] && text="$PWD/$text"
    printf -v "$value" '%s' "${text%/}"
  done

  mkdir -p "$data" || exit 1
  echo running >"$data/setup.status"
  [ -t 1 ] && VIBE_TTY=1
  exec > >(trap '' INT; exec tee "$data/install.log") 2>&1
  logger=$!
  trap finish EXIT
  trap 'exit 130' INT TERM HUP
  work="$(mktemp -d)" || fail "There is no room for temporary files."

  find_system
  echo "Checking this computer: $distro, ${XDG_CURRENT_DESKTOP:-no desktop session}, ${manager:-no known package manager}"
  if [ -z "$manager" ]; then
    echo "This package manager is not one Vibe knows. It needs git, gh, curl, tar, and Qt 6.4 or newer"
    echo "with Qt Quick, Qt Quick Controls, Qt SVG and Qt Wayland. Going on with what is here."
  else
    if [ "$manager" = apt-get ] && [ -z "$(qt_version)" ]; then detail "sudo apt-get update"; as_root apt-get update -qq; fi
    qt="$(qt_version)"
    if [ -n "$qt" ] && ! at_least "$qt" 6.4; then
      fail "$distro has Qt $qt, and Vibe needs 6.4 or newer. Nothing was changed. Debian 12, Ubuntu 24.04 and newer have it."
    fi
  fi
  have curl || tools+=(curl)
  have tar || tools+=(tar)
  if [ ${#tools[@]} -gt 0 ]; then install_packages "${tools[@]}" ca-certificates || fail "It needs ${tools[*]}. Install that first."; fi
  if [ -z "$version" ]; then
    version="$(newest_version)" || fail "GitHub can't be reached. Check your internet connection and try again."
  fi

  # The folder the user chose in Vibe stays, unless this setup names one.
  if [ -z "$folder" ]; then
    folder="$HOME/Vibe"
    for old in vibe vibe-app; do
      if installed_by_us "$bin/$old"; then folder="$("$bin/$old" folder 2>/dev/null || echo "$folder")"; break; fi
    done
  fi
  if [ -d "$folder" ]; then
    step 1 "Folder" "$(tilde "$folder") is already there and stays as it is"
  elif [ -e "$folder" ] || [ -L "$folder" ]; then
    fail "$(tilde "$folder") exists but is not a folder. It was left as it is."
  else
    mkdir -p "$folder" || fail "$(tilde "$folder") could not be made."
    step 1 "Folder" "$(tilde "$folder") created"
  fi

  if [ "$folder_icon" = 1 ]; then
    cat >"$work/folder-vibe.svg" <<'SVG'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" role="img" aria-label="Vibe folder">
<path d="M40 404V116a36 36 0 0 1 36-36h118a36 36 0 0 1 27 12l35 40h180a36 36 0 0 1 36 36v236a36 36 0 0 1-36 36H76a36 36 0 0 1-36-36z" fill="#2fb457"/>
<path d="M40 404V212a32 32 0 0 1 32-32h368a32 32 0 0 1 32 32v192a36 36 0 0 1-36 36H76a36 36 0 0 1-36-36z" fill="#82fb9c"/>
<path d="M206 250l-58 58 58 58M306 250l58 58-58 58" fill="none" stroke="#0b2a14" stroke-width="34" stroke-linecap="round" stroke-linejoin="round"/>
</svg>
SVG
    set_folder_icon "$work/folder-vibe.svg"
  else
    step 2 "Folder icon" "left alone"
  fi

  have git || wanted+=(git)
  gh_path="$(PATH="$PATH:$bin" type -P gh || true)"
  if [ -n "$gh_path" ] && [ ${#wanted[@]} = 0 ]; then
    step 3 "GitHub CLI" "$("$gh_path" --version 2>/dev/null | sed -n '1s/^gh version \([0-9.]*\).*/version \1 is already here/p')"
  else
    [ -n "$gh_path" ] || wanted+=("$(packages gh)")
    step 3 "GitHub CLI" "installing ${wanted[*]}"
    if ! install_packages "${wanted[@]}"; then
      have git || install_packages git || fail "Git could not be installed. Install git, then run this again."
      detail "there is no package for it here, so the official release comes with the next step"
    fi
  fi

  step 4 "Vibe app" "version $version from ${releases#https://}"
  choose_name
  get_app
  install_app
  detail "installed as $(tilde "$bin/$name"), and in your app menu"
  if [ -z "$(PATH="$PATH:$bin" type -P gh || true)" ]; then
    "$bin/$name" install-gh || detail "the GitHub CLI is still missing; Vibe helps with it when it opens"
  fi
  if [ "$("$bin/$name" folder 2>/dev/null)" != "$folder" ]; then "$bin/$name" folder "$folder" >/dev/null; fi
  if [ -n "$source_dir" ]; then
    if [ -e "$source_dir" ] || [ -L "$source_dir" ]; then
      detail "$(tilde "$source_dir") is already there and stays as it is"
    elif mkdir -p "$(dirname "$source_dir")" && git clone --quiet "${VIBE_SOURCE:-$repo.git}" "$source_dir"; then
      detail "Vibe's code is in $(tilde "$source_dir")"
    else
      detail "Vibe's code could not be cloned into $(tilde "$source_dir"); the app works without it"
    fi
  fi

  got="$("$bin/$name" --version 2>/dev/null)" && "$bin/$name" --selftest >"$work/selftest" 2>&1 ||
    { cat "$work/selftest"; fail "The installed program does not start."; }
  step 5 "Check" "$got opens and works"
  "$bin/$name" doctor 2>/dev/null | grep -v '^ok\|  PATH  ' | sed 's/^/      /'
  path_help
  finished=1
  echo
  echo "Done. Open Vibe from your app menu, or type: $name"
}

main "$@"
exit
