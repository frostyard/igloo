# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the menu provider's branching and argv without the desktop."""
import runpy
import sys
from types import ModuleType, SimpleNamespace


class MenuItem:
    def __init__(self, **values):
        self.values = values

    def connect(self, signal, callback, uri):
        assert signal == "activate"
        self.activate = lambda: callback(self, uri)


class Folder:
    def __init__(self, uri, path, directory=True):
        self.get_location = lambda: self
        self.get_uri = lambda: uri
        self.get_path = lambda: path
        self.is_directory = lambda: directory


calls = []
gi = ModuleType("gi")
gi.require_version = lambda *_args: None
repo = ModuleType("gi.repository")
repo.Gio = SimpleNamespace(Subprocess=SimpleNamespace(new=lambda argv, _flags: calls.append(argv)),
                           SubprocessFlags=SimpleNamespace(NONE=0))
repo.GLib = SimpleNamespace(Error=Exception)
repo.GObject = SimpleNamespace(GObject=type("GObject", (), {}))
repo.Nautilus = SimpleNamespace(MenuProvider=type("MenuProvider", (), {}), MenuItem=MenuItem)
sys.modules.update({"gi": gi, "gi.repository": repo})
provider = runpy.run_path(sys.argv[1])["IglooTerminalMenu"]()
uri = "file:///tmp/Folder%20%23%20%2520"
local = Folder(uri, "/tmp/Folder # %20")
remote = Folder("smb://server/share", None)
regular = Folder("file:///tmp/file", "/tmp/file", False)
assert provider.get_file_items([remote]) == []
assert provider.get_background_items(remote) == []
assert provider.get_file_items([regular]) == []
assert provider.get_file_items([local, local]) == []
assert provider.get_file_items([]) == []
parent = Folder("file:///tmp", "/tmp")
selected = provider.get_file_items([local])
background = provider.get_background_items(parent)
assert len(selected) == len(background) == 1
# Nautilus uses action names as keys when both menus are loaded.
actions = {item.values["name"]: item for item in selected + background}
assert len(actions) == 2
for item in selected + background:
    actions[item.values["name"]].activate()
assert calls == [
    ["/usr/bin/igloo-terminal", "--new-window", f"--working-directory={uri}"],
    ["/usr/bin/igloo-terminal", "--new-window", "--working-directory=file:///tmp"],
]
