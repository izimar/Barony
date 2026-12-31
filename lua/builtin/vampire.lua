-- A vampire now and then drains whoever it is fighting, or wraps itself in its aura. It likes
-- humans, hungry ones most, and troubles other monsters less often.
on("monster_think", { monster = "vampire" }, function(e)
  local unit, target = e.unit, e.target
  if unit.cooldown > 0 or not target then return end

  local roll = math.random(0, target.monster ~= "" and 69 or 19)
  local needed = 1
  if unit.hp <= unit.max_hp * 0.8 then needed = needed + 1 end
  if unit.hp <= unit.max_hp * 0.4 then needed = needed + 3 end
  if target.creature == "human" then needed = needed + 1 end
  if target:stat("hunger") < 500 then needed = needed + 1 end
  if roll >= needed then return end

  local aura = false
  if not unit:has_effect("vampiricaura") then
    if unit.hp <= unit.max_hp * 0.4 and math.random(0, 3) > 0 then aura = true end
    if not aura and math.random(0, 4) == 0 then aura = true end
  end

  unit:act(function(act)
    if not act:hold(aura and "spellbook_vampiric_aura" or "spellbook_drain_soul") then return end
    act:pose("both_arms")
    act:attack_now()
    act:wait_for_attack()   -- cast
    unit:set_cooldown(aura and 500 or 300)
    act:wait_for_attack()   -- the weapon comes back instead of another swing
    act:skip_attack()
  end)
end, 100) -- after content handlers, so content can act first
