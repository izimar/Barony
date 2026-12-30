-- What a moth carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "moth" }, function(e)
  local unit = e.unit
  if unit:attribute("special_npc") == "fire sprite" then
    unit:set_stat("hp", (unit:stat("lvl") * 10))
    unit:set_stat("max_hp", unit:stat("hp"))
    unit:set_stat("old_hp", unit:stat("hp"))
    unit:set_stat("str", (unit:stat("lvl") - 6))
    unit:set_stat("dex", unit:stat("lvl"))
    unit:set_stat("int", unit:stat("lvl"))
    unit:set_stat("con", unit:stat("lvl"))
    unit:set_stat("per", (3 + unit:stat("lvl")))
  end
end, 100)
