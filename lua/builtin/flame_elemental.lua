-- Now and then an attack is a spell instead.

on("monster_attack", { monster = "flame_elemental" }, function(e)
  if e.unit.cooldown == 0 and math.random(0, 9) == 0 then
    e.unit:set_cooldown(250) -- the engine casts while this is fresh
  end
end, 100) -- after content handlers, so content can act first
