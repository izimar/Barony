-- A crystal golem sometimes slams the ground instead of swinging: more often when crowded or hurt.
on("monster_attack", { monster = "crystalgolem" }, function(e)
  local unit = e.unit
  if e.attack or unit.cooldown > 0 then return end

  local crowd = unit:enemies_within(2)
  local slam = crowd > 1 and math.random(0, 19) < math.min(crowd, 4) * 2
  if not slam then
    local health = unit.hp / unit.max_hp
    local chance = health > 0.8 and 2 or health > 0.6 and 3 or health > 0.4 and 4
      or health > 0.2 and 5 or 0 -- in 20; stock never slams this close to death
    slam = math.random(0, 19) < chance
  end

  if slam then
    e.attack = "slam"
    unit:set_cooldown(150)
  end
end, 100) -- after content handlers, which can set e.attack first
