"""Lua工房。生成はワーカー、入力と実行・描画は Tk のスレッドで行う。"""

import queue
import re
import sys
import threading
import time
import tkinter as tk
from tkinter import ttk

from common import server_manager
from common.agent import Agent, run_agent
from common.llm_client import CancelToken, LLMOptions
from common.tab import Tab, UiContext
from common.widgets import set_enabled
from workshop.runtime import INSTALL, KEY_BITS, ROOT, LuaRuntime, Runtime

BUTTONS = {1: 1, 2: 2, 3: 4} if sys.platform == "darwin" else {1: 1, 2: 4, 3: 2}


def generate(text: str, cancel: CancelToken) -> str:
    prompt = (ROOT / "prompt.txt").read_text(encoding="utf8")
    prompt += """入力で移動する場合は update(dt) 内で座標を必ず更新する。左右移動の例:
if key("left") then x = x - 200*dt end
if key("right") then x = x + 200*dt end
x = math.max(20, math.min(width-20, x))
draw() では更新した x を使う。"""
    agent = Agent("Lua工房", prompt,
                  LLMOptions(max_tokens=2048, temperature=0.2, disable_thinking=True))
    code = run_agent(agent, [{"role": "user", "content": text}], None, cancel)
    block = re.search(r"```[^\n]*\n(.*?)(?:```|$)", code, re.S)
    code = (block.group(1) if block else code).strip()
    if not code:
        raise ValueError("応答が空です。")
    return code


class WorkshopTab(Tab):
    label = "Lua工房"

    def __init__(self, parent: tk.Misc, context: UiContext):
        super().__init__(parent, context)
        self.runtime = None
        self._controls = None
        self.cancel = None
        self.results = queue.SimpleQueue()
        self._reset_input()
        self.last = time.monotonic()
        self.error = ""
        self.game = False

        row = ttk.Frame(self, padding=6)
        row.pack(fill="x")
        self.entry = ttk.Entry(row, font=context.font)
        self.entry.pack(side="left", fill="x", expand=True)
        self.entry.bind("<Return>", self._send)
        self.send = ttk.Button(row, text="生成", command=self._send)
        self.send.pack(side="right")
        bar = ttk.Frame(self)
        bar.pack(fill="x", padx=6)
        self.run = ttk.Button(bar, text="実行", command=self._run)
        self.stop = ttk.Button(bar, text="停止", command=self._stop)
        self.example = ttk.Button(bar, text="サンプルに戻す", command=self._example)
        self.catch = ttk.Button(bar, text="星キャッチ", command=self._catch)
        for button in (self.run, self.stop, self.example, self.catch):
            button.pack(side="left")
        self.status = ttk.Label(self, font=context.small, padding=6)
        self.status.pack(fill="x")
        self.bind("<Configure>", lambda e: self.status.configure(wraplength=max(100, e.width-20)))

        body = ttk.Frame(self)
        body.pack(fill="both", expand=True, padx=6, pady=6)
        body.columnconfigure(0, weight=46, uniform="pane")
        body.columnconfigure(1, weight=54, uniform="pane")
        body.rowconfigure(0, weight=1)
        self.editor = tk.Text(body, width=1, height=1, undo=True, wrap="char")
        self.editor.grid(row=0, column=0, sticky="nsew")
        self.editor.bind("<<Modified>>", self._edited)
        pane = ttk.Frame(body)
        pane.grid(row=0, column=1, sticky="nsew")
        pane.bind("<Configure>", self._resize)
        self.canvas = tk.Canvas(pane, background="#12182c", borderwidth=0,
                                highlightthickness=0, takefocus=False)
        self.canvas.bind("<FocusIn>", lambda _: self.canvas.configure(highlightthickness=2,
                                                                     highlightcolor="#4ee0dc"))
        self.canvas.bind("<FocusOut>", self._blur)
        self.canvas.bind("<Unmap>", self._blur)
        self.canvas.bind("<Escape>", lambda _: self.entry.focus_set())
        self.canvas.bind("<KeyPress>", self._key)
        self.canvas.bind("<KeyRelease>", self._key)
        self.canvas.bind("<Motion>", self._mouse)
        self.canvas.bind("<ButtonPress>", self._mouse)
        self.canvas.bind("<ButtonRelease>", self._mouse)
        self.canvas.bind("<Leave>", self._leave)
        self._outside = self.winfo_toplevel().bind("<ButtonPress>", self._outside_click, add="+")
        self._example()
        self._poll()

    def _outside_click(self, event):
        if event.widget != self.canvas and self.focus_get() == self.canvas:
            self.focus_set()

    def _resize(self, event):
        scale = min(event.width / 640, event.height / 360)
        self.canvas.place(relx=0.5, rely=0.5, anchor="center",
                          width=max(1, int(640*scale)), height=max(1, int(360*scale)))

    def _reset_input(self):
        self.keys = self.pressed = self.mouse = self.clicks = 0
        self.x = self.y = -1

    def _blur(self, _):
        self._reset_input()
        self.canvas.configure(highlightthickness=0)

    def _key(self, event):
        name = event.keysym.lower()
        bit = KEY_BITS.get("enter" if name in ("return", "kp_enter") else name, 0)
        if event.type == tk.EventType.KeyPress:
            self.pressed |= bit & ~self.keys
            self.keys |= bit
        else:
            self.keys &= ~bit

    def _leave(self, _):
        self.x = self.y = -1
        self.mouse = self.clicks = 0

    def _mouse(self, event):
        bit = BUTTONS.get(event.num, 0)
        if event.type == tk.EventType.ButtonPress and bit:
            self.canvas.focus_set()
        w, h = self.canvas.winfo_width(), self.canvas.winfo_height()
        if not (0 <= event.x < w and 0 <= event.y < h):
            self._leave(event)
            return
        if self.focus_get() != self.canvas:
            return
        self.x, self.y = event.x * 640 / w, event.y * 360 / h
        if event.type == tk.EventType.ButtonPress:
            self.mouse |= bit
            self.clicks |= bit
        elif event.type == tk.EventType.ButtonRelease:
            self.mouse &= ~bit

    def _send(self, _=None):
        text = self.entry.get().strip()
        if self.cancel or not text or not server_manager.is_chat_available():
            return
        self._stop()
        self.cancel = token = CancelToken()

        def worker():
            try:
                self.results.put((generate(text, token), ""))
            except Exception as exc:
                self.results.put(("", str(exc)))

        try:
            threading.Thread(target=worker, daemon=True).start()
        except RuntimeError as exc:
            self.cancel = None
            self.error = str(exc)
        self._refresh()

    def _replace(self, source):
        self.editor.configure(state="normal")
        self.editor.delete("1.0", "end")
        self.editor.insert("1.0", source)
        self.editor.edit_reset()
        self.editor.edit_modified(False)
        self.game = False

    def _edited(self, _):
        if self.editor.edit_modified():
            self.game = False
            self.editor.edit_modified(False)

    def _example(self):
        self._stop()
        self._replace((ROOT / "example.lua").read_text(encoding="utf8"))

    def _catch(self):
        self._replace((ROOT / "catch.lua").read_text(encoding="utf8"))
        self.game = True
        self._run()

    def _stop(self):
        if self.cancel:
            self.cancel.cancel()
        self.runtime = None
        self.error = ""
        self._reset_input()
        self.canvas.delete("all")
        self._refresh()

    def _run(self):
        self._stop()
        try:
            self.runtime = Runtime(self.editor.get("1.0", "end-1c"))
            self.last = time.monotonic()
        except Exception as exc:
            self.error = str(exc) or "Lua の初期化に失敗しました"
        self._refresh()

    def _refresh(self):
        busy = self.cancel is not None
        online = server_manager.is_chat_available()
        available = LuaRuntime is not None
        can_send = not busy and online and bool(self.entry.get().strip())
        state = (busy, online, can_send, bool(self.runtime), self.error, self.game)
        if self._controls == state:
            return
        self._controls = state
        set_enabled(self.send, can_send)
        set_enabled(self.run, not busy and available)
        set_enabled(self.stop, busy or self.runtime is not None)
        set_enabled(self.example, not busy)
        set_enabled(self.catch, not busy and available)
        self.run.configure(text="再実行" if self.runtime else "実行")
        self.editor.configure(state="disabled" if busy else "normal")
        self.entry.configure(state="readonly" if busy else "normal")
        if busy:
            status = "生成中…"
        elif self.error:
            status = self.error[:400]
        elif not available:
            status = INSTALL
        elif self.runtime:
            status = ("画面をクリック / 左右キー・左ドラッグで移動 / スペースで再挑戦"
                      if self.game else "実行中・プレビューをクリックして操作 / Esc で解除")
        else:
            status = ("例：矢印キーで星を集めるゲーム（生成するとコードを置き換えます）"
                      if online else "LLM未接続・サンプルや手入力のコードを実行できます")
        self.status.configure(text=status, foreground=self._context.colors()["error" if self.error else "sub_text"])

    def _draw(self, commands):
        c = self.canvas
        sx, sy = c.winfo_width()/640, c.winfo_height()/360
        c.delete("all")
        for kind, x, y, a, b, r, g, blue in commands:
            color = f"#{r:02x}{g:02x}{blue:02x}"
            if kind == "line":
                c.create_line(x*sx, y*sy, a*sx, b*sy, fill=color, width=max(1, sx))
            elif kind == "circle":
                if a > 0:
                    c.create_oval((x-a)*sx, (y-a)*sy, (x+a)*sx, (y+a)*sy, fill=color, outline="")
            else:
                c.create_rectangle(x*sx, y*sy, (x+a)*sx, (y+b)*sy, fill=color, outline="")

    def _poll(self):
        if self.cancel and not self.results.empty():
            code, error = self.results.get()
            if not self.cancel.is_set():
                self.error = error
                if code:
                    self._replace(code)
            self.cancel = None
        now = time.monotonic()
        if self.runtime and self.canvas.winfo_viewable():
            try:
                commands = self.runtime.frame(min(now-self.last, .05), self.x, self.y,
                                              self.keys, self.pressed, self.mouse, self.clicks)
                self.pressed = self.clicks = 0
                self._draw(commands)
            except Exception as exc:
                self._stop()
                self.error = str(exc) or "Lua 実行エラー"
        self.last = now
        self._refresh()
        self.timer = self.after(16 if self.runtime and self.canvas.winfo_viewable() else 100, self._poll)

    def apply_colors(self):
        self._controls = None
        self._refresh()

    def shutdown(self):
        self.winfo_toplevel().unbind("<ButtonPress>", self._outside)
        self.after_cancel(self.timer)
        if self.cancel:
            self.cancel.cancel()
        self.runtime = None
