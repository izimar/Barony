-- A hurt kobold that fights at range, or with nothing in hand, may cast from a spellbook.
on("monster_attack", { monster = "kobold" }, function(e)
  local unit = e.unit
  if unit.cooldown > 0 or (e.armed and not e.ranged) then return end

  local near, far -- chances in 20, within 2.5 and within 6.25 tiles
  if unit.hp < unit.max_hp // 2 then near, far = 10, 5
  elseif unit.hp < unit.max_hp * 0.8 then near, far = 5, 2
  else return end

  local roll = math.random(0, 19)
  if not ((e.distance < 2.5 and roll < near) or (e.distance < 6.25 and roll < far)) then return end

  unit:act(function(act)
    if not act:hold("spellbook") then return end
    unit:set_cooldown(250)
    act:wait_for_attack() -- cast; the weapon comes back before the next one
  end)
end, 100) -- after content handlers, so content can act first
