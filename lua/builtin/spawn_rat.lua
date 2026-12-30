-- What a rat carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "rat" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    if math.random(0, 3) ~= 0 then
      if math.random(0, 1) ~= 0 then
        unit:give({ look = unit:random_look(), beatitude = 0, status = 4, item = "food_meat" })
      else
        unit:give({ look = unit:random_look(), beatitude = 0, status = 1, item = "food_cheese" })
      end
    end
  end
end, 100)
