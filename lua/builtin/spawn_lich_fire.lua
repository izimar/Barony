-- What a lich fire carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "lich_fire" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  if unit:slot_open("weapon") then
    unit:equip("weapon", { look = unit:random_look(), beatitude = -5, status = 4, item = "crystal_sword" })
  end
end, 100)
