-- MAME autoboot script: boots Ikari Warriors, silences the game's own sound commands, then sends ONE music command
-- through the main CPU's sound latch ($C400) and quits after a fixed time.
-- Environment: IKARI_CMD (decimal), IKARI_BOOT (frames to wait, default 400), IKARI_SECONDS (run time after the command),
--              IKARI_STAMP (path of a text file that gets the emulated time of the injection in seconds)
local cmd   = tonumber(os.getenv("IKARI_CMD"))
local boot  = tonumber(os.getenv("IKARI_BOOT") or "400")
local secs  = tonumber(os.getenv("IKARI_SECONDS") or "30")
local stamp = os.getenv("IKARI_STAMP")
local m = manager.machine
local cpu = m.devices[":maincpu"]
local sp = cpu.spaces["program"]
local ours, sent = false, false
local logf = os.getenv("IKARI_LOG") and io.open(os.getenv("IKARI_LOG"), "w")
local function log(...) if logf then logf:write(string.format("%.3f ", m.time:as_double()), string.format(...), "\n"); logf:flush() end end
log("script v7 start cmd=%d", cmd)
log("maincpu tag %s, program space %s", cpu.tag, tostring(sp.name))
-- the tap rewrites what the game writes to the latch: our command passes, the game's own commands become $0E (stop) before ours and $00 (no effect) after it
sp:install_write_tap(0xc400, 0xc400, "ikari_latch", function(offset, data, mask)
  log("latch write %02x (ours=%s sent=%s)", data, tostring(ours), tostring(sent))
  if ours then return data end
  if sent then return 0x00 end   -- after our command: command 0 does nothing (type 0 in the sound CPU's table), so the song is not cut
  return 0x0e                    -- before it: $0E = stop whatever the game started
end)
log("taps installed")
local frame, done_at = 0, nil
-- preparation: $0E (stop) and $0D (quiet down), then the music command 30 frames later
local function send(v) ours = true; sp:write_u8(0xc400, v); ours = false; log("sent %02x at frame %d", v, frame) end
emu.register_frame_done(function()
  frame = frame + 1
  if frame % 600 == 0 then log("frame %d", frame) end
  if frame == boot then send(0x0e)
  elseif frame == boot + 10 then send(0x0d)
  elseif frame == boot + 30 then
    send(cmd); sent = true
    -- park the game's main CPU in an endless loop with interrupts off, so nothing else can reach the sound latch
    local ok, err = pcall(function()
      sp:write_u8(0xdff0, 0x18); sp:write_u8(0xdff1, 0xfe)
      cpu.state["IFF1"].value = 0
      cpu.state["PC"].value = 0xdff0
    end)
    log("park main cpu: %s %s", tostring(ok), tostring(err))
    local f = io.open(stamp, "w"); f:write(string.format("%.6f\n", m.time:as_double())); f:close()
    done_at = m.time:as_double() + secs
  elseif done_at and m.time:as_double() >= done_at then
    m:exit()
  end
end)
