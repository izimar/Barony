-- A bugbear now and then raises its guard and circles. Followers take turns with their leader.

local function choose(e)
  local unit = e.unit
  if unit.cooldown > 0 or not e.target then return end
  if e.distance >= 3 and not unit:has_ranged_weapon() then return end
  local needed = 2
  if unit.hp <= unit.max_hp * 0.8 then needed = needed + 2 end
  if unit.hp <= unit.max_hp * 0.4 then needed = needed + 3 end
  if e.distance < 1.5 then needed = needed + 5 end
  if math.random(0, 39) >= needed then return end

  local leader = unit:followed()
  -- not while the leader has only just raised its guard, and only half the time after
  if leader and leader:in_stance("defensive_stance")
    and (math.random(0, 1) ~= 0 or leader.cooldown >= 450) then
    return
  end
  unit:set_cooldown(500)
  unit:perform("defensive_stance") -- the engine holds it and does the circling
end
on("monster_think", { monster = "bugbear" }, choose, 100) -- after content handlers
on("monster_recover", { monster = "bugbear" }, choose, 100) -- and late in a swing
