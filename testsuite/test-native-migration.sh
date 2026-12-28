#!/bin/sh
# test-native-migration.sh
#
# Copyright 2026 Frostyard contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Parent sets the XDG dirs before starting the D-Bus-activated dconf writer.
set -eu
if [ "${1-}" != --session ]; then
    export GSETTINGS_SCHEMA_DIR="$1"
    export GSETTINGS_BACKEND=dconf
    export XDG_CONFIG_HOME
    XDG_CONFIG_HOME=$(mktemp -d)
    trap 'rm -rf "$XDG_CONFIG_HOME"' EXIT
    export XDG_DATA_HOME="$XDG_CONFIG_HOME/data"
    export XDG_RUNTIME_DIR="$XDG_CONFIG_HOME/runtime"
    mkdir -m 700 "$XDG_RUNTIME_DIR"
    # Do not pick up system GSettings overrides, dconf profiles, or user data.
    printf 'user-db:user\n' > "$XDG_CONFIG_HOME/profile"
    export DCONF_PROFILE="$XDG_CONFIG_HOME/profile"
    dbus-run-session -- sh "$0" --session "$2"
    exit
fi
migrator=$2
old=/org/gnome/Ptyxis
new=/org/frostyard/Igloo
id=c21f2bf929534c3799a32de2b135a883
p="$XDG_DATA_HOME/org.gnome.Ptyxis/palettes"
i="$XDG_DATA_HOME/org.frostyard.Igloo/palettes"
expect() { value=$(dconf read "$1"); [ "$value" = "$2" ] || { echo "$1: expected $2, got $value" >&2; exit 1; }; }

# No old schema, nor any change for a clean account.
if gsettings list-schemas | grep -qx org.gnome.Ptyxis; then
    echo "Legacy schema unexpectedly installed" >&2
    exit 1
fi
"$migrator"
[ -z "$(dconf dump "$new/")" ]

seed() {
    dconf write "$old/profile-uuids" "['$id', '../oops', '$id']"
    dconf write "$old/default-profile-uuid" "'$id'"
    dconf write "$old/Profiles/$id/label" "'Legacy profile'"
    dconf write "$old/Profiles/$id/palette" "'Custom'"
    dconf write "$old/Profiles/$id/opacity" '2.0'
    dconf write "$old/Shortcuts/new-tab" "'<Ctrl><Shift>y'"
    dconf write "$old/Shortcuts/new-window" 'false'
    dconf write "$old/font-name" "'Monospace 15'"
    dconf write "$old/use-system-font" false
    dconf write "$old/unknown-choice" "'Do not copy'"
    dconf dump "$old/" > "$XDG_CONFIG_HOME/old-before"
}
seed
mkdir -p "$p" "$i"
printf '[Palette]\nName=Custom\n' > "$p/Custom.palette"
printf '[Palette]\nName=Ptyxis Collision\n' > "$p/Collision.palette"
printf '[Palette]\nName=Igloo Collision\n' > "$i/Collision.palette"
ln -s Custom.palette "$p/Symlink.palette"
printf 'Other data' > "$p/keep.txt"
cp "$i/Collision.palette" "$XDG_CONFIG_HOME/expected-collision"
"$migrator" 2> "$XDG_CONFIG_HOME/first-launch.log" &
pid=$!
"$migrator" 2> "$XDG_CONFIG_HOME/second-launch.log"
wait "$pid"
expect "$new/profile-uuids" "['$id']"
expect "$new/default-profile-uuid" "'$id'"
expect "$new/Profiles/$id/label" "'Legacy profile'"
expect "$new/Profiles/$id/palette" "'Custom'"
expect "$new/Profiles/$id/opacity" ''
expect "$new/font-name" "'Monospace 15'"
expect "$new/use-system-font" false
expect "$new/unknown-choice" ''
expect "$new/Shortcuts/new-tab" "'<Ctrl><Shift>y'"
expect "$new/Shortcuts/new-window" ''
cmp "$p/Custom.palette" "$i/Custom.palette"
cmp "$XDG_CONFIG_HOME/expected-collision" "$i/Collision.palette"
[ "$(cat "$p/Collision.palette")" = "$(printf '[Palette]\nName=Ptyxis Collision')" ]
[ -L "$p/Symlink.palette" ]
[ ! -e "$i/Symlink.palette" ] && [ ! -L "$i/Symlink.palette" ] || exit 1
[ ! -e "$i/keep.txt" ]
[ -f "$p/keep.txt" ]

# A subsequent reset to the built-in default is not undone by starting Igloo.
dconf reset "$new/Shortcuts/new-tab"
"$migrator"
expect "$new/Shortcuts/new-tab" ''
expect "$new/imported-native-ptyxis" true

# A blocked palette destination must not cost a new user their profiles.
# A regular file in place of the destination directory works even as root.
dconf reset -f "$new/"
mv "$i" "$XDG_CONFIG_HOME/working-palettes"
printf 'Do not replace' > "$i"
"$migrator" 2> "$XDG_CONFIG_HOME/blocked-palette.log"
expect "$new/profile-uuids" "['$id']"
expect "$new/default-profile-uuid" "'$id'"
expect "$new/Profiles/$id/label" "'Legacy profile'"
expect "$new/Shortcuts/new-tab" "'<Ctrl><Shift>y'"
expect "$new/imported-native-ptyxis" true
grep -q 'Could not create the Igloo palettes directory' "$XDG_CONFIG_HOME/blocked-palette.log"
[ "$(cat "$i")" = 'Do not replace' ]
rm "$i"
mv "$XDG_CONFIG_HOME/working-palettes" "$i"

# An existing user’s unrelated and explicitly default-valued choices stay put.
dconf reset -f "$new/"
dconf write "$new/font-name" "'Monospace 11'"
dconf write "$new/profile-uuids" '@as []'
dconf write "$new/Shortcuts/new-tab" "'<Control><Shift>t'"
"$migrator"
expect "$new/font-name" "'Monospace 11'"
expect "$new/use-system-font" ''
expect "$new/profile-uuids" '@as []'
expect "$new/default-profile-uuid" ''
expect "$new/Profiles/$id/palette" ''
expect "$new/Shortcuts/new-tab" "'<Control><Shift>t'"
dconf dump "$old/" > "$XDG_CONFIG_HOME/old-after"
cmp "$XDG_CONFIG_HOME/old-before" "$XDG_CONFIG_HOME/old-after"
grep -q 'Skipping Ptyxis palette Symlink.palette' "$XDG_CONFIG_HOME/first-launch.log" "$XDG_CONFIG_HOME/second-launch.log"
