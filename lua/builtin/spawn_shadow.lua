-- What a shadow carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "shadow" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    if math.random(0, 19) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-2, 2), status = math.random(2, 4), item = "mask_spooky" })
    end
  end
end, 100)
