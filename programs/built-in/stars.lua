-- A flight through the stars, in Lua: any key ends it. Type "stars"
local s = require("silden")
local w, h = 480, 270
local stars = {}

local function new(far)
  return {x = math.random(-w, w), y = math.random(-h, h), z = far or math.random(1, 100)}
end

for i = 1, 300 do stars[i] = new() end
s.canvas(w, h)
while s.key(15) == "" do
  s.area(0, 0, w, h, 0x000000)
  for i, p in ipairs(stars) do
    local x, y = w // 2 + p.x * 50 // p.z, h // 2 + p.y * 50 // p.z
    p.z = p.z - 1
    if p.z < 1 or x < 0 or y < 0 or x >= w or y >= h then
      stars[i] = new(100)
    else
      local light = 255 - math.floor(p.z * 2.2)
      local size = p.z < 25 and 2 or 1
      s.area(x, y, size, size, light << 16 | light << 8 | 255)
    end
  end
  s.paint()
end
