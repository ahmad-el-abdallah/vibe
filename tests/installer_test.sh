#!/bin/bash
# Tests install.sh and uninstall.sh on a made-up release and home, with only
# the programs each case puts on PATH. It never needs the network, sudo or the
# user's own home.
#   tests/installer_test.sh build/vibe
set -uo pipefail

binary="$(realpath "$1")"
root="$(cd "$(dirname "$0")/.." && pwd)"
version="$("$binary" --version | cut -d' ' -f2)"
dir="$(mktemp -d)"
trap 'rm -rf -- "${dir:?}"' EXIT
failures=0
machine="$(uname -m)"

check() { # what, command...
  local what="$1"
  shift
  if "$@" >/dev/null 2>&1; then echo "ok    $what"; else echo "FAIL  $what"; failures=$((failures + 1)); fi
}
not() { ! "$@"; }
said() { grep -qF -- "$1" "$dir/out"; }

# A release as CI makes one.
release="$dir/releases/download/v$version"
app="$dir/vibe-$version-linux-$machine"
mkdir -p "$release" "$app/bin" "$app/share/applications" "$app/share/icons/hicolor/scalable/apps" "$app/share/icons/hicolor/symbolic/apps"
cp "$binary" "$app/bin/vibe"
cp "$root/share/vibe.desktop" "$app/share/applications/"
cp "$root/share/vibe.svg" "$app/share/icons/hicolor/scalable/apps/"
cp "$root/share/vibe-symbolic.svg" "$app/share/icons/hicolor/symbolic/apps/"
cp "$root/uninstall.sh" "$app/"
tar -C "$dir" -czf "$release/vibe-$version-linux-$machine.tar.gz" "vibe-$version-linux-$machine"
(cd "$release" && sha256sum -- *.tar.gz >SHA256SUMS)

# A PATH with the usual tools and nothing else, so what this computer has
# installed makes no difference.
base="$dir/base"
mkdir -p "$base"
for tool in bash sh cat cp mv rm mkdir rmdir mktemp touch chmod dirname basename uname id head tail cut sort sed grep awk tee tar gzip \
  sha256sum curl git env ldd ls ln readlink nproc python3 gpg realpath sleep; do
  path="$(type -P "$tool")" && ln -s "$path" "$base/$tool"
done

new_home() {
  home="$dir/home-$1"
  stubs="$dir/stubs-$1"
  mkdir -p "$home" "$stubs"
  stub gh 'if [ "$1" = --version ]; then echo "gh version 2.106.0 (test)"; else exit 1; fi'
}
stub() { printf '#!/bin/bash\n%s\n' "$2" >"$stubs/$1"; chmod +x "$stubs/$1"; }
run() { # script, arguments...
  env -i HOME="$home" PATH="$stubs:$base${more_path:+:$more_path}" SHELL=/bin/bash LANG=C.UTF-8 VIBE_RELEASES="file://$dir/releases" VIBE_SOURCE="$dir/code" \
    bash "$@" >"$dir/out" 2>&1 </dev/null
}
# shellcheck disable=SC2120
install() { run "$root/install.sh" --version "$version" "$@"; }

echo "# a first install, and again"
new_home first
stub folio ''
stub nautilus ''
stub gio "echo \"\$*\" >>'$home/gio'"
mkdir -p "$home/.config/gtk-3.0"
check "installs" install
check "says it is done" said "[5/5] Check         vibe $version opens and works"
check "status is ok" grep -qx ok "$home/.local/share/vibe/setup.status"
check "keeps a log" grep -qF "[1/5] Folder        ~/Vibe created" "$home/.local/share/vibe/install.log"
check "the program works" "$home/.local/bin/vibe" --version
check "the menu entry has the full path" grep -qxF "Exec=\"$home/.local/bin/vibe\"" "$home/.local/share/applications/vibe.desktop"
check "explains PATH" said "is not on your PATH"
check "asks GNOME Files for the icon" grep -qF "set $home/Vibe metadata::custom-icon-name folder-vibe" "$home/gio"
check "the Folio plugin answers" bash -c "'$home/.local/share/folio/plugins/vibe/places' | python3 -m json.tool | grep -qF '~/Vibe'"
check "the icon is the one in share/" cmp "$root/share/folder-vibe.svg" "$home/.local/share/icons/hicolor/scalable/places/folder-vibe.svg"
mkdir -p "$home/Vibe/project" && echo mine >"$home/Vibe/project/file"
check "installs again" install
# shellcheck disable=SC2088
check "keeps the folder" said "~/Vibe is already there and stays as it is"
check "lists every file once" bash -c "[ -z \"\$(sort '$home/.local/share/vibe/installed' | uniq -d)\" ]"
check "repairs a broken program" bash -c "echo broken >'$home/.local/bin/vibe'"
install
check "and it works again" "$home/.local/bin/vibe" --version

echo "# removing it"
check "removes" run "$home/.local/share/vibe/uninstall.sh"
check "the program is gone" not test -e "$home/.local/bin/vibe"
check "the menu entry is gone" not test -e "$home/.local/share/applications/vibe.desktop"
check "our Folio plugin is gone" not test -e "$home/.local/share/folio/plugins/vibe"
check "the projects are untouched" grep -qx mine "$home/Vibe/project/file"
check "removing twice is fine" run "$root/uninstall.sh"

echo "# another program named vibe"
new_home taken
mkdir -p "$home/.local/bin"
echo "someone else's" >"$home/.local/bin/vibe"
check "installs" install
check "as vibe-app" "$home/.local/bin/vibe-app" --version
check "the other stays" grep -qx "someone else's" "$home/.local/bin/vibe"
check "the menu opens ours" grep -qF 'bin/vibe-app"' "$home/.local/share/applications/vibe.desktop"
run "$home/.local/share/vibe/uninstall.sh"
check "and survives the removal" grep -qx "someone else's" "$home/.local/bin/vibe"
new_home elsewhere
mkdir -p "$dir/mistral" && printf '#!/bin/sh\n' >"$dir/mistral/vibe" && chmod +x "$dir/mistral/vibe"
more_path="$dir/mistral" install
check "also when it is elsewhere on PATH" test -x "$home/.local/bin/vibe-app" -a ! -e "$home/.local/bin/vibe"
new_home chosen
mkdir -p "$home/.local/bin" && echo x >"$home/.local/bin/my-vibe"
check "never replaces a chosen name either" not install --name my-vibe
check "and leaves it" grep -qx x "$home/.local/bin/my-vibe"

echo "# file managers"
new_home managers
stub dolphin ''
stub thunar 'echo "Thunar 4.20.4 (Xfce 4.20)"'
stub pcmanfm ''
stub caja ''
stub nemo ''
stub gio "[ \"\$1\" = info ] && { [ \"\$3\" = metadata::custom-icon-name ] && echo '  metadata::custom-icon-name: my-own'; exit 0; }; echo \"\$*\" >>'$home/gio'"
mkdir -p "$home/Vibe" "$home/.config/gtk-3.0"
printf '[Desktop Entry]\nComment=Keep me\n\n[Dolphin]\nViewMode=1' >"$home/Vibe/.directory"
printf 'file://%s/Music Music' "$home" >"$home/.config/gtk-3.0/bookmarks"
install && install
check "Dolphin's file gets the icon" grep -qx "Icon=folder-vibe" "$home/Vibe/.directory"
check "under the right heading, once" bash -c "[ \"\$(sed -n '2p' '$home/Vibe/.directory')\" = Icon=folder-vibe ] && [ \"\$(grep -c Icon= '$home/Vibe/.directory')\" = 1 ]"
check "and keeps its other settings" bash -c "grep -qx 'Comment=Keep me' '$home/Vibe/.directory' && grep -qx ViewMode=1 '$home/Vibe/.directory'"
check "one bookmark for older Thunar and PCManFM" bash -c "[ \"\$(grep -c /Vibe '$home/.config/gtk-3.0/bookmarks')\" = 1 ]"
check "the other bookmark stays" grep -qx "file://$home/Music Music" "$home/.config/gtk-3.0/bookmarks"
check "says so honestly" said "Thunar, PCManFM can't show folder icons, so the folder is a bookmark there"
check "the user's own icon stays" said "Nemo already has another icon for it, which stays"
check "Caja gets an address" grep -qF "metadata::custom-icon file://$home/.local/share/icons/hicolor/scalable/places/folder-vibe.svg" "$home/gio"
new_home thunar
stub thunar 'echo "Thunar 4.22.0 (Xfce 4.22)"'
stub gio "echo \"\$*\" >>'$home/gio'"
install
check "newer Thunar shows the icon itself" grep -qF "metadata::thunar-custom-icon-name folder-vibe" "$home/gio"
new_home plugin
stub folio ''
mkdir -p "$home/.local/share/folio/plugins/vibe"
printf '#!/bin/sh\necho '"'"'{"places":[{"path":"~/Vibe","icon":"vibe.svg"}]}'"'"'\n' >"$home/.local/share/folio/plugins/vibe/places"
cp "$home/.local/share/folio/plugins/vibe/places" "$dir/places"
install
check "a Folio plugin that is there already stays" cmp "$dir/places" "$home/.local/share/folio/plugins/vibe/places"
run "$home/.local/share/vibe/uninstall.sh"
check "also when Vibe is removed" test -f "$home/.local/share/folio/plugins/vibe/places"

echo "# choices"
new_home choices
git init -q "$dir/code" && git -C "$dir/code" -c user.name=t -c user.email=t@example.invalid commit -q --allow-empty -m x
# shellcheck disable=SC2088
check "takes a folder with a hard name" install --folder "~/My \"code\" \$(touch pwned); 100% æ" --source --no-folder-icon
check "makes exactly that" test -d "$home/My \"code\" \$(touch pwned); 100% æ"
check "runs nothing in it" bash -c "[ -z \"\$(find '$dir' -name pwned)\" ]"
check "Vibe knows it" bash -c "env -i HOME='$home' LANG=C.UTF-8 '$home/.local/bin/vibe' folder | grep -qF 'My \"code\"'"
check "clones the code into Documents" test -d "$home/Documents/vibe/.git"
check "leaves the icon alone" not test -e "$home/.local/share/icons/hicolor/scalable/places/folder-vibe.svg"
check "a later repair keeps the folder" install
check "the same one" not test -e "$home/Vibe"

echo "# stopping before anything is changed"
new_home old
stub pacman 'echo "Version         : 6.2.4-1"'
check "an older Qt stops it" not install
check "with the reason" said "has Qt 6.2, and Vibe needs 6.4 or newer. Nothing was changed."
check "nothing was made" not test -e "$home/Vibe" -o -e "$home/.local/bin"
check "status is failed" grep -qx failed "$home/.local/share/vibe/setup.status"
new_home tampered
echo "0000  vibe-$version-linux-$machine.tar.gz" >"$dir/sums" && mv "$release/SHA256SUMS" "$dir/good" && cp "$dir/sums" "$release/SHA256SUMS"
check "a wrong checksum stops it" not install
check "with the reason" said "does not match its checksum"
check "nothing is installed" not test -e "$home/.local/bin/vibe"
mv "$dir/good" "$release/SHA256SUMS"
new_home file
echo x >"$home/Vibe"
check "a file named Vibe stops it" not install
check "and stays" grep -qx x "$home/Vibe"

echo
if [ "$failures" -gt 0 ]; then
  echo "$failures failed. The last output was:"
  cat "$dir/out"
  exit 1
fi
echo "All passed"
