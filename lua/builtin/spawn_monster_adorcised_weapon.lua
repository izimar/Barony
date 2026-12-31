-- What a monster adorcised weapon carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "monster_adorcised_weapon" }, function(e)
  local unit = e.unit
  if unit:slot_open("weapon") then
    local pick = math.random(0, 7)
    local roll1 = pick
    if roll1 == 0 or roll1 == 1 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "iron_sword" })
    elseif roll1 == 2 or roll1 == 3 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "iron_spear" })
    elseif roll1 == 4 or roll1 == 5 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "iron_mace" })
    elseif roll1 == 6 or roll1 == 7 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "iron_axe" })
    elseif roll1 == 8 or roll1 == 9 then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "magicstaff_fire" })
    end
  end
end, 100)
