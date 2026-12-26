-- 星を8個キャッチ！ ミスは3回まで
-- 左右キー / A・D / 左ドラッグ
-- スペースかクリックで再挑戦
local x, sx, sy = 320, 320, 0
local score, lives = 0, 3

function update(dt)
    if lives == 0 or score == 8 then
        if keyPressed("space") or mousePressed() then
            score, lives, x, sx, sy = 0, 3, 320, 320, 0
        end
        return
    end
    if key("left") or key("a") then x = x - 420*dt end
    if key("right") or key("d") then x = x + 420*dt end
    if mouse() then x = mouseX end
    x = math.max(48, math.min(592, x))
    sy = sy + (155 + 24*score)*dt
    if sy >= 304 then
        if math.abs(sx-x) <= 58 then
            score = score + 1
        else
            lives = lives - 1
        end
        sx, sy = math.random(32,608), 0
    end
end

function draw()
    clear(13,20,46)
    for i=1,45 do
        circle(i*173%640,i*83%360,2,48,66,106)
    end
    for i=1,8 do
        rect(14+i*24,18,18,8,48,66,106)
        if i<=score then rect(14+i*24,18,18,8,255,202,68) end
    end
    for i=1,lives do circle(624-i*22,22,7,255,98,125) end
    rect(x-48,316,96,10,78,224,220)
    if score==8 then
        rect(200,148,240,64,38,173,139)
        for i=1,8 do circle(194+i*28,180,9,255,226,99) end
    elseif lives==0 then
        line(280,140,360,220,255,98,125)
        line(280,220,360,140,255,98,125)
    else
        circle(sx,sy,12,255,185,52)
        rect(sx-2,sy-17,4,34,255,238,139)
        rect(sx-17,sy-2,34,4,255,238,139)
    end
end
