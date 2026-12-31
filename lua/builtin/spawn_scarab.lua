-- What a scarab carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "scarab" }, function(e)
  local unit = e.unit
  local playerCount = e.traits.playerCount
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    if math.random(0, 1) ~= 0 or playerCount > 1 then
      if math.random(0, 2) > 0 then
        unit:give({ look = unit:random_look(), beatitude = 0, status = math.random(1, 4), item = "food_tomalley" })
      else
        local gem = "gem_glass"
        local roll2 = math.random(0, 6)
        if roll2 == 0 then
          gem = "gem_opal"
        elseif roll2 == 1 then
          gem = "gem_jade"
        elseif roll2 == 2 then
          gem = "gem_amethyst"
        elseif roll2 == 3 then
          gem = "gem_fluorite"
        elseif roll2 == 4 then
          gem = "gem_jetstone"
        elseif roll2 == 5 then
          gem = "gem_obsidian"
        else
          gem = "gem_glass"
        end
        unit:give({ look = unit:random_look(), beatitude = (math.random(0, 3) == 0 and 1 or 0), status = math.random(1, 2), item = gem })
      end
      if playerCount > 2 then
        unit:give({ look = unit:random_look(), count = math.random(1, 2), beatitude = 0, status = math.random(1, 4), item = "food_tomalley" })
      end
    end
  end
end, 100)
