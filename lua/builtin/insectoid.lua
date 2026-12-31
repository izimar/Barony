-- An insectoid throws what it carries, sometimes twice in a row, and sprays acid when crowded.

on("monster_think", { monster = "insectoid" }, function(e)
  local unit, target = e.unit, e.target
  if unit.cooldown > 0 then return end
  -- less often against other monsters
  local roll = math.random(0, (target and target.monster ~= "") and 79 or 39)
  local needed = 1
  if unit.hp <= unit.max_hp * 0.6 then needed = needed + 1 end
  if unit.hp <= unit.max_hp * 0.3 then needed = needed + 1 end
  if roll >= needed then return end

  unit:act(function(act)
    if not act:hold("thrown", true) then return end
    local twice = unit:count("weapon") > 1 and math.random(0, 1) == 0
    act:pose(twice and "double_throw" or "single_throw")
    act:wait_for_attack()
    unit:set_cooldown(250)
    act:wait_for_attack()
    act:skip_attack()
  end)
end, 100) -- after content handlers, so content can act first

on("monster_attack", { monster = "insectoid" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 or e.distance >= 3 then return end
  local needed = math.min(unit:enemies_within(3), 4) * 2
  if unit.hp <= unit.max_hp * 0.8 then needed = needed + 4 end
  if math.random(0, 19) >= needed then return end

  unit:act(function(act)
    if not act:hold("spellbook") and not unit:holds("weapon", "SPELLBOOK") then return end
    act:pose("acid")
    unit:set_cooldown(500)
    act:wait_for_attack() -- the spray
    act:skip_attack()
  end)
end, 100)
