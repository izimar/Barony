-- What a human carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "human" }, function(e)
  local unit = e.unit
  local special = e.traits.special ~= 0
  local female = e.traits.female ~= 0
  if not special then
    if unit:slot_open("weapon") then
      local roll1 = math.random(0, 9)
      if roll1 == 0 or roll1 == 1 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "shortbow" })
      elseif roll1 == 2 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "bronze_axe" })
      elseif roll1 == 3 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "bronze_mace" })
      elseif roll1 == 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "iron_mace" })
      elseif roll1 == 5 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "bronze_sword" })
      elseif roll1 == 6 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "iron_spear" })
      elseif roll1 == 7 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "iron_axe" })
      elseif roll1 == 8 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "iron_sword" })
      elseif roll1 == 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = 0, status = 2, item = "crossbow" })
      end
    end
    if unit:slot_open("offhand") then
      if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
        unit:give_quiver()
      else
        local roll2 = math.random(0, 9)
        if roll2 <= 2 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = 0, status = 3, item = "tool_torch" })
        elseif roll2 == 5 or roll2 == 6 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = 0, status = 2, item = "wooden_shield" })
        elseif roll2 == 7 or roll2 == 8 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = 0, status = 2, item = "bronze_shield" })
        elseif roll2 == 9 then
          unit:equip("offhand", { look = unit:random_look(), beatitude = 0, status = 2, item = "iron_shield" })
        end
      end
    end
    if unit:slot_open("helmet") then
      if unit:equipped("weapon") and unit:holds("weapon", "ranged") and math.random(0, 3) == 0 then
        unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "hat_bycocket" })
      else
        local roll3 = math.random(0, 12)
        if roll3 <= 2 then
        elseif roll3 == 3 then
          unit:equip("helmet", { look = math.random(0, 3), beatitude = 0, status = 2, item = "hat_hood" })
        elseif roll3 == 4 then
          unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "hat_phrygian" })
        elseif roll3 == 5 then
          unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "hat_wizard" })
        elseif roll3 == 6 or roll3 == 7 then
          unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "leather_helm" })
        elseif roll3 == 8 or roll3 == 9 then
          unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "iron_helm" })
        elseif roll3 >= 10 and roll3 <= 12 then
          local roll4 = math.random(0, 4)
          if roll4 == 0 then
            unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "hat_bandana" })
          elseif roll4 == 1 then
            unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = math.random(2, 4), item = "helm_mining" })
          elseif roll4 == 2 then
            unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "hat_hood_assassin" })
          elseif roll4 == 3 then
            unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "hat_hood_whispers" })
          elseif roll4 == 4 then
            if female and math.random(0, 1) == 0 then
              unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "hat_silken_bow" })
            else
              unit:equip("helmet", { look = unit:random_look(), beatitude = 0, status = 2, item = "hat_plumed_cap" })
            end
          end
        end
      end
    end
    if unit:slot_open("cloak") then
      local roll5 = math.random(0, 9)
      if roll5 >= 6 and roll5 <= 8 then
        unit:equip("cloak", { look = unit:random_look(), beatitude = 0, status = 2, item = "cloak" })
      elseif roll5 == 9 then
        unit:equip("cloak", { look = unit:random_look(), beatitude = 0, status = 2, item = "cloak_magicreflection" })
      end
    end
    if unit:slot_open("breastplate") then
      local roll6 = math.random(0, 9)
      if roll6 >= 5 and roll6 <= 7 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = 0, status = 2, item = "leather_breastpiece" })
      elseif roll6 == 8 or roll6 == 9 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = 0, status = 2, item = "iron_breastpiece" })
      end
    end
    if unit:slot_open("gloves") then
      local roll7 = math.random(0, 9)
      if roll7 >= 5 and roll7 <= 7 then
        unit:equip("gloves", { look = unit:random_look(), beatitude = 0, status = 2, item = "gloves" })
      elseif roll7 == 8 or roll7 == 9 then
        unit:equip("gloves", { look = unit:random_look(), beatitude = 0, status = 2, item = "gauntlets" })
      end
    end
    if unit:slot_open("boots") then
      local roll8 = math.random(0, 9)
      if roll8 >= 5 and roll8 <= 7 then
        unit:equip("boots", { look = unit:random_look(), beatitude = 0, status = 2, item = "leather_boots" })
      elseif roll8 == 8 or roll8 == 9 then
        unit:equip("boots", { look = unit:random_look(), beatitude = 0, status = 2, item = "iron_boots" })
      end
    end
    if unit:slot_open("mask") then
      if not (unit:equipped("weapon") and unit:holds("weapon", "ranged")) then
        local roll9 = math.random(0, 19)
        if roll9 == 0 then
          if e.floor >= 15 then
            unit:equip("mask", { look = unit:random_look(), beatitude = 0, status = 2, item = "mask_crystal_visor" })
          else
            unit:equip("mask", { look = unit:random_look(), beatitude = 0, status = 2, item = "mask_steel_visor" })
          end
        elseif roll9 == 1 then
          unit:equip("mask", { look = unit:random_look(), beatitude = 0, status = 2, item = "mask_eyepatch" })
        end
      end
    end
  end
end, 100)
