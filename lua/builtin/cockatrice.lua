-- A cockatrice surrounded or hurt turns to its stone spell; otherwise it may flurry.

on("monster_attack", { monster = "cockatrice" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 then return end
  local needed = math.min(unit:enemies_within(3), 4) * 2
  if unit.hp <= unit.max_hp * 0.5 then needed = needed + 4 end
  if math.random(0, 19) < needed then
    unit:act(function(act)
      if not act:hold("spellbook") then return end
      unit:set_cooldown(250)
      act:wait_for_attack() -- the spell
    end)
    return
  end

  local health = unit.hp / unit.max_hp
  local chance = health > 0.6 and 2 or health > 0.4 and 3 or health > 0.2 and 4 or 5
  if math.random(0, 19) < chance then
    unit:set_cooldown(100) -- the engine flurries while this is fresh
  end
end, 100) -- after content handlers, so content can act first
