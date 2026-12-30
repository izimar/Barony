-- What a ghoul carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "ghoul" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  local at1
  if roll1 >= 3 and roll1 <= 6 then at1 = 1
  elseif roll1 == 2 then at1 = 2
  elseif roll1 == 1 then at1 = 3
  else at1 = 4
  end
  if at1 and at1 <= 1 then
    if math.random(0, 19) == 0 then
      unit:give({ look = unit:random_look(), beatitude = 2, status = 3, item = "potion_water" })
    end
  end
  if at1 and at1 <= 2 then
    if math.random(0, 9) == 0 then
      unit:give({ look = unit:random_look(), beatitude = 1, status = 1, item = unit:level_item("tool", 0, e.floor) })
    end
  end
  if at1 and at1 <= 3 then
    if math.random(0, 3) == 0 then
      unit:give({ look = unit:random_look(), beatitude = -1, status = 1, item = "food_meat" })
    end
    at1 = nil
  end
end, 100)
