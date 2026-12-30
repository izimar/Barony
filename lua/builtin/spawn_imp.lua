-- What a imp carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "imp" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    if math.random(0, 3) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = unit:item_after("spellbook_forcebolt", math.random(0, 20)) })
    end
  end
  if unit:slot_open("weapon") then
    unit:equip("weapon", { look = 0, beatitude = 0, status = 4, item = "spellbook_fireball" })
  end
end, 100)
