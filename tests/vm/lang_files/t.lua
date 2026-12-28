local s = require("silden")
local helper = require("helper")
local n = 0
local function ok(name, got, want)
  n = n + 1
  if want == nil then want = true end
  if got ~= want then print("BAD", name, got, "wanted", want) end
end
local a, b = ...
ok("args", a .. "|" .. b .. "|" .. #arg, "one|two words|2")
ok("module", helper.twice(21), 42)
ok("numbers", table.concat({0.1, 1 / 3, 1e100, 3 // 2, 7 % 3, 2 ^ 10, 10 / 2, math.maxinteger}, " "), "0.1 0.33333333333333331 1e+100 1 1 1024.0 5.0 9223372036854775807")
ok("format", ("%5.2f|%d|%s|%q|%x|%g|%-4s|"):format(3.14159, 42, "x", "a\"b", 255, 0.5, "ab"), ' 3.14|42|x|"a\\"b"|ff|0.5|ab  |')
ok("hex", ("%a"):format(1.0), "0x1p+0")
ok("gsub", (("me@home"):gsub("(%w+)@(%w+)", "%2 at %1")), "home at me")
ok("sin", math.sin(1), 0.8414709848078965)
local t = setmetatable({}, {__index = function(_, k) return k .. "!" end, __add = function() return "sum" end})
ok("meta", t.x .. (t + 1), "x!sum")
local co = coroutine.wrap(function(x) local y = coroutine.yield(x + 1); return y * 2 end)
ok("coroutine", co(1) + co(20), 42)
ok("pcall", select(2, pcall(error, {code = 7})).code, 7)
ok("error", select(2, pcall(function() error("no", 0) end)), "no")
ok("utf8", utf8.len("æøå"), 3)
local f = assert(io.open("/home/lang/l.txt", "w"))
f:write("line 1\n", 2, "\nlast")
f:close()
local l = {}
for x in io.lines("/home/lang/l.txt") do l[#l + 1] = x end
ok("files", table.concat(l, "|"), "line 1|2|last")
f = io.open("/home/lang/l.txt"); ok("read", f:read("l") .. f:read("n") .. f:read("a"), "line 12\nlast"); f:close()
os.remove("/home/lang/l.txt")
ok("no file", io.open("/home/lang/l.txt") == nil)
ok("date", os.date("%Y-%m-%d %H:%M %A", os.time({year = 2024, month = 2, day = 30, hour = 1})), "2024-03-01 01:00 Friday")
ok("silden", select("#", s.size()) .. s.exists("/home") .. s.output("echo hi"):sub(1, 2), "22hi")
ok("caught", (pcall(s.get, "http://127.0.0.1:1/")), false)
table.sort(l, function(x, y) return x > y end)
ok("sort", l[1], "line 1")
local big = {} for r = 1, 30 do for i = 1, 20000 do big[i] = i .. ("x"):rep(50) end end
ok("memory", #big, 20000)
print("lua did", n)
pcall(os.exit, 5)
print("BAD exit")
