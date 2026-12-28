# Tickora — AGPL-3.0. Finder layout of the DMG, read by dmgbuild:
#   dmgbuild -s tickora/packaging/macos/dmg-settings.py -D app=build/Tickora.app -D version=X "Tickora X" Tickora-X-arm64.dmg
# Positions are icon centres in points; they match the name plates drawn in background.png.
# Run from the repository root (dmgbuild does not set __file__).
import os.path

here = defines.get("dir", "tickora/packaging/macos")  # noqa: F821 (defines is provided by dmgbuild)
app = defines["app"]  # noqa: F821

format = "UDZO"
filesystem = "HFS+"
files = [app, (os.path.join(here, "FIRST-LAUNCH.txt"), "Read me first.txt")]
symlinks = {"Applications": "/Applications"}
icon = os.path.join(here, "..", "..", "resources", "tickora.icns")  # volume icon

background = os.path.join(here, "background.png")  # dmgbuild adds background@2x.png for Retina
window_rect = ((200, 160), (660, 480))
default_view = "icon-view"
show_status_bar = False
show_tab_view = False
show_toolbar = False
show_pathbar = False
show_sidebar = False
icon_size = 112
text_size = 13
arrange_by = None
icon_locations = {
    os.path.basename(app): (170, 180),
    "Applications": (490, 180),
    "Read me first.txt": (330, 372),
}
hide_extensions = ["Read me first.txt"]
