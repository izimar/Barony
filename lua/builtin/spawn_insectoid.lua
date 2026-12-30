-- What a insectoid carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "insectoid" }, function(e)
  local unit = e.unit
  local lesserMonster = e.traits.lesserMonster ~= 0
  unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_acid_spray" })
  local roll1 = e.default_items
  local at1
  if roll1 >= 3 and roll1 <= 6 then at1 = 1
  elseif roll1 == 1 or roll1 == 2 then at1 = 2
  else at1 = 3
  end
  if at1 and at1 <= 1 then
    if not lesserMonster and math.random(0, 19) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "spellbook_acid_spray" })
    end
  end
  if at1 and at1 <= 2 then
    if lesserMonster then
      unit:give({ look = "undroppable", count = math.random(0, 1), beatitude = 0, status = 2, item = "iron_dagger" })
    else
      unit:give({ look = "undroppable", count = math.random(2, 5), beatitude = 0, status = 2, item = "iron_dagger" })
    end
    at1 = nil
  end
  if lesserMonster then
    if unit:slot_open("weapon") then
      local roll2 = math.random(0, 9)
      if roll2 == 0 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "iron_spear" })
      elseif roll2 >= 1 and roll2 <= 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "shortbow" })
      elseif roll2 == 5 then
        if math.random(0, 1) ~= 0 then
          unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "longbow" })
        else
          unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "shortbow" })
        end
      elseif roll2 == 6 or roll2 == 7 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_sword" })
      elseif roll2 == 8 or roll2 == 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_halberd" })
      end
    end
    if unit:slot_open("offhand") then
      if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
        unit:give_quiver(lesserMonster)
      else
        local roll3 = math.random(0, 9)
        if roll3 <= 4 then
        elseif roll3 == 5 or roll3 == 6 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "steel_shield" })
        elseif roll3 >= 7 and roll3 <= 9 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "iron_shield" })
        end
      end
    end
    if unit:slot_open("cloak") then
      local roll4 = math.random(0, 9)
      if roll4 >= 5 and roll4 <= 9 then
        unit:equip("cloak", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "cloak" })
      end
    end
    if unit:slot_open("boots") then
      local roll5 = math.random(0, 9)
      if roll5 == 0 or roll5 == 1 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "steel_boots" })
      elseif roll5 >= 2 and roll5 <= 6 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "iron_boots" })
      elseif roll5 >= 7 and roll5 <= 9 then
      end
    end
  else
    if unit:slot_open("weapon") then
      local roll6 = math.random(0, 19)
      if roll6 == 0 or roll6 == 1 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "shortbow" })
      elseif roll6 >= 2 and roll6 <= 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "longbow" })
      elseif roll6 == 5 or roll6 == 6 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "compound_bow" })
      elseif roll6 == 7 or roll6 == 8 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "steel_sword" })
      elseif roll6 >= 9 and roll6 <= 13 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "steel_halberd" })
      elseif roll6 >= 14 and roll6 <= 16 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crystal_sword" })
      elseif roll6 >= 17 and roll6 <= 19 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crystal_spear" })
      end
    end
    if unit:slot_open("offhand") then
      if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
        unit:give_quiver(lesserMonster)
      else
        local roll7 = math.random(0, 19)
        if roll7 <= 7 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "steel_shield" })
        elseif roll7 >= 8 and roll7 <= 11 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "iron_shield" })
        elseif roll7 == 18 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "crystal_shield" })
        elseif roll7 == 19 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crystal_shield" })
        end
      end
    end
    if unit:slot_open("cloak") then
      local roll8 = math.random(0, 9)
      if roll8 >= 5 and roll8 <= 9 then
        unit:equip("cloak", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "cloak" })
      end
    end
    if unit:slot_open("boots") then
      local roll9 = math.random(0, 19)
      if roll9 <= 2 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "steel_boots" })
      elseif roll9 >= 3 and roll9 <= 6 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 3), item = "iron_boots" })
      elseif roll9 == 19 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "crystal_boots" })
      end
    end
  end
end, 100)
