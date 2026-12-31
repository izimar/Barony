-- What a gnome carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "gnome" }, function(e)
  local unit = e.unit
  local gnomeVariant = e.traits.gnomeVariant
  local secondKind = e.traits.secondKind ~= 0
  if gnomeVariant == 0 then
    local roll1 = e.default_items
    local at1
    if roll1 >= 3 and roll1 <= 6 then at1 = 1
    elseif roll1 == 2 then at1 = 2
    elseif roll1 == 1 then at1 = 3
    else at1 = 4
    end
    if at1 and at1 <= 1 then
      if math.random(0, 49) == 0 then
        if math.random(0, 1) == 0 then
          unit:give({ look = ((2 * (100 - 1)) // 4), beatitude = 0, status = 2, item = "enchanted_feather" })
        else
          unit:give({ look = unit:book_look("Winny's Report"), beatitude = 0, status = 4, item = "readable_book" })
        end
      end
    end
    if at1 and at1 <= 2 then
      if math.random(0, 9) == 0 then
        if math.random(0, 4) == 0 then
          unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "mask_pipe" })
        elseif math.random(0, 1) == 0 then
          if secondKind then
            unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "bandit_breastpiece" })
          else
            local roll2 = math.random(0, 2)
            if roll2 == 0 then
              unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "hat_felt" })
            elseif roll2 == 1 then
              unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "loafers" })
            elseif roll2 == 2 then
              unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "tunic_blouse" })
            end
          end
        else
          local i = math.random(1, 4)
          for c = 0, i - 1 do
            unit:give({ look = unit:random_look(), beatitude = 0, status = math.random(1, 4), item = unit:item_after("gem_garnet", math.random(0, 14)) })
          end
        end
      end
    end
    if at1 and at1 <= 3 then
      if math.random(0, 2) == 0 then
        unit:give({ look = unit:random_look(), beatitude = 0, status = 4, item = "food_fish" })
      end
      at1 = nil
    end
  else
    local roll3 = e.default_items
    local at3
    if roll3 >= 3 and roll3 <= 6 then at3 = 1
    elseif roll3 == 2 then at3 = 2
    elseif roll3 == 1 then at3 = 3
    else at3 = 4
    end
    if at3 and at3 <= 1 then
      if math.random(0, 99) == 0 then
        unit:give({ look = ((2 * (100 - 1)) // 4), beatitude = 0, status = 2, item = "enchanted_feather" })
      elseif math.random(0, 3) > 0 and gnomeVariant == 1 or math.random(0, 1) == 0 and gnomeVariant == 2 then
        if math.random(0, 1) == 0 then
          unit:give({ look = unit:random_look(), beatitude = -1, status = 1, item = "tool_beartrap", droppable = false })
        else
          unit:give({ look = unit:random_look(), beatitude = -1, status = 4, item = unit:item_after("tool_fire_bomb", math.random(0, 2)), droppable = false })
        end
      end
    end
    if at3 and at3 <= 2 then
      if math.random(0, 19) == 0 then
        if math.random(0, 1) == 0 then
          unit:give({ look = unit:random_look(), beatitude = 0, status = math.random(1, 4), item = "gem_glass" })
        else
          unit:give({ look = unit:random_look(), beatitude = 0, status = math.random(1, 4), item = unit:item_after("gem_garnet", math.random(0, 14)) })
        end
      end
    end
    if at3 and at3 <= 3 then
      if math.random(0, 9) == 0 then
        if math.random(0, 3) == 0 then
          unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(3, 4), item = "food_creampie" })
        else
          unit:give({ look = unit:random_look(), beatitude = 0, status = 4, item = "tool_lockpick" })
        end
      end
      at3 = nil
    end
  end
  if unit:slot_open("weapon") then
    if gnomeVariant == 0 then
      local roll4 = math.random(0, 9)
      if roll4 <= 4 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 4, item = "tool_pickaxe" })
      elseif roll4 >= 5 and roll4 <= 9 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 4, item = "magicstaff_lightning" })
      end
    elseif gnomeVariant == 1 then
      if math.random(0, 1) == 0 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "shortbow" })
      else
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "crossbow" })
      end
    elseif gnomeVariant == 2 then
      if math.random(0, 1) == 0 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "steel_sword" })
      else
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "steel_mace" })
      end
    end
  end
  if unit:slot_open("offhand") then
    if gnomeVariant == 0 then
      local roll5 = math.random(0, 9)
      if roll5 == 0 or roll5 == 1 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 4, item = "tool_lantern" })
      elseif roll5 >= 7 and roll5 <= 9 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "wooden_shield" })
      end
    elseif gnomeVariant == 1 then
      if unit:equipped("weapon") and unit:holds("weapon", "ranged") then
        unit:give_quiver()
        if unit:equipped("offhand") then
          unit:set_droppable("offhand", math.random(0, 1) == 0)
        end
      else
      end
    end
  end
  if unit:slot_open("cloak") then
    local roll6 = math.random(0, 9)
    if roll6 >= 6 and roll6 <= 9 then
      unit:equip("cloak", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "cloak" })
      if gnomeVariant == 2 or gnomeVariant == 1 then
        unit:set_droppable("cloak", math.random(0, 3) == 0)
      end
    end
  end
  if unit:slot_open("boots") then
    if gnomeVariant == 2 then
      unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "suede_boots" })
      unit:set_droppable("boots", math.random(0, 7) == 0)
    end
  end
  if unit:slot_open("gloves") then
    if gnomeVariant == 1 then
      unit:equip("gloves", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "suede_gloves" })
      unit:set_droppable("gloves", math.random(0, 7) == 0)
    end
  end
  if unit:slot_open("helmet") then
    if gnomeVariant == 1 then
      if unit:has_leader() then
        unit:equip("helmet", { look = 0, beatitude = math.random(-1, 1), status = math.random(2, 3), item = "hat_hood_whispers" })
        unit:set_droppable("helmet", math.random(0, 1) == 0)
      else
        unit:equip("helmet", { look = 0, beatitude = math.random(-1, 1), status = math.random(2, 3), item = "hat_bycocket" })
        unit:set_droppable("helmet", math.random(0, 1) == 0)
      end
    elseif gnomeVariant == 2 then
      if math.random(0, 3) == 0 then
        unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "hat_bandana" })
        unit:set_droppable("helmet", math.random(0, 1) == 0)
      elseif math.random(0, 1) == 0 then
        unit:equip("helmet", { look = 2, beatitude = math.random(-1, 1), status = math.random(2, 3), item = "hat_hood" })
        unit:set_droppable("helmet", math.random(0, 7) == 0)
      else
        unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "hat_hood_assassin" })
        unit:set_droppable("helmet", math.random(0, 1) == 0)
      end
    end
  end
  if unit:slot_open("mask") then
    if gnomeVariant == 1 then
      local roll7 = math.random(0, 9)
      if roll7 == 0 then
        unit:equip("mask", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "mask_pipe" })
      elseif roll7 == 1 or roll7 == 2 then
        unit:equip("mask", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "tool_glasses" })
      elseif roll7 >= 3 and roll7 <= 5 then
        unit:equip("mask", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "mask_eyepatch" })
      elseif roll7 >= 6 and roll7 <= 9 then
        unit:equip("mask", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "mask_bandit" })
        unit:set_droppable("mask", math.random(0, 7) == 0)
      end
    elseif gnomeVariant == 2 then
      local roll8 = math.random(0, 9)
      if roll8 == 0 then
        unit:equip("mask", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "mask_pipe" })
      elseif roll8 >= 1 and roll8 <= 3 then
        unit:equip("mask", { look = unit:random_look(), beatitude = 0, status = 3, item = "mask_mouthknife" })
      elseif roll8 >= 4 and roll8 <= 9 then
        unit:equip("mask", { look = unit:random_look(), beatitude = math.random(-1, 1), status = 3, item = "mask_bandit" })
        unit:set_droppable("mask", math.random(0, 7) == 0)
      end
    end
  end
end, 100)
