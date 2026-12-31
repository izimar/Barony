-- What a crystalgolem carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "crystalgolem" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  local at1
  if roll1 >= 3 and roll1 <= 6 then at1 = 1
  elseif roll1 == 2 then at1 = 2
  elseif roll1 == 1 then at1 = 3
  else at1 = 4
  end
  if at1 and at1 <= 1 then
    if math.random(0, 9) == 0 then
      unit:give({ look = unit:random_look(), beatitude = 0, status = math.random(2, 4), item = unit:item_after("gem_rock", math.random(0, 16)) })
    end
  end
  if at1 and at1 <= 2 then
    if math.random(0, 19) == 0 then
      if math.random(0, 1) == 0 then
        unit:give({ look = unit:random_look(), beatitude = math.random(-2, 2), status = math.random(1, 4), item = unit:item_after("crystal_breastpiece", math.random(0, 4)) })
      elseif math.random(0, 4) == 0 then
        unit:give({ look = unit:random_look(), count = math.random(1, 3), beatitude = math.random(-2, 2), status = 4, item = "crystal_shuriken" })
      else
        unit:give({ look = unit:random_look(), beatitude = math.random(-2, 2), status = math.random(1, 4), item = unit:item_after("crystal_sword", math.random(0, 3)) })
      end
    end
  end
  if at1 and at1 <= 3 then
    if math.random(0, 1) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-2, 2), status = math.random(1, 4), item = unit:item_after("crystal_breastpiece", math.random(0, 4)) })
    elseif math.random(0, 4) == 0 then
      unit:give({ look = unit:random_look(), count = math.random(1, 3), beatitude = math.random(-2, 2), status = 4, item = "crystal_shuriken" })
    else
      unit:give({ look = unit:random_look(), beatitude = math.random(-2, 2), status = math.random(1, 4), item = unit:item_after("crystal_sword", math.random(0, 3)) })
    end
    at1 = nil
  end
end, 100)
