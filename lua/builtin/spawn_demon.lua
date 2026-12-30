-- What a demon carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "demon" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    if math.random(0, 1) == 0 then
      unit:equip("weapon", { look = 0, beatitude = 0, status = 4, item = "spellbook_fireball" })
    end
  end
end, 100)
