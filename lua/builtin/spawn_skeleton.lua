-- What a skeleton carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "skeleton" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  if unit:slot_open("weapon") then
    local roll2 = math.random(0, 9)
    if roll2 <= 3 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 0), status = 2, item = "shortbow" })
    elseif roll2 >= 4 and roll2 <= 7 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 0), status = 2, item = "crossbow" })
    elseif roll2 == 8 or roll2 == 9 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 0), status = 4, item = "magicstaff_cold" })
    end
  end
  if unit:slot_open("helmet") then
    local roll3 = math.random(0, 9)
    if roll3 == 5 then
      unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 0), status = 1, item = "leather_helm" })
    elseif roll3 >= 6 and roll3 <= 9 then
      unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 0), status = 1, item = "iron_helm" })
    end
  end
  if unit:slot_open("offhand") then
    if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
      unit:give_quiver()
    else
      local roll4 = math.random(0, 9)
      if roll4 == 6 or roll4 == 7 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 0), status = 1, item = "wooden_shield" })
      elseif roll4 == 8 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 0), status = 1, item = "bronze_shield" })
      elseif roll4 == 9 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 0), status = 1, item = "iron_shield" })
      end
    end
  end
end, 100)
