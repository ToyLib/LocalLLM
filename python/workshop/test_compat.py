"""工房用 API と混在する生成コードも、同じ制限下で実行する。"""

import unittest

from lupa.lua54 import LuaError

from workshop.runtime import KEY_BITS, Runtime


class CompatibilityTests(unittest.TestCase):
    def test_generated_calls(self):
        runtime = Runtime("""
            function draw()
                love.graphics.clear(0,0,0)
                love.graphics.circle(20,40,12,255,0,0)
                love.graphics.rectangle(1,2,3,4,0,255,0)
                love.graphics.line(1,2,3,4,0,0,255)
            end""")
        self.assertEqual(runtime.frame(.02), [
            ("clear", 0, 0, 640, 360, 0, 0, 0),
            ("circle", 20, 40, 12, 0, 255, 0, 0),
            ("rect", 1, 2, 3, 4, 0, 255, 0),
            ("line", 1, 2, 3, 4, 0, 0, 255),
        ])

    def test_events_and_graphics(self):
        runtime = Runtime("""
            local g = love.graphics
            local x, y
            function love.load()
                x,y = g.getDimensions()
                g.setBackgroundColor(0,0,1)
            end
            function love.keypressed(k)
                if k == "right" then y = y-10 end
            end
            function love.mousepressed(mx,my,i)
                if i == 1 then x = mx end
            end
            function love.update(dt)
                if love.keyboard.isDown("a","right") and love.mouse.isDown(1) then
                    x = x+10
                end
            end
            function love.draw()
                g.setColor({1,0.5,0})
                g.circle("fill",x,y,12)
                g.rectangle("line",0,0,10,10)
                g.circle("line",10,10,5,8)
                local a,b = love.mouse.getPosition()
                g.rectangle("fill",a,b,3,4)
            end""")
        key = KEY_BITS["right"]
        output = runtime.frame(.02, 125, 240, key, key, 1, 1)
        self.assertEqual(output[0][-3:], (0, 0, 255))
        self.assertEqual(output[1], ("circle", 135, 350, 12, 0, 255, 128, 0))
        self.assertEqual([c[0] for c in output[2:-1]], ["line"] * 12)
        self.assertEqual(output[-1][1:3], (125, 240))
        self.assertEqual(runtime.frame(.02)[1], output[1])

    def test_native_callbacks_take_precedence(self):
        runtime = Runtime("""
            local x=0
            function update(dt) x=x+1 end
            function love.update(dt) x=x+10 end
            function draw() circle(x,10,3,255,0,0) end
            function love.draw() clear(1,2,3) end""")
        self.assertEqual(runtime.frame(.01), [("circle", 1, 10, 3, 0, 255, 0, 0)])

    def test_limits(self):
        for code in ("function love.load() while true do end end",
                     "function love.draw() while true do end end",
                     "function love.draw() love.filesystem.read('file') end",
                     "function love.draw() for i=1,10 do love.graphics.circle('line',0,0,10,128) end end"):
            with self.subTest(code=code), self.assertRaises(LuaError):
                Runtime(code).frame(.01)
