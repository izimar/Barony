-- A dryad readies a spell for its next attack; the engine casts it. A watcher prefers the distant
-- one, a branch staff adds a push.

on("monster_think", { monster = "dryad" }, function(e)
  local unit, target = e.unit, e.target
  if unit.cooldown > 0 then return end
  local watcher = unit:attribute("monster_d_type") == "watcher"
  local distance = e.distance
  local far = (target and target:has_ranged_weapon() and distance > 3) and 1 or 3
  local close = (target and distance < 2) and 2 or 4

  for _ = 1, 10 do -- one chance for each frame since the last event
    if math.random(0, far) == 0 and unit.strafe <= 0 and distance > 2 and watcher then
      unit:perform("far_cast")
      return
    end
    if unit:holds("weapon", "branch_staff") and distance < 3 and math.random(0, close) == 0 then
      unit:perform("push")
      return
    end
    if target and distance < 4 and math.random(0, 4) == 0 then
      unit:perform("near_cast")
      return
    end
  end
end, 100) -- after content handlers, so content can act first

-- The attack after a spell is readied casts it; the one after that only ends the stance.
local recovery = { far_cast = 250, push = 75, near_cast = 250 }
on("monster_attack", { monster = "dryad" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 then return end
  for stance, ticks in pairs(recovery) do
    if unit:in_stance(stance) then
      unit:act(function(act)
        act:pose(stance)
        unit:set_cooldown(ticks)
        act:wait_for_attack()
        act:skip_attack()
      end)
      return
    end
  end
end, 100)
