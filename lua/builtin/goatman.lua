-- A goatman sometimes drinks a healing potion or booze, or throws a chakram.

-- Takes the item in hand, throws it with the next attack, then spends a beat taking the
-- weapon back. False if it has none or cannot act.
local function use(unit, category, cooldown)
  local held = false
  unit:act(function(act)
    held = act:hold(category)
    if not held then return end
    act:wait_for_attack(1500) -- it keeps the item out while it closes in
    unit:set_cooldown(cooldown)
    act:wait_for_attack()     -- the item has been thrown
    act:skip_attack()
  end)
  return held
end

on("monster_think", { monster = "goatman" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 or e.spellbook then return end

  local melee = e.distance < 1.5
  if math.random(10) == 1 then
    if unit.hp <= unit.max_hp // 3 * 2 and use(unit, "healing_potion", 350) then return end
    if use(unit, "booze", 350) then return end
    if melee then
      use(unit, "thrown", 300)
      return
    end
  end
  if not melee and not e.ranged and math.random(10) == 1 then use(unit, "thrown", 300) end
end, 100) -- after content handlers, so content can act first
