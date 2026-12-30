-- What a earth elemental carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "earth_elemental" }, function(e)
  local unit = e.unit
  if unit:attribute("SUMMONED_CREATURE") == "1" then
    unit:set_stat("hp", (40 + (math.max(0, (unit:stat("lvl") - 5)) * 5)))
    unit:set_stat("max_hp", unit:stat("hp"))
    unit:set_stat("old_hp", unit:stat("hp"))
    unit:set_stat("str", (5 + (math.max(0, (unit:stat("lvl") - 5)) * 1)))
    unit:set_stat("dex", (unit:stat("lvl") // 5))
    unit:set_stat("con", (5 + unit:stat("lvl")))
    unit:set_stat("per", (5 + (unit:stat("lvl") // 4)))
  end
end, 100)
