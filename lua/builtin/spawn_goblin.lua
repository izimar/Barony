-- What a goblin carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "goblin" }, function(e)
  local unit = e.unit
  local potatoking = e.traits.potatoking ~= 0
  local roll1 = e.default_items
  if not potatoking then
    if unit:slot_open("weapon") then
      local roll2 = math.random(0, 9)
      if roll2 <= 2 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "shortbow" })
      elseif roll2 >= 3 and roll2 <= 5 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "bronze_axe" })
      elseif roll2 == 6 or roll2 == 7 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "iron_mace" })
      elseif roll2 == 8 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "iron_axe" })
      elseif roll2 == 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 4, item = "magicstaff_fire" })
      end
    end
    if unit:equipped("weapon") and unit:holds("weapon", "melee") then
      unit:set_stat("chr", -3)
    end
    if unit:slot_open("offhand") then
      if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
        unit:give_quiver()
      else
        local roll3 = math.random(0, 9)
        if roll3 == 0 or roll3 == 1 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "tool_torch" })
        elseif roll3 == 5 or roll3 == 6 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 1, item = "wooden_shield" })
        elseif roll3 == 7 or roll3 == 8 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 1, item = "bronze_shield" })
        elseif roll3 == 9 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 1, item = "iron_shield" })
        end
      end
    end
    if unit:slot_open("cloak") then
      local roll4 = math.random(0, 9)
      if roll4 >= 6 and roll4 <= 8 then
        unit:equip("cloak", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "cloak" })
      elseif roll4 == 9 then
        unit:equip("cloak", { look = unit:random_look(), beatitude = 0, status = 2, item = "cloak_magicreflection" })
      end
    end
    if unit:slot_open("helmet") then
      local roll5 = math.random(0, 9)
      local at5
      if roll5 == 0 or roll5 == 1 then at5 = 1
      elseif roll5 == 2 then at5 = 2
      elseif roll5 == 3 or roll5 == 4 then at5 = 3
      elseif roll5 == 5 then at5 = 4
      elseif roll5 == 6 then at5 = 5
      elseif roll5 == 7 then at5 = 6
      elseif roll5 == 8 or roll5 == 9 then at5 = 7
      end
      if at5 and at5 <= 1 then
        at5 = nil
      end
      if at5 and at5 <= 2 then
        unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = unit:item_after("hat_wolf_hood", math.random(0, 3)) })
        at5 = nil
      end
      if at5 and at5 <= 3 then
        unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "hat_phrygian" })
        at5 = nil
      end
      if at5 and at5 <= 4 then
        unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "hat_wizard" })
        at5 = nil
      end
      if at5 and at5 <= 5 then
        if unit:equipped("weapon") and unit:holds("weapon", "magicstaff") then
          unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "hat_headdress" })
          at5 = nil
        end
      end
      if at5 and at5 <= 6 then
        unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "leather_helm" })
        at5 = nil
      end
      if at5 and at5 <= 7 then
        unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "iron_helm" })
        at5 = nil
      end
    end
    if unit:slot_open("breastplate") then
      local roll6 = math.random(0, 9)
      if roll6 >= 5 and roll6 <= 7 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 1, item = "leather_breastpiece" })
      elseif roll6 == 8 or roll6 == 9 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 1, item = "iron_breastpiece" })
      end
    end
    if unit:slot_open("mask") then
      local roll7 = math.random(0, 19)
      if roll7 == 0 then
        unit:equip("mask", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 2, item = "mask_grass_sprig" })
      end
    end
  end
end, 100)
