def _detect_version():
    # The version is derived automatically so it never has to be hand-edited
    # (a stale hand-set constant made the updater nag about an "update" the user
    # already had). Resolution order:
    #   1. Packaged builds: packaging/build_appimage.sh writes _version.py from
    #      the git tag at build time.
    #   2. Source checkout: derive it live from the git tag.
    #   3. Neither available: "dev".
    try:
        from ._version import VERSION as _v
        if _v:
            return _v
    except Exception:
        pass
    try:
        import os
        import subprocess
        root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        out = subprocess.check_output(
            ["git", "describe", "--tags", "--always"],
            cwd=root, stderr=subprocess.DEVNULL,
        ).decode().strip()
        if out:
            return out.lstrip("v")
    except Exception:
        pass
    return "dev"


VERSION = _detect_version()
TITLE = "AutoSplit 64+"
AUTHOR = "Davi Be, Synozure\nLinux port:\nKindaCompiles"

GITHUB_REPO = "kindacompiles/AutoSplit64-Linux"
DISCORD_LINK = "https://discord.gg/VmrQQBpPSK"

WIDTH = 365
HEIGHT = 259

ICON_PATH = "resources/gui/icons/as64plus.png"
START_PATH = "resources/gui/buttons/pipe_start_btn.png"
STOP_PATH = "resources/gui/buttons/wall_stop_btn.png"
INIT_PATH = "resources/gui/buttons/wall_init_btn.png"
STAR_PATH = "resources/gui/buttons/star.png"
STAR_HOVER_PATH = "resources/gui/buttons/refresh_pipes_icon.png"
BACKGROUND_PATH = "resources/gui/gui_bg.png"
ABOUT_PATH = "resources/gui/about_bg.png"
ROUTES_DIR = "routes"
PLACEHOLDER_PATH = "resources/gui/obs_error.png"
PREVIEW_PATH = "resources/game_preview.png"


