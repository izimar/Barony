-- What a gremlin carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "gremlin" }, function(e)
  local unit = e.unit
  local variant = 0
  if unit:attribute("monster_g_type") == "" then
    local roll1 = math.random(0, 2)
    if roll1 == 0 then
      unit:set_attribute("monster_g_type", "sapper")
      variant = 1
      if e.default_items >= 1 then
        unit:give({ look = unit:random_look(), count = math.random(2, 3), beatitude = 0, status = 3, item = "grease_ball", droppable = math.random(0, 4) == 0 })
      end
      if e.default_items >= 2 then
        if math.random(0, 3) == 0 then
          unit:give({ look = unit:random_look(), count = math.random(1, 2), beatitude = 0, status = 3, item = "potion_firestorm", droppable = math.random(0, 4) == 0 })
        end
        unit:give({ look = unit:random_look(), count = math.random(1, 2), beatitude = -2, status = 3, item = "potion_sickness", droppable = math.random(0, 4) == 0 })
      end
    elseif roll1 == 1 then
      unit:set_attribute("monster_g_type", "skirmisher")
      variant = 2
      if e.default_items >= 1 then
        unit:give({ look = unit:random_look(), count = math.random(2, 3), beatitude = 0, status = 3, item = "bolas", droppable = math.random(0, 4) == 0 })
      end
      if e.default_items >= 2 then
        unit:give({ look = unit:random_look(), count = math.random(2, 3), beatitude = 0, status = 3, item = "grease_ball", droppable = math.random(0, 4) == 0 })
      end
    elseif roll1 == 2 then
      unit:set_attribute("monster_g_type", "berserker")
      variant = 3
    end
  end
  if unit:slot_open("weapon") then
    if variant == 2 then
      if math.random(0, 1) ~= 0 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_sword" })
      else
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_axe" })
      end
    elseif variant == 1 then
      if math.random(0, 4) == 0 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_flail" })
      else
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_mace" })
      end
    elseif variant == 3 then
      if math.random(0, 1) ~= 0 then
        unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "steel_axe" })
      end
    end
  end
  if unit:slot_open("offhand") then
    if variant == 1 then
      if math.random(0, 1) ~= 0 then
      elseif math.random(0, 1) ~= 0 then
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "iron_shield" })
      else
        unit:equip("offhand", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "wooden_shield" })
      end
    end
  end
  if unit:slot_open("helmet") then
    if variant == 2 then
      unit:equip("helmet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "hat_hood" })
    end
  end
  if unit:slot_open("boots") then
    if variant == 2 then
      if math.random(0, 1) ~= 0 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "leather_boots" })
      end
    elseif variant == 1 then
      if math.random(0, 1) ~= 0 then
        unit:equip("boots", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "leather_boots" })
      end
    end
  end
  if unit:slot_open("gloves") then
    if variant == 2 then
      if math.random(0, 1) ~= 0 then
        unit:equip("gloves", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "gloves" })
      end
    elseif variant == 1 then
      if math.random(0, 1) ~= 0 then
        unit:equip("gloves", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "gloves" })
      end
    elseif variant == 3 then
      if not unit:equipped("weapon") then
        if math.random(0, 1) ~= 0 then
          unit:equip("gloves", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "iron_knuckles" })
        elseif math.random(0, 2) > 0 then
          unit:equip("gloves", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "brass_knuckles" })
        else
          unit:equip("gloves", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "spiked_gauntlets" })
        end
      end
    end
  end
  if unit:slot_open("cloak") then
    if variant == 2 then
      if math.random(0, 1) ~= 0 then
        unit:equip("cloak", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "cloak" })
      end
    end
  end
  if unit:slot_open("breastplate") then
    if variant == 3 then
      if math.random(0, 1) ~= 0 then
        unit:equip("breastplate", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "tunic" })
      end
    end
  end
  if unit:slot_open("amulet") then
    if variant == 1 then
      if math.random(0, 9) == 0 then
        unit:equip("amulet", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "amulet_burningresist" })
        unit:set_droppable("amulet", math.random(0, 4) == 0)
      else
        unit:equip("amulet", { look = unit:random_look(), beatitude = -1, status = math.random(2, 3), item = "amulet_burningresist" })
        unit:set_droppable("amulet", math.random(0, 9) == 0)
      end
    end
  end
end, 100)
