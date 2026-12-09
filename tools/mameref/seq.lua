-- BMApple3: drives MAME's apple3 for reference screenshots, as the PC
-- simulator's scripts drive BMApple3 (see docs/UPDATING.md).
--
--   SEQ="2400:ret 3600:esc 3800:down" SNAPS="4200,6000" END=6001 \
--     mame apple3 -window -nothrottle -skip_gameinfo -sound none \
--       -flop1 disk.dsk -snapshot_directory snap -autoboot_script seq.lua
--
-- SEQ: frame:key pairs, key one of ret, esc, down, up (held 4 frames), or
-- text to type. SNAPS: frames to save a snapshot at. END: the frame to quit.
-- Frames count from MAME's start, as the simulator's do.
local n = 0
local nat = manager.machine.natkeyboard
local fields = {}
for _, p in pairs(manager.machine.ioport.ports) do
  for name, f in pairs(p.fields) do fields[name] = f end
end
local function find(pat)
  for name, f in pairs(fields) do if name:find(pat) then return f end end
end
local down, up = find("↓"), find("↑")
local ev, held = {}, {}
for f, k in string.gmatch(os.getenv("SEQ") or "", "(%d+):(%S+)") do ev[tonumber(f)] = k end
local snaps = {}
for f in string.gmatch(os.getenv("SNAPS") or "", "%d+") do snaps[tonumber(f)] = true end
local last = tonumber(os.getenv("END") or "6000")
emu.register_frame_done(function()
  n = n + 1
  if held[n] then held[n]:clear_value() end
  local k = ev[n]
  if k == "down" then down:set_value(1); held[n + 4] = down
  elseif k == "up" then up:set_value(1); held[n + 4] = up
  elseif k == "ret" then nat:post("\r")
  elseif k == "esc" then nat:post("\27")
  elseif k then nat:post(k) end
  if snaps[n] then manager.machine.video:snapshot() end
  if n >= last then manager.machine:exit() end
end)
