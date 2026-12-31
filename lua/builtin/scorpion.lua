-- A scorpion's sting can paralyze, through armor now and then.

on("monster_strike", { monster = "scorpion" }, function(e)
  local target = e.target
  target:afflict("paralyzed", math.max(50, 150 - target:stat("con_total") * 5))
  target:tell(684)
  target:tell(685)
end, 100) -- after content handlers
