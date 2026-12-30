-- What a bugbear carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "bugbear" }, function(e)
  local unit = e.unit
  local noFollowers = e.traits.noFollowers ~= 0
  local roll1 = e.default_items
  local hasAlly = false
  if not unit:has_leader() and not noFollowers and math.random(0, 4) == 0 then
    if unit:summon_follower("bugbear", true) then
      hasAlly = true
    end
  end
  if unit:slot_open("weapon") then
    if unit:has_leader() then
      if unit:leader() then
        if unit:leader():has_ranged_weapon() or math.random(0, 1) == 0 then
          if math.random(0, 1) == 0 then
            unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(3, 4), item = "steel_sword" })
          else
            unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(3, 4), item = "steel_axe" })
          end
        else
          unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "heavy_crossbow" })
        end
      end
    elseif math.random(0, 3) == 0 and not hasAlly then
      unit:equip("weapon", { look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(2, 3), item = "heavy_crossbow" })
    elseif math.random(0, 1) == 0 then
      unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(3, 4), item = "steel_sword" })
    else
      unit:equip("weapon", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(3, 4), item = "steel_axe" })
    end
  end
  if unit:slot_open("offhand") then
    if unit:has_leader() then
      if unit:leader() then
        if not unit:leader():has_ranged_weapon() and math.random(0, 3) == 0 then
          unit:equip("offhand", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(3, 4), item = "steel_shield" })
        end
      end
    elseif hasAlly and math.random(0, 3) == 0 or not hasAlly and math.random(0, 2) > 0 then
      unit:equip("offhand", { look = "undroppable", beatitude = math.random(-1, 1), status = math.random(3, 4), item = "steel_shield" })
    end
  end
end, 100)
