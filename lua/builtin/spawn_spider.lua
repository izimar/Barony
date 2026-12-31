-- What a spider carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "spider" }, function(e)
  local unit = e.unit
  unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_spray_web" })
  local roll1 = e.default_items
end, 100)
