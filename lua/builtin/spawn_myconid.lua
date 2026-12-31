-- What a myconid carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "myconid" }, function(e)
  local unit = e.unit
  if unit:attribute("monster_m_type") == "" then
    if math.random(0, 1) == 0 then
      unit:set_attribute("monster_m_type", "duster")
    else
      unit:set_attribute("monster_m_type", "discanter")
    end
  end
  if unit:attribute("monster_m_type") == "duster" then
    unit:give({ look = unit:random_look(), count = math.random(2, 3), beatitude = 0, status = 3, item = "dust_ball" })
  end
  if unit:attribute("monster_m_type") == "duster" then
    if unit:slot_open("weapon") then
      local roll1 = math.random(0, 9)
      if roll1 <= 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "iron_axe" })
      elseif roll1 >= 5 and roll1 <= 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "iron_mace" })
      end
    end
  elseif unit:attribute("monster_m_type") == "discanter" then
    if unit:slot_open("weapon") then
      local roll2 = math.random(0, 9)
      if roll2 <= 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "quarterstaff" })
      elseif roll2 >= 5 and roll2 <= 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 4), item = "quarterstaff" })
      end
    end
  end
end, 100)
