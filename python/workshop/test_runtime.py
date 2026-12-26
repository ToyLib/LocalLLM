"""Run with python -m unittest discover -s python/workshop -t python."""

import unittest

from workshop.runtime import KEY_BITS, ROOT, Runtime


class WorkshopTests(unittest.TestCase):
    def test_samples_and_prompt_match_cpp(self):
        cpp = (ROOT.parents[1] / "src/lua/workshop.cpp").read_text(encoding="utf8")
        for name in ("example.lua", "catch.lua", "prompt.txt"):
            self.assertIn((ROOT / name).read_text(encoding="utf8").rstrip(), cpp)

    def test_samples(self):
        r = Runtime((ROOT / "example.lua").read_text(encoding="utf8"))
        self.assertNotEqual(r.frame(.02), r.frame(.02))
        r = Runtime((ROOT / "catch.lua").read_text(encoding="utf8"))
        self.assertLess(r.frame(.05, keys=KEY_BITS["left"])[57][1], 272)
        self.assertEqual(r.frame(.02, 100, 200, mouse=1)[57][1], 52)
        for _ in range(500):
            commands = r.frame(.05, 320, 0, mouse=1)
            if commands[-1][0] == "line" or commands[-1][2] == 180 and len(commands) == 75:
                break
        else:
            self.fail("game did not end")
        self.assertEqual(r.frame(.02, pressed=KEY_BITS["space"])[-3][2], 0)

    def test_controls(self):
        r = Runtime("""
            function draw()
                if keyPressed("enter") and mousePressed("right") then
                    circle(mouseX,mouseY,5,300,-1,10)
                end
                if key("a") and mouse() then line(0,0,1,1,1,2,3) end
            end""")
        self.assertEqual(r.frame(.02, 12, 24, KEY_BITS["a"], KEY_BITS["enter"], 1, 2),
                         [("circle",12,24,5,0,255,0,10), ("line",0,0,1,1,1,2,3)])
        self.assertEqual(r.frame(.02), [])

    def test_environment(self):
        r = Runtime("""
            function draw()
                if python or os or io or debug or require or load or _G then
                    clear(0,0,0)
                end
            end""")
        self.assertEqual(r.frame(.02), [])

    def test_limits(self):
        from lupa.lua54 import LuaError, LuaMemoryError
        full = Runtime("function draw() for i=1,1024 do circle(i,1,2,3,4,5) end end")
        self.assertEqual(len(full.frame(.02)), 1024)
        with self.assertRaises(LuaMemoryError):
            Runtime("local s='abc' for i=1,30 do s=s..s end")
        for code in ("while true do end", "function draw() while true do end end",
                     "function draw() for i=1,1025 do clear(0,0,0) end end",
                     "function draw() circle(0/0,1,1,1,1,1) end", "bad syntax", ""):
            with self.subTest(code=code), self.assertRaises(LuaError):
                Runtime(code).frame(.02)
