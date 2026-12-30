-- What a goatman carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "goatman" }, function(e)
  local unit = e.unit
  local spawnedBoss = e.traits.spawnedBoss ~= 0
  local minion = e.traits.minion ~= 0
  local noFollowers = e.traits.noFollowers ~= 0
  local isShaman = false
  if math.random(0, 1) ~= 0 and not spawnedBoss and not minion then
    isShaman = true
    if not unit:has_leader() and not noFollowers and math.random(0, 1) == 0 then
      unit:summon_follower("goatman")
      if math.random(0, 4) == 0 then
        unit:summon_follower("goatman")
      end
    end
  else
    unit:set_stat("dex", unit:stat("dex") + 1)
  end
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    if isShaman and math.random(0, 9) == 0 then
      local roll2 = math.random(0, 3)
      if roll2 == 0 then
        unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "spellbook_slow" })
      elseif roll2 == 1 then
        unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "spellbook_fireball" })
      elseif roll2 == 2 then
        unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "spellbook_cold" })
      elseif roll2 == 3 then
        unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "spellbook_forcebolt" })
      end
    end
  end
  if not spawnedBoss then
    if not isShaman and math.random(0, 2) > 0 then
      unit:give({ look = unit:random_look(), count = (math.random(0, 2 - 1) + 1), beatitude = 0, status = 3, item = "steel_chakram" })
    end
    local numpotions = (math.random(0, 4 - 1) + 2)
    if math.random(0, 2) == 0 then
      local numhealpotion = math.random(1, 2)
      unit:give({ look = unit:random_look(), count = numhealpotion, beatitude = 0, status = math.random(1, 3), item = "potion_healing" })
      numpotions = numpotions - numhealpotion
    end
    if math.random(0, 3) > 0 then
      unit:give({ look = "undroppable", count = numpotions, beatitude = 0, status = math.random(1, 3), item = "potion_booze" })
    end
  end
  if isShaman then
    if unit:slot_open("offhand") then
      local roll3 = math.random(0, 19)
      if roll3 <= 7 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "tool_crystalshard" })
      elseif roll3 == 8 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "mirror_shield" })
      else
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "tool_lantern" })
      end
    end
    if unit:slot_open("cloak") then
      local roll4 = math.random(0, 9)
      if roll4 == 0 or roll4 == 1 then
      else
        unit:equip("cloak", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "cloak" })
      end
    end
    if unit:slot_open("helmet") then
      local roll5 = math.random(0, 9)
      if roll5 == 0 or roll5 == 1 then
        unit:equip("helmet", { look = 0, beatitude = math.random(-1, 1), status = 2, item = "hat_hood" })
      else
        unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "hat_wizard" })
      end
    end
    if unit:slot_open("breastplate") then
      local roll6 = math.random(0, 9)
      if roll6 == 0 or roll6 == 1 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "wizard_doublet" })
      elseif roll6 == 2 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "leather_breastpiece" })
      end
    end
    if unit:slot_open("boots") then
      local roll7 = math.random(0, 19)
      if roll7 <= 3 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "iron_boots" })
      elseif roll7 == 19 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "crystal_boots" })
      else
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "steel_boots" })
      end
    end
    if unit:slot_open("weapon") then
      local roll8 = math.random(0, 11)
      if roll8 <= 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "magicstaff_cold" })
      elseif roll8 >= 5 and roll8 <= 8 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "magicstaff_fire" })
      elseif roll8 == 9 then
        local roll9 = math.random(0, 3)
        if roll9 == 0 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(1, 2), item = "spellbook_slow" })
        elseif roll9 == 1 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(1, 3), item = "spellbook_fireball" })
        elseif roll9 == 2 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(1, 3), item = "spellbook_cold" })
        elseif roll9 == 3 then
          unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(1, 3), item = "spellbook_forcebolt" })
        end
      else
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "magicstaff_slow" })
      end
    end
  else
    if unit:slot_open("breastplate") then
      local roll10 = math.random(0, 19)
      if roll10 <= 2 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "steel_breastpiece" })
      elseif roll10 == 3 or roll10 == 4 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "leather_breastpiece" })
      elseif roll10 == 5 or roll10 == 6 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "iron_breastpiece" })
      elseif roll10 == 19 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crystal_breastpiece" })
      end
    end
    if unit:slot_open("boots") then
      local roll11 = math.random(0, 19)
      if roll11 <= 3 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "iron_boots" })
      elseif roll11 == 19 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "crystal_boots" })
      else
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "steel_boots" })
      end
    end
    if unit:slot_open("weapon") then
      local roll12 = math.random(0, 19)
      if roll12 <= 7 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "steel_axe" })
      elseif roll12 == 18 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crystal_battleaxe" })
      elseif roll12 == 19 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crystal_mace" })
      else
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "steel_mace" })
      end
    end
  end
end, 100)
