-- A shadow now and then slips unseen onto its target, or casts one of the spells it can mimic.

-- in the order of their spell numbers, which the pick has always followed
local mimicked = {
  "spellbook_forcebolt", "spellbook_magicmissile", "spellbook_cold", "spellbook_fireball",
  "spellbook_lightning", "spellbook_sleep", "spellbook_confuse", "spellbook_slow",
  "spellbook_stoneblood", "spellbook_bleed", "spellbook_acid_spray",
}

on("monster_think", { monster = "shadow" }, function(e)
  local unit, target = e.unit, e.target
  if unit.cooldown > 0 or not target then return end
  -- less often against other monsters
  if math.random(0, target.monster ~= "" and 69 or 19) >= 10 then return end

  if math.random(0, 3) == 0 then
    unit:set_cooldown(500)
    unit:perform("magic_windup3") -- the engine carries out the mimicry
    return
  end
  local books = {}
  for _, book in ipairs(mimicked) do
    if unit:has_item(book) then books[#books + 1] = book end
  end
  if #books == 0 then
    unit:set_cooldown(250)
    return
  end
  local book = books[math.random(1, #books)]
  unit:act(function(act)
    if not act:hold(book, true) then return end
    act:attack_now()
    act:wait_for_attack()
    unit:set_cooldown(250)
    act:wait_for_attack() -- the spell has been cast
    act:skip_attack()
  end)
end, 100) -- after content handlers, so content can act first

-- the rest after a blink starts with the next attack
on("monster_attack", { monster = "shadow" }, function(e)
  if e.unit.cooldown == 0 and e.unit:in_stance("teleport") then e.unit:set_cooldown(300) end
end, 100)
