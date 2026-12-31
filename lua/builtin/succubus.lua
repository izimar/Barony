-- A succubus now and then charms whoever she is fighting, more readily when hurt or when they
-- are not thinking straight.
on("monster_think", { monster = "succubus" }, function(e)
  local unit, target = e.unit, e.target
  if unit.cooldown > 0 or not target then return end

  local roll = math.random(0, 39)
  local needed = 1
  if unit.hp <= unit.max_hp * 0.8 then needed = needed + 1 end
  if unit.hp <= unit.max_hp * 0.4 then needed = needed + 1 end
  if target:has_effect("confused") then needed = needed + 4 end
  if target:has_effect("drunk") and target.race ~= "iron_hills_dwarf" then needed = needed + 2 end
  if e.distance < 2.5 then needed = needed + 1 end
  if roll >= needed then return end

  unit:act(function(act)
    if not act:hold("spellbook") then return end
    act:wait_for_attack()   -- cast
    unit:set_cooldown(400)
    act:wait_for_attack()   -- the weapon comes back instead of another swing
    act:skip_attack()
  end)
end, 100) -- after content handlers, so content can act first

-- A succubus's touch can strip a piece of armor, and then it is gone.
on("monster_strike", { monster = "succubus" }, function(e)
  if not e.graze then e.unit:steal_armor(e.target) end
end, 100)
