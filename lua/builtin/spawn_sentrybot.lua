-- What a sentrybot carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "sentrybot" }, function(e)
  local unit = e.unit
  local sprite = e.traits.sprite
  if not unit:equipped("weapon") and sprite == 872 then
    unit:equip("weapon", { look = "undroppable", beatitude = 0, status = 4, item = "crossbow" })
  elseif not unit:equipped("weapon") and sprite == 885 then
    if unit:stat("lvl") >= 15 then
      unit:equip("weapon", { look = "undroppable", beatitude = 0, status = 4, item = "spellbook_magicmissile" })
    else
      unit:equip("weapon", { look = "undroppable", beatitude = 0, status = 4, item = "spellbook_forcebolt" })
    end
  end
end, 100)
