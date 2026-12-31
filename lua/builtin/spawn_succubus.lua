-- What a succubus carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "succubus" }, function(e)
  local unit = e.unit
  unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_charm" })
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    if unit:attribute("special_npc") == "lilith" and math.random(0, 3) > 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = 4, item = "magicstaff_charm" })
    elseif math.random(0, 9) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 2), item = "magicstaff_charm" })
    elseif math.random(0, 9) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-2, 0), status = 2, item = "mask_masquerade" })
    end
  end
end, 100)
