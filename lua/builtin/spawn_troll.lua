-- What a troll carries, beyond what the map gives it: rolled after its numbers are set.
on("monster_spawn", { monster = "troll" }, function(e)
  local unit = e.unit
  local roll1 = e.default_items
  if roll1 >= 1 and roll1 <= 6 then
    if math.random(0, 19) == 0 then
      unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = "mask_mouth_rose" })
    end
    if math.random(0, 2) == 0 then
      local i = math.random(1, 3)
      for c = 0, i - 1 do
        local cat = ({ "weapon", "armor", "amulet", "potion", "scroll", "magicstaff", "ring", "spellbook", "gem", "thrown", "tool", "food", "book" })[math.random(0, 12) + 1]
        unit:give({ look = unit:random_look(), beatitude = math.random(-1, 1), status = math.random(1, 4), item = unit:level_item(cat, 0, (e.floor + 10)) })
      end
    end
  end
end, 100)
