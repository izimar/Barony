-- A spider crowded or hurt casts its web.

on("monster_attack", { monster = "spider" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 or e.distance >= 3 then return end
  local needed = math.min(unit:enemies_within(3), 4) * 2
  if unit:attribute("special_npc") ~= "" then
    if unit.hp <= unit.max_hp * 0.4 then needed = needed + 20
    elseif unit.hp <= unit.max_hp then needed = needed + 10 end
  elseif unit.hp <= unit.max_hp * 0.4 then needed = needed + 8
  elseif unit.hp <= unit.max_hp * 0.8 then needed = needed + 4 end
  if math.random(0, 19) >= needed then return end

  unit:act(function(act)
    if not act:hold("spellbook") and not unit:holds("weapon", "SPELLBOOK") then return end
    act:pose("web")
    unit:set_cooldown(500)
    act:wait_for_attack() -- the web
    act:skip_attack()
  end)
end, 100) -- after content handlers, so content can act first

-- A spider's bite poisons. A player in a spider's shape needs a fully charged strike.
on("monster_strike", { monster = "spider" }, function(e)
  local unit, target = e.unit, e.target
  if e.graze then
    if unit.is_player then return end
    target:afflict("poisoned", math.max(200, 300 - target:stat("con_total") * 20))
    target:tell(686, 4089) -- the second line when spiders are filtered
    return
  end
  if unit.is_player and not e.charged then return end
  target:afflict("poisoned", math.max(200, 600 - target:stat("con_total") * 20), unit)
  target:tell(686, 4089)
  target:gore(211, 3)
end, 100)
