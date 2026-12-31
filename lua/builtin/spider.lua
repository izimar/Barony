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
