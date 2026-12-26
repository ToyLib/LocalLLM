-- 工房の制限された環境内で、生成コードの一部の呼び出しを既存 API に変換する。
local fail = ...
local env = _ENV
local clear, circle, rect, line = clear, circle, rect, line
local key, keyPressed, mouse, mousePressed = key, keyPressed, mouse, mousePressed
local floor, max, min, cos, sin = math.floor, math.max, math.min, math.cos, math.sin
local graphics, keyboard, pointer = {}, {}, {}
local api = {graphics=graphics, keyboard=keyboard, mouse=pointer}
env.love = api

local function rgb(r, g, b)
    if type(r) == "table" then r, g, b = r[1], r[2], r[3] end
    if max(r,g,b) <= 1 then
        return floor(r*255+0.5), floor(g*255+0.5), floor(b*255+0.5)
    end
    return r,g,b
end

local red, green, blue = 255,255,255
local br, bg, bb = 0,0,0
local background = false
function graphics.setColor(...) red, green, blue = rgb(...) end
function graphics.setBackgroundColor(...)
    br, bg, bb = rgb(...)
    background = true
end
function graphics.clear(r,g,b)
    if r == nil then clear(br,bg,bb) else clear(rgb(r,g,b)) end
end
function graphics.getWidth() return 640 end
function graphics.getHeight() return 360 end
function graphics.getDimensions() return 640,360 end

local function segment(x,y,u,v) line(x,y,u,v,red,green,blue) end
function graphics.line(x,y,u,v,...)
    if type(x) == "table" then
        for i=1,#x-3,2 do segment(x[i],x[i+1],x[i+2],x[i+3]) end
        return
    end
    if select("#",...) == 3 then
        line(x,y,u,v,rgb(...))
        return
    end
    segment(x,y,u,v)
    for i=1,select("#",...),2 do
        local a,b = select(i,...)
        segment(u,v,a,b)
        u,v = a,b
    end
end

function graphics.rectangle(mode,x,y,w,h,...)
    if type(mode) == "number" then
        -- 工房の rect(x,y,w,h,r,g,b) に名前だけ接頭辞が付く場合。
        if h == nil then rect(mode,x,y,w,red,green,blue)
        else rect(mode,x,y,w,rgb(h,...)) end
    elseif mode == "fill" then
        rect(x,y,w,h,red,green,blue)
    elseif mode == "line" then
        graphics.line(x,y,x+w,y,x+w,y+h,x,y+h,x,y)
    else
        fail("use rect(x,y,w,h,r,g,b)")
    end
end
graphics.rect = graphics.rectangle

function graphics.circle(mode,x,y,r,segments,...)
    if type(mode) == "number" then
        if r == nil then circle(mode,x,y,red,green,blue)
        else circle(mode,x,y,rgb(r,segments,...)) end
    elseif mode == "fill" then
        circle(x,y,r,red,green,blue)
    elseif mode == "line" then
        local n = min(128,max(3,floor(segments or 32)))
        local u,v = x+r,y
        for i=1,n do
            local angle = i*6.283185307179586/n
            local a,b = x+r*cos(angle), y+r*sin(angle)
            segment(u,v,a,b)
            u,v = a,b
        end
    else
        fail("use circle(x,y,r,g,b)")
    end
end

local buttons = {"left","right","middle"}
local function keyName(k) return k == "return" and "enter" or k end
function keyboard.isDown(...)
    for i=1,select("#",...) do
        if key(keyName(select(i,...))) then return true end
    end
    return false
end
function pointer.getX() return env.mouseX end
function pointer.getY() return env.mouseY end
function pointer.getPosition() return env.mouseX,env.mouseY end
function pointer.isDown(...)
    for i=1,select("#",...) do
        local b = select(i,...)
        if mouse(buttons[b] or tostring(b)) then return true end
    end
    return false
end

local keys = {"left","right","up","down","space","return",
    "a","b","c","d","e","f","g","h","i","j","k","l","m",
    "n","o","p","q","r","s","t","u","v","w","x","y","z",
    "0","1","2","3","4","5","6","7","8","9"}

local function init()
    if api.load then api.load() end
end
local function tick(dt)
    if api.keypressed then
        for _,k in ipairs(keys) do
            if keyPressed(keyName(k)) then api.keypressed(k,k,false) end
        end
    end
    if api.mousepressed then
        for i,b in ipairs(buttons) do
            if mousePressed(b) then api.mousepressed(env.mouseX,env.mouseY,i,false,1) end
        end
    end
    local update = env.update or api.update
    if update then update(dt) end
    local draw = env.draw or api.draw
    if type(draw) ~= "function" then fail("function draw() が必要です", 0) end
    if background then clear(br,bg,bb) end
    draw()
end
return tick, init
