-- What a dryad carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "dryad" }, function(e)
  local unit = e.unit
  if math.random(0, 1) == 0 then
    unit:set_attribute("monster_d_type", "watcher")
  else
    unit:set_attribute("monster_d_type", "nymph")
  end
  if unit:slot_open("weapon") then
    if unit:attribute("monster_d_type") == "nymph" then
      local roll1 = math.random(0, 9)
      if roll1 <= 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "branch_bow" })
      elseif roll1 >= 5 and roll1 <= 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "branch_bow_infected" })
      end
    elseif unit:attribute("monster_d_type") == "watcher" then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "branch_staff" })
    end
  end
  if unit:slot_open("offhand") then
    if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
      unit:give_quiver()
    else
    end
  end
end, 100)
