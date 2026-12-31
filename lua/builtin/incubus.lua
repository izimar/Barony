-- An incubus now and then blinks to whoever it is fighting, steals their weapon, charms them or
-- throws a potion at them.

-- Takes the item in hand for the next attack and the weapon back instead of the one after. False
-- if it has none.
local function use(unit, item, cooldown, stance, whole_stack)
  local took = false
  unit:act(function(act)
    took = act:hold(item, whole_stack)
    if not took then return end
    if stance then act:pose(stance) end
    act:wait_for_attack()
    unit:set_cooldown(cooldown)
    act:wait_for_attack()
    -- a stolen weapon changes its stance; then it fights on
    if not stance or act:posed() then act:skip_attack() end
  end)
  return took
end

on("monster_think", { monster = "incubus" }, function(e)
  local unit, target = e.unit, e.target
  if not target or unit.name:sub(1, 11) == "inner demon" then return end

  local hurt = unit.hp <= unit.max_hp * 0.8
  if math.random(0, 49) < 1 + (e.distance > 5 and 4 or 0) + (hurt and 4 or 0) then
    unit:teleport_near(target)
    return
  end
  if unit.cooldown > 0 then return end

  local charm = not target:has_effect("pacify")
  local steal = target:equipped("weapon")
  local bonus = 0
  if steal or charm then
    if hurt then bonus = bonus + 1 end
    if unit.hp <= unit.max_hp * 0.4 then bonus = bonus + 1 end
    local needed = 1 + bonus
    if target:has_effect("confused") then needed = needed + 4 end
    if target:has_effect("drunk") and target.race ~= "iron_hills_dwarf" then needed = needed + 2 end
    if target:has_effect("pacify") then needed = needed + 2 end
    if steal and charm then
      if math.random(0, 7) == 0 then steal = false else charm = false end
    end
    -- less often against other monsters
    local roll = math.random(0, (steal and target.monster ~= "") and 79 or 39)
    if steal and not unit:equipped("weapon") then needed = needed + 3 end
    if roll < needed then
      if steal then
        if use(unit, "spellbook_steal_weapon", 500, "both_arms") then return end
      elseif use(unit, "spellbook_charm", 300) then
        return
      end
    end
  end

  if math.random(0, target.monster ~= "" and 59 or 29) < 2 + bonus then
    local potion = unit:attribute("special_npc") == "johann" and "random_potion" or "potion"
    use(unit, potion, 500, nil, true)
  end
end, 100) -- after content handlers, so content can act first

-- the rest after a blink starts with the next attack
on("monster_attack", { monster = "incubus" }, function(e)
  if e.unit.cooldown == 0 and e.unit:in_stance("teleport") then e.unit:set_cooldown(200) end
end, 100)
