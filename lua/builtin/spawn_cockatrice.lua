-- What a cockatrice carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "cockatrice" }, function(e)
  local unit = e.unit
  unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_stoneblood" })
  local minValue = 70
  local maxValue = 80
  local numRolls = 1
  if math.random(0, 1) == 0 then
    numRolls = numRolls + 1
    if math.random(0, 1) == 0 then
      numRolls = numRolls + 1
    end
  end
  local roll1 = e.default_items
  local at1
  if roll1 >= 4 and roll1 <= 6 then at1 = 1
  elseif roll1 == 3 then at1 = 2
  elseif roll1 == 2 then at1 = 3
  elseif roll1 == 1 then at1 = 4
  else at1 = 5
  end
  if at1 and at1 <= 1 then
    if math.random(0, 19) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "spellbook_stoneblood" })
    end
  end
  if at1 and at1 <= 2 then
    if math.random(0, 4) == 0 then
      if math.random(0, 2) == 0 then
        unit:give({ look = ((2 * (100 - 1)) // 4), beatitude = 0, status = 2, item = "enchanted_feather" })
      else
        unit:give({ look = unit:random_look(), count = math.random(1, 2), beatitude = 0, status = 4, item = unit:item_after("gem_luck", math.random(0, 15)) })
      end
    end
  end
  if at1 and at1 <= 3 then
    if math.random(0, 9) < 3 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "magicstaff_stoneblood" })
    end
  end
  if at1 and at1 <= 4 then
    for i = 0, numRolls - 1 do
      if math.random(0, 2) == 0 then
        minValue = 100
        maxValue = 100
      end
      local itemType = unit:item_within_value("potion", minValue, maxValue)
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = itemType })
      minValue = 70
      maxValue = 80
    end
    at1 = nil
  end
end, 100)
