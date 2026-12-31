-- A slime now and then spits when close.

local function choose(e)
  local unit = e.unit
  if unit.cooldown > 0 or e.distance >= 3 or not e.target then return end
  local needed = 2
  if unit.hp <= unit.max_hp * 0.8 then needed = needed + 2 end
  if unit.hp <= unit.max_hp * 0.4 then needed = needed + 3 end
  if e.distance < 1.5 then needed = needed + 5 end
  if math.random(0, 39) < needed then
    unit:perform("slime_spray") -- the engine carries it out
  end
end
on("monster_think", { monster = "slime" }, choose, 100) -- after content handlers
on("monster_recover", { monster = "slime" }, choose, 100) -- and late in a swing
