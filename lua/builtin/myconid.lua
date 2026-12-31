-- A myconid throws what it carries at a distance. A discanter readies spores instead, which the
-- engine casts with its next attack.

on("monster_think", { monster = "myconid" }, function(e)
  local unit, distance = e.unit, e.distance
  if unit.cooldown > 0 or unit:holds("weapon", "SPELLBOOK") then return end

  if unit:attribute("monster_m_type") == "discanter" then
    if math.random(0, 2) ~= 0 then return end
    if (distance >= 2 and math.random(0, 2) == 0) or distance > 5 then
      unit:perform("spores_far")
    elseif not (distance <= 2 and unit:has_effect("spores")) then -- already sporing up close
      unit:perform("spores_near")
    end
    return
  end

  if distance <= 1.5 or math.random(0, 2) ~= 0 then return end
  unit:act(function(act)
    if not act:hold("thrown") then return end
    act:pose("special_throw")
    act:wait_for_attack()
    unit:set_cooldown(500)
    act:wait_for_attack()
    act:skip_attack()
  end)
end, 100) -- after content handlers, so content can act first

-- The attack after a spell is readied casts it; the one after that only ends the stance.
local recovery = { spores_near = 300, spores_far = 550 }
on("monster_attack", { monster = "myconid" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 then return end
  for stance, ticks in pairs(recovery) do
    if unit:in_stance(stance) then
      unit:act(function(act)
        act:pose(stance)
        unit:set_cooldown(ticks)
        act:wait_for_attack()
        act:skip_attack()
      end)
      return
    end
  end
end, 100)
