-- What Lua programs in sildenOS have besides the language itself: io, os and help(). The functions of the system are in "silden".
local s = silden

function help(name)
  for line in s.output("languages " .. (name or "functions")):gmatch("[^\n]+") do print(line) end
end

-- ---- files: read as a whole when opened, written as a whole when closed ----
local File = {}
File.__index = File
File.__name = "FILE*"
File.__close = function(f) f:close() end
File.__gc = function(f) if f.out and not f.closed then f:close() end end
File.__tostring = function(f) return f.closed and "file (closed)" or "file (" .. f.path .. ")" end

local function one(f, how)
  if type(how) == "string" then how = how:gsub("^%*", "") end
  if how == "a" or (type(how) == "string" and how:sub(1, 1) == "a") then
    local t = f.text:sub(f.pos)
    f.pos = #f.text + 1
    return t
  end
  if f.pos > #f.text then return nil end
  if type(how) == "number" then
    local t = f.text:sub(f.pos, f.pos + how - 1)
    f.pos = f.pos + how
    return t
  end
  if how:sub(1, 1) == "n" then
    local a, b = f.text:find("^%s*[%w%.%+%-]+", f.pos)
    if not a then return nil end
    f.pos = b + 1
    return tonumber(f.text:sub(a, b))
  end
  local e = f.text:find("\n", f.pos, true)
  local t = f.text:sub(f.pos, e and (how:sub(1, 1) == "L" and e or e - 1) or -1)
  f.pos = (e or #f.text) + 1
  return t
end

function File:read(...)
  if self.closed then error("the file is closed", 2) end
  local how = {...}
  if #how == 0 then return one(self, "l") end
  local r = {}
  for i = 1, #how do
    r[i] = one(self, how[i])
    if r[i] == nil then break end
  end
  return table.unpack(r, 1, #how)
end

function File:lines(how, closes)
  return function()
    local l = one(self, how or "l")
    if l == nil and closes then self:close() end
    return l
  end
end

function File:write(...)
  if self.closed then error("the file is closed", 2) end
  if not self.out then return nil, "the file was opened for reading" end
  for _, v in ipairs({...}) do
    v = tostring(v)
    if self.app or self.pos > #self.text then
      self.parts[#self.parts + 1] = v
      self.more = self.more + #v
    else
      self.text = self.text:sub(1, self.pos - 1) .. v .. self.text:sub(self.pos + #v)
      self.pos = self.pos + #v
    end
  end
  return self
end

local function join(f)
  if f.more > 0 then
    f.text = f.text .. table.concat(f.parts)
    f.parts = {}
    f.more = 0
    f.pos = #f.text + 1
  end
end

function File:seek(whence, off)
  join(self)
  whence = whence or "cur"
  local base = whence == "set" and 0 or whence == "end" and #self.text or self.pos - 1
  self.pos = math.max(0, base + (off or 0)) + 1
  return self.pos - 1
end

function File:flush()
  join(self)
  if self.out and not s.write(self.path, self.text) then return nil, self.path .. ": cannot be written" end
  return self
end

function File:close()
  if self.closed then return nil, "the file is closed" end
  local ok, why = true
  if self.out then ok, why = self:flush() end
  self.closed = true
  if ok then return true end
  return nil, why
end

function File:setvbuf() return true end

io = {}
io.stdout = setmetatable({path = "the screen", text = "", pos = 1}, {__index = File, __name = "FILE*"})
io.stdout.write = function(f, ...)
  for _, v in ipairs({...}) do s.print(tostring(v)) end
  return f
end
io.stdout.close = function() return true end
io.stdout.flush = io.stdout.close
io.stderr = io.stdout
io.stdin = setmetatable({path = "the keyboard"}, {__index = File, __name = "FILE*"})
io.stdin.read = function(f, how)
  local l = s.ask("")
  how = tostring(how or "l"):gsub("^%*", "")
  if how:sub(1, 1) == "n" then return tonumber(l) end
  if how:sub(1, 1) == "L" then return l .. "\n" end
  return l
end
io.stdin.lines = function(f, how) return function() return f:read(how) end end
io.stdin.close = io.stdout.close

function io.open(path, mode)
  mode = mode or "r"
  local m = mode:sub(1, 1)
  local f = {path = path, text = "", pos = 1, parts = {}, more = 0, out = m ~= "r" or mode:find("+", 1, true) ~= nil, app = m == "a"}
  if m ~= "w" then
    f.text = s.read(path)
    if not f.text then
      if m == "r" then return nil, path .. ": there is no such file", 2 end
      f.text = ""
    end
    if m == "a" then f.pos = #f.text + 1 end
  end
  return setmetatable(f, File)
end

local input, output = io.stdin, io.stdout
function io.read(...) return input:read(...) end
function io.write(...) return output:write(...) end
function io.input(f)
  if type(f) == "string" then f = assert(io.open(f)) end
  input = f or input
  return input
end
function io.output(f)
  if type(f) == "string" then f = assert(io.open(f, "w")) end
  output = f or output
  return output
end
function io.lines(path, how)
  if not path then return input:lines(how) end
  return assert(io.open(path)):lines(how, true)
end
function io.close(f) return (f or output):close() end
function io.type(f)
  local m = getmetatable(f)
  if not m or m.__name ~= "FILE*" then return nil end
  return f.closed and "closed file" or "file"
end
function io.popen(command)
  return setmetatable({path = command, text = s.output(command), pos = 1, parts = {}, more = 0}, File)
end

-- ---- the time and the system ----
local function days(y, m, d)          -- since 1 January 1970
  y = m <= 2 and y - 1 or y
  local era = y // 400
  local yoe = y - era * 400
  local doy = (153 * (m + (m > 2 and -3 or 9)) + 2) // 5 + d - 1
  return era * 146097 + yoe * 365 + yoe // 4 - yoe // 100 + doy - 719468
end

os = {exit = exit}
exit = os.exit
function os.clock() return s.ticks() / 1000 end
function os.difftime(a, b) return a - (b or 0) end
function os.getenv(n) return n == "HOME" and "/home" or n == "PWD" and s.here() or nil end
function os.remove(p)
  if s.exists(p) == 0 then return nil, p .. ": there is no such file", 2 end
  return s.remove(p) or nil
end
function os.rename(a, b)
  if s.copy(a, b) and s.remove(a) then return true end
  return nil, a .. ": cannot be renamed", 1
end
function os.execute(c)
  if not c then return true end
  local r = s.run(c)
  return r == 0 or nil, "exit", r
end
function os.tmpname() return "/home/tmp-" .. s.ticks() end
function os.setlocale() return "C" end

function os.time(t)
  local y, m, d, h, mi, se
  if t then
    y, m, d, h, mi, se = t.year, t.month, t.day, t.hour or 12, t.min or 0, t.sec or 0
    if not (y and m and d) then error("year, month and day are needed", 2) end
    y = y + (m - 1) // 12
    m = (m - 1) % 12 + 1
  else
    y, m, d, h, mi, se = s.now()
  end
  return (days(y, m, d) * 24 + h) * 3600 + mi * 60 + se
end

local dn = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"}
local mn = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"}
function os.date(f, t)
  f = (f or "%c"):gsub("^!", "")
  t = math.floor(t or os.time())
  local z = t // 86400 + 719468
  local era = z // 146097
  local doe = z - era * 146097
  local yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365
  local doy = doe - (365 * yoe + yoe // 4 - yoe // 100)
  local mp = (5 * doy + 2) // 153
  local r = {day = doy - (153 * mp + 2) // 5 + 1, month = mp < 10 and mp + 3 or mp - 9, hour = t % 86400 // 3600, min = t % 3600 // 60, sec = t % 60, isdst = false}
  r.year = yoe + era * 400 + (r.month <= 2 and 1 or 0)
  r.wday = (t // 86400 + 4) % 7 + 1
  r.yday = days(r.year, r.month, r.day) - days(r.year, 1, 1) + 1
  if f:sub(1, 2) == "*t" then return r end
  local two = function(v) return ("%02d"):format(v) end
  local x
  x = {
    Y = function() return tostring(r.year) end, y = function() return two(r.year % 100) end, m = function() return two(r.month) end, d = function() return two(r.day) end,
    H = function() return two(r.hour) end, M = function() return two(r.min) end, S = function() return two(r.sec) end, I = function() return two((r.hour + 11) % 12 + 1) end,
    p = function() return r.hour < 12 and "AM" or "PM" end, j = function() return ("%03d"):format(r.yday) end, w = function() return tostring(r.wday - 1) end,
    A = function() return dn[r.wday] end, a = function() return dn[r.wday]:sub(1, 3) end, B = function() return mn[r.month] end, b = function() return mn[r.month]:sub(1, 3) end,
    c = function() return x.a() .. " " .. x.b() .. (" %2d "):format(r.day) .. x.X() .. " " .. r.year end,
    x = function() return x.m() .. "/" .. x.d() .. "/" .. x.y() end, X = function() return x.H() .. ":" .. x.M() .. ":" .. x.S() end,
    D = function() return x.x() end, F = function() return x.Y() .. "-" .. x.m() .. "-" .. x.d() end, T = function() return x.X() end, R = function() return x.H() .. ":" .. x.M() end,
    n = function() return "\n" end, t = function() return "\t" end, ["%"] = function() return "%" end,
  }
  return (f:gsub("%%(.)", function(c) return x[c] and x[c]() or error("os.date does not know %" .. c, 3) end))
end

package.loaded.io = io
package.loaded.os = os
