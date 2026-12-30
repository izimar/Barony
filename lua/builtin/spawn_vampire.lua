-- What a vampire carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "vampire" }, function(e)
  local unit = e.unit
  unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_vampiric_aura" })
  unit:give({ look = "undroppable", beatitude = 0, status = 1, item = "spellbook_drain_soul" })
  local roll1 = e.default_items
  local at1
  if roll1 >= 2 and roll1 <= 6 then at1 = 1
  elseif roll1 == 1 then at1 = 2
  else at1 = 3
  end
  if at1 and at1 <= 1 then
    if math.random(0, 3) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 2), item = "magicstaff_bleed" })
    end
  end
  if at1 and at1 <= 2 then
    if math.random(0, 9) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "vampire_doublet" })
    end
    at1 = nil
  end
  if unit:slot_open("weapon") then
    local roll2 = math.random(0, 9)
  end
  if unit:slot_open("helmet") then
    local roll3 = math.random(0, 9)
  end
  if unit:slot_open("offhand") then
    local roll4 = math.random(0, 9)
  end
end, 100)
