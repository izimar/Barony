-- A gremlin throws potions and whatever else it carries. A berserker works itself into a frenzy
-- instead.

on("monster_think", { monster = "gremlin" }, function(e)
  local unit, target, distance = e.unit, e.target, e.distance
  if unit.cooldown > 0 or unit:holds("weapon", "SPELLBOOK") then return end

  if unit:attribute("monster_g_type") == "berserker" then
    local one_in = (unit:has_effect("slow") or unit.hp <= unit.max_hp // 2) and 3 or 10
    if math.random(0, one_in - 1) == 0 and not unit:has_effect("fast") and distance >= 2 then
      unit:perform("frenzy") -- the engine casts it with the next attack
    end
    return
  end

  if distance >= 5 then return end
  if math.random(0, (math.floor(distance) <= 3) and 4 or 9) ~= 0 then return end
  local greased = target and target:has_effect("magic_grease")

  unit:act(function(act)
    local took = false
    if distance > 1.5 or greased then
      -- a greased target gets the first potion, which is what it dreads
      took = act:hold(greased and "potion" or "random_potion")
    end
    if not took or math.random(0, 3) == 0 then
      took = act:hold("random_thrown")
    end
    if not took then return end
    act:pose("special_throw")
    act:wait_for_attack()
    unit:set_cooldown(500)
    act:wait_for_attack()
    act:skip_attack()
  end)
end, 100) -- after content handlers, so content can act first

-- The attack after a spell is readied casts it; the one after that only ends the stance.
on("monster_attack", { monster = "gremlin" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 then return end
  if unit:in_stance("frenzy") then
    unit:act(function(act)
      act:pose("frenzy")
      unit:set_cooldown(550)
      act:wait_for_attack()
      act:skip_attack()
    end)
    return
  end
end, 100)
