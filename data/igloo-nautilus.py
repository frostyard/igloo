# SPDX-License-Identifier: GPL-3.0-or-later
"""Open a native folder from Files in the packaged Snow terminal."""
import gettext
import warnings

import gi

gi.require_version("Nautilus", "4.1")
from gi.repository import Gio, GLib, GObject, Nautilus

_ = gettext.gettext


class IglooTerminalMenu(GObject.GObject, Nautilus.MenuProvider):
    def get_file_items(self, files):
        if len(files) == 1 and files[0].is_directory():
            return self._items(files[0], "OpenSelectedFolder")
        return []

    def get_background_items(self, folder):
        return self._items(folder, "OpenCurrentFolder")

    def _items(self, folder, action):
        location = folder.get_location()
        if location.get_path() is None:
            return []

        # Files may register both actions at once. With one ID, the background
        # action can replace the selection action and open the parent folder.
        item = Nautilus.MenuItem(name=f"IglooTerminal::{action}",
                                 label=_("Open in Terminal"))
        item.connect("activate", self._open, location.get_uri())
        return [item]

    @staticmethod
    def _open(_item, uri):
        # A URI preserves spaces, percent signs and filenames with a '#'.
        # Passing the client's cwd alone can activate an existing window.
        try:
            Gio.Subprocess.new(["/usr/bin/igloo-terminal", "--new-window",
                                f"--working-directory={uri}"], Gio.SubprocessFlags.NONE)
        except GLib.Error as error:
            warnings.warn(f"Could not open Igloo Terminal: {error}", stacklevel=2)
