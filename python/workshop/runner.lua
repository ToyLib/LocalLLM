-- このファイルだけがホスト側の関数にアクセスできる。作品には env のみを渡す。
local source, names = ...
debug.setmetatable("", nil) -- 文字列から標準の string ライブラリを参照させない
local env = {
    width=640, height=360, mouseX=-1, mouseY=-1,
    math=math, pairs=pairs, ipairs=ipairs, next=next, type=type,
    tonumber=tonumber, tostring=tostring, select=select
}
local floor, min, max, huge = math.floor, math.min, math.max, math.huge
local commands, down, pressed = {}, 0, 0
local function number(n)
    if type(n) == "number" and n >= -10000 and n <= 10000 then return n end
    n = tonumber(n)
    if not n or n ~= n or n == huge or n == -huge then
        error("invalid coordinate or color", 4)
    end
    return min(10000, max(-10000, n))
end
local function channel(n)
    if type(n) == "number" and n >= 0 and n <= 255 then return floor(n) end
    return floor(min(255, max(0, number(n))))
end
local function record(kind, x, y, a, b, r, g, blue)
    if #commands >= 1024 then error("描画は1024件までです", 3) end
    commands[#commands+1] = {kind, number(x), number(y), number(a), number(b),
                             channel(r), channel(g), channel(blue)}
end
function env.clear(r,g,b) record("clear",0,0,640,360,r,g,b) end
function env.circle(x,y,a,r,g,b) record("circle",x,y,a,0,r,g,b) end
function env.rect(x,y,w,h,r,g,b) record("rect",x,y,w,h,r,g,b) end
function env.line(x,y,u,v,r,g,b) record("line",x,y,u,v,r,g,b) end

-- 入力は整数のビット列で受け取り、Python オブジェクトを公開しない。
local keys, buttons = {}, {}
local function bind(map, names)
    for i,name in ipairs(names) do map[name] = 1 << (i-1) end
end
bind(keys, names)
bind(buttons, {"left","right","middle"})
local mouseDown, mousePressed = 0, 0
function env.key(k) return down & (keys[k] or 0) ~= 0 end
function env.keyPressed(k) return pressed & (keys[k] or 0) ~= 0 end
function env.mouse(k) return mouseDown & (buttons[k or "left"] or 0) ~= 0 end
function env.mousePressed(k) return mousePressed & (buttons[k or "left"] or 0) ~= 0 end

local function limit() error("命令数の上限を超えました", 0) end
local function run(fn, ...)
    debug.sethook(limit, "", 200000)
    local ok, message = pcall(fn, ...)
    debug.sethook()
    if not ok then error(message, 0) end
end
local init = assert(load(source, "script", "t", env))
run(init)
local function tick(dt)
    if env.update ~= nil then env.update(dt) end
    if type(env.draw) ~= "function" then error("function draw() が必要です", 0) end
    env.draw()
end
return function(dt, x, y, held, taps, mouse, clicks)
    commands = {}
    env.mouseX, env.mouseY = x, y
    down, pressed, mouseDown, mousePressed = held, taps, mouse, clicks
    run(tick, dt)
    return commands
end
