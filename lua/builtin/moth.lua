-- A moth now and then takes flight to cast; a fire sprite whenever it can.

local function choose(e)
  local unit = e.unit
  if unit.cooldown > 0 or e.distance >= 8 or not e.target then return end
  local roll = math.random(0, 39)
  if unit:attribute("fire_sprite") ~= "" then roll = 0 end
  local needed = 2
  if unit.hp <= unit.max_hp * 0.8 then needed = needed + 2 end
  if unit.hp <= unit.max_hp * 0.4 then needed = needed + 3 end
  if e.distance < 1.5 then needed = needed + 5 end
  if roll < needed then
    unit:perform("moth_flight") -- the engine carries it out
  end
end
on("monster_think", { monster = "moth" }, choose, 100) -- after content handlers
on("monster_recover", { monster = "moth" }, choose, 100) -- and late in a swing

-- The attack after a spell is readied casts it; the one after that only ends the stance.
on("monster_attack", { monster = "moth" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 then return end
  if unit:in_stance("moth_flight") then
    unit:act(function(act)
      act:pose("moth_flight")
      unit:set_cooldown(250)
      act:wait_for_attack()
      act:skip_attack()
    end)
    return
  end
end, 100)
