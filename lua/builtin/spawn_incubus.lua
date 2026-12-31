-- What a incubus carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "incubus" }, function(e)
  local unit = e.unit
  local lesserMonster = e.traits.lesserMonster ~= 0
  unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_steal_weapon" })
  unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_charm" })
  if unit:attribute("special_npc") == "johann" then
  elseif math.random(0, 3) == 0 then
    unit:give({ look = "undroppable", count = math.random(0, 2), beatitude = 0, status = 3, item = "potion_confusion" })
  else
    unit:give({ look = "undroppable", count = math.random(1, 3), beatitude = 0, status = 3, item = "potion_booze" })
  end
  local roll1 = e.default_items
  local at1
  if roll1 >= 3 and roll1 <= 6 then at1 = 1
  elseif roll1 == 2 then at1 = 2
  elseif roll1 == 1 then at1 = 3
  else at1 = 4
  end
  if at1 and at1 <= 1 then
    if math.random(0, 1) == 0 and not lesserMonster then
      unit:give({ look = unit:random_look(), beatitude = 0, status = 3, item = "magicstaff_cold" })
    end
  end
  if at1 and at1 <= 2 then
    if math.random(0, 4) == 0 then
      if math.random(0, 1) == 0 then
        unit:give({ look = unit:random_look(), beatitude = math.random(-2, 0), status = 2, item = "mask_masquerade" })
      else
        unit:give({ look = unit:random_look(), count = math.random(1, 2), beatitude = 0, status = 3, item = "potion_confusion" })
      end
    end
  end
  if at1 and at1 <= 3 then
    if math.random(0, 2) == 0 then
      unit:give({ look = unit:random_look(), count = math.random(1, 3), beatitude = 0, status = 3, item = "potion_booze" })
    end
    at1 = nil
  end
  if lesserMonster then
    if unit:slot_open("weapon") then
      local roll2 = math.random(0, 9)
      if roll2 == 0 or roll2 == 1 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "crossbow" })
      elseif roll2 >= 2 and roll2 <= 8 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_halberd" })
      elseif roll2 == 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "magicstaff_cold" })
      end
    end
  elseif unit:slot_open("weapon") then
    local roll3 = math.random(0, 9)
    if roll3 <= 3 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "crystal_spear" })
    elseif roll3 >= 4 and roll3 <= 6 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "crossbow" })
    elseif roll3 == 7 or roll3 == 8 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_halberd" })
    elseif roll3 == 9 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "magicstaff_cold" })
    end
  end
  if unit:slot_open("offhand") then
    if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
      unit:give_quiver()
    else
      local roll4 = math.random(0, 9)
      if roll4 == 8 or roll4 == 9 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "mirror_shield" })
      end
    end
  end
end, 100)
