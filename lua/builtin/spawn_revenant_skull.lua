-- What a revenant skull carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "revenant_skull" }, function(e)
  local unit = e.unit
  if unit:attribute("revenant_skull") ~= "" then
    unit:set_stat("hp", (80 + (math.max(0, (unit:stat("lvl") - 5)) * 4)))
    unit:set_stat("max_hp", unit:stat("hp"))
    unit:set_stat("old_hp", unit:stat("hp"))
    unit:set_stat("str", (10 + (math.max(0, (unit:stat("lvl") - 5)) // 3)))
    unit:set_stat("dex", (3 + (math.max(0, (unit:stat("lvl") - 5)) // 3)))
    unit:set_stat("con", (5 + (math.max(0, (unit:stat("lvl") - 5)) // 4)))
    unit:set_stat("per", (8 + (math.max(0, (unit:stat("lvl") - 5)) // 3)))
  end
end, 100)
