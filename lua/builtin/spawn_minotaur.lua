-- What a minotaur carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "minotaur" }, function(e)
  local unit = e.unit
  local gemtype = "gem_ruby"
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    local roll2 = math.random(0, 3)
    if roll2 == 0 then
      gemtype = "gem_ruby"
    elseif roll2 == 1 then
      gemtype = "gem_emerald"
    elseif roll2 == 2 then
      gemtype = "gem_sapphire"
    elseif roll2 == 3 then
      gemtype = "gem_diamond"
    end
    unit:give({ look = unit:random_look(), beatitude = 0, status = 4, item = gemtype, identified = true })
  end
end, 100)
