-- What a kobold carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "kobold" }, function(e)
  local unit = e.unit
  local cultist = e.traits.cultist
  if unit:slot_open("weapon") then
    if cultist > 0 then
      if cultist == 1 then
        local roll1 = math.random(0, 4)
        if roll1 == 0 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(2, 4), item = "spellbook_cold" })
        elseif roll1 == 1 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(2, 4), item = "spellbook_fireball" })
        elseif roll1 == 2 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(2, 4), item = "spellbook_bleed" })
        elseif roll1 == 3 then
          unit:give({ look = "undroppable", beatitude = math.random(-1, 1), status = math.random(2, 4), item = "spellbook_stoneblood" })
        elseif roll1 == 4 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(2, 4), item = "magicstaff_bleed" })
        end
      else
        local roll2 = math.random(0, 4)
        if roll2 == 0 or roll2 == 1 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crossbow" })
        elseif roll2 == 2 then
          unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crossbow" })
        elseif roll2 == 3 or roll2 == 4 then
          unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "shortbow" })
        end
      end
    else
      local roll3 = math.random(0, 9)
      if roll3 <= 2 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "steel_sword" })
      elseif roll3 == 3 or roll3 == 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "steel_halberd" })
      elseif roll3 >= 5 and roll3 <= 8 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crossbow" })
      elseif roll3 == 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-2, 2), status = math.random(1, 4), item = "iron_axe" })
      end
    end
  end
  local roll4 = e.default_items
  local at4
  if roll4 >= 2 and roll4 <= 6 then at4 = 1
  elseif roll4 == 1 then at4 = 2
  else at4 = 3
  end
  if at4 and at4 <= 1 then
    if math.random(0, 19) == 0 then
      unit:give({ look = ((2 * (100 - 1)) // 4), beatitude = 0, status = 3, item = "enchanted_feather" })
    elseif math.random(0, 4) == 0 then
      if math.random(0, 1) ~= 0 then
        unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "tool_tinopener" })
      else
        unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "tool_towel" })
      end
    end
  end
  if at4 and at4 <= 2 then
    if unit:has_ranged_weapon() then
      if math.random(0, 4) > 0 then
        unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_slow" })
      end
    end
    at4 = nil
  end
  if unit:slot_open("offhand") then
    if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
      unit:give_quiver()
    elseif cultist > 0 then
      if cultist == 1 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 4, item = "tool_crystalshard" })
      else
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 4, item = "tool_lantern" })
      end
    else
      local roll5 = math.random(0, 9)
      if roll5 == 0 or roll5 == 1 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-2, 2), status = math.random(2, 3), item = "iron_shield" })
      elseif roll5 >= 2 and roll5 <= 5 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "steel_shield" })
      elseif roll5 == 6 or roll5 == 7 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 4, item = "tool_lantern" })
      elseif roll5 == 8 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "tool_crystalshard" })
      end
    end
  end
  if unit:slot_open("cloak") then
    if cultist > 0 then
      unit:equip("cloak", { look = (cultist - 1), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "cloak" })
    else
      local roll6 = math.random(0, 9)
      if roll6 >= 5 and roll6 <= 9 then
        unit:equip("cloak", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "cloak" })
      end
    end
  end
  if cultist > 0 and unit:slot_open("helmet") then
    unit:equip("helmet", { look = (cultist - 1), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "hat_hood" })
  end
end, 100)
