#!/bin/bash
# Removes Vibe: only the files its installer made, listed in
# ~/.local/share/vibe/installed. Your projects, the Vibe folder, the GitHub CLI
# and every system package stay.
#
#   --settings   also remove Vibe's own settings, notes and saved pictures
set -uo pipefail

data="$HOME/.local/share/vibe"
manifest="$data/installed"
settings=0
case "${1:-}" in
  "") ;;
  --settings) settings=1 ;;
  -h | --help) sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p;}' "$0"; exit 0 ;;
  *) echo "Unknown option $1" >&2; exit 2 ;;
esac
if [ "$(id -u)" = 0 ]; then
  echo "Run this as yourself, not as root." >&2
  exit 1
fi
if [ ! -f "$manifest" ]; then
  echo "Vibe is not installed here, so there is nothing to remove."
  exit 0
fi

folder_icon="$HOME/.local/share/icons/hicolor/scalable/places/folder-vibe.svg"
while IFS= read -r entry; do
  case "$entry" in
    metadata:*)
      rest="${entry#metadata:}"
      command -v gio >/dev/null 2>&1 && gio set -t unset "${rest#*:}" "metadata::${rest%%:*}" 2>/dev/null
      ;;
    bookmark:*)
      bookmarks="${XDG_CONFIG_HOME:-$HOME/.config}/gtk-3.0/bookmarks"
      if [ -f "$bookmarks" ]; then
        kept="$(grep -vxF -- "${entry#bookmark:}" "$bookmarks")"
        if [ -n "$kept" ]; then printf '%s\n' "$kept" >"$bookmarks"; else : >"$bookmarks"; fi
      fi
      ;;
    "$folder_icon")
      # A .directory file in the Vibe folder may still name it, and that
      # folder is not touched, so the small icon stays with it.
      ;;
    *..*) ;;
    "$HOME"/.local/?*)
      if [ -f "$entry" ] || [ -L "$entry" ]; then rm -f -- "${entry:?}"; fi
      ;;
  esac
done <"$manifest"

# Folders that are empty now.
rmdir "$HOME/.local/share/folio/plugins/vibe" 2>/dev/null
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$HOME/.local/share/applications" >/dev/null 2>&1

for file in installed setup.status install.log uninstall.sh; do
  rm -f -- "${data:?}/${file:?}"
done
rmdir "$data" 2>/dev/null
if [ "$settings" = 1 ]; then
  rm -rf -- "${XDG_CONFIG_HOME:-${HOME:?}/.config}/vibe" "${XDG_CACHE_HOME:-${HOME:?}/.cache}/vibe" "${XDG_STATE_HOME:-${HOME:?}/.local/state}/vibe"
fi
echo "Vibe is removed. Your projects and the Vibe folder are where they were."
