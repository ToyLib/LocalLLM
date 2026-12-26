"""Lua 5.4 の作品ごとに独立した実行環境を用意する。"""

from pathlib import Path
from string import ascii_lowercase, digits

try:
    from lupa.lua54 import LuaRuntime
except ImportError:
    LuaRuntime = None

ROOT = Path(__file__).parent
KEYS = (*ascii_lowercase, *digits, "left", "right", "up", "down", "space", "enter")
KEY_BITS = {name: 1 << i for i, name in enumerate(KEYS)}
INSTALL = "Lua工房には Lupa が必要です。python -m pip install -r python/requirements.txt"


class Runtime:
    def __init__(self, source: str):
        if LuaRuntime is None:
            raise RuntimeError(INSTALL)
        lua = LuaRuntime(register_eval=False, register_builtins=False, max_memory=8 * 1024**2)
        compat = (ROOT.parents[1] / "shared/lua_compat.lua").read_text(encoding="utf8")
        self._tick = lua.execute((ROOT / "runner.lua").read_text(encoding="utf8"),
                                 source, lua.table_from(KEYS), compat, mode="t")

    def frame(self, dt, x=-1, y=-1, keys=0, pressed=0, mouse=0, clicks=0):
        output = self._tick(dt, x, y, keys, pressed, mouse, clicks)
        return [tuple(command[i] for i in range(1, 9)) for command in output.values()]
