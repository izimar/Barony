-- What a lich carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "lich" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  if unit:slot_open("weapon") then
    unit:equip("weapon", { look = 0, beatitude = 0, status = 4, item = "spellbook_lightning" })
  end
end, 100)
