local t = 0

function update(dt)
    t = t + dt
end

function draw()
    clear(18, 24, 44)
    for i = 12, 0, -1 do
        local a = t * 2 - i * 0.08
        local x = 320 + 240 * math.sin(a)
        local y = 180 + 120 * math.sin(2*a)
        circle(x, y, 20-i, 60, 220-i*14, 255-i*14)
    end
end
