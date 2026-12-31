-- What a automaton carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "automaton" }, function(e)
  local unit = e.unit
  local greaterMonster = e.traits.greaterMonster ~= 0
  local roll1 = e.default_items
  if unit:slot_open("weapon") then
    if greaterMonster then
      local roll2 = math.random(0, 3)
      if roll2 == 0 then
        unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "magicstaff_lightning" })
      elseif roll2 == 1 then
        unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "crystal_spear" })
      elseif roll2 == 2 then
        unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "shortbow" })
      elseif roll2 == 3 then
        unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "crossbow" })
      end
    end
  end
  if unit:slot_open("helmet") then
    local roll3 = math.random(0, 9)
  end
  if unit:slot_open("offhand") then
    if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
      unit:give_quiver()
    elseif greaterMonster then
      local roll4 = math.random(0, 3)
      if roll4 == 0 then
        unit:equip("offhand", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "crystal_shield" })
      elseif roll4 == 1 then
        unit:equip("offhand", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "steel_shield_resistance" })
      elseif roll4 == 2 then
        unit:equip("offhand", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "steel_shield" })
      elseif roll4 == 3 then
        unit:equip("offhand", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "mirror_shield" })
      end
    end
  end
  if unit:slot_open("boots") then
    if greaterMonster then
      local roll5 = math.random(0, 3)
      if roll5 <= 3 then
        unit:equip("boots", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "steel_boots_levitation" })
      end
    end
  end
  if unit:slot_open("cloak") then
    if greaterMonster then
      local roll6 = math.random(0, 3)
      if roll6 == 0 then
        unit:equip("cloak", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "cloak_magicreflection" })
      elseif roll6 == 1 then
        unit:equip("cloak", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "cloak_protection" })
      elseif roll6 == 2 then
        unit:equip("cloak", { look = "undroppable", beatitude = math.random(-1, 0), status = 4, item = "cloak" })
      elseif roll6 == 3 then
      end
    end
  end
end, 100)
