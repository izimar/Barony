-- A scarab's bite weakens, far more if it carries the greater curse.

on("monster_strike", { monster = "scarab" }, function(e)
  local unit, target = e.unit, e.target
  local greater = unit:attribute("SCARAB_GREATER_CURSE") ~= ""
  local strength, seconds = greater and 5 or 2, greater and 30 or 15
  if target:strengthen("weakness", strength, target:effect_ticks("weakness") + seconds * 50, unit) then
    target:tell(greater and 6964 or 6963)
    target:sparkle(2367)
  end
end, 100) -- after content handlers
