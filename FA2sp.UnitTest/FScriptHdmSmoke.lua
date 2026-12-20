-- Run on a fresh, disposable 80 x 80 YR temperate map for each case.
-- In Lua: assert(loadfile("FScriptHdmSmoke.lua"))("water")
-- Run the corresponding original [FA2SPHE] file, then repeat the Lua call.
-- See doc/FScript.md for the other case names and inputs.
local test = ...
local gate = "FA2sp.FScriptHdmSmoke"
assert(map_path():lower():match("fscripttest%.yrm$"), "Use a disposable FScriptTest.yrm")
assert(theater():upper() == "TEMPERATE" and get_string("Map", "Size") == "0,0,80,80")
local function find_tile(matches)
    for id = 1, tile_count() - 1 do
        local block = get_tile_block(id, 0)
        if block.valid and matches(block) then return block end
    end
    error("Expected original YR temperate tiles")
end
local ramp = find_tile(function(t) return t.ramp_type > 0 end)
local cliff = find_tile(function(t) return t.tile_set == 10 end)
local land = find_tile(function(t)
    return t.ramp_type == 0 and t.land_type == "clear" and t.tile_set > 1 and t.tile_set ~= 10
end)
local ore = {27, 102, 127, 147}
local limits = {39, 122, 147, 167}
local function building(owner, id, x, repair)
    return owner .. "," .. id .. ",256," .. x .. ",81,0,None,0,0,1,0,0,None,None,None," .. repair .. ",0"
end

local checks = {}
function checks.water()
    local cells = get_cells()
    assert(#cells == 12720)
    for _, c in ipairs(cells) do
        assert(c.tile >= 322 and c.tile <= 326 and c.height == 0, c.x .. "," .. c.y)
    end
end
function checks.slope()
    assert(get_cell(76, 76).overlay >= 255)
    assert(get_cell(75, 75).overlay == 102 and get_cell(76, 77).overlay == 12)
end
function checks.rectangle()
    assert(get_cell(75, 75).tile == 0 and get_cell(69, 69).tile == land.tile_index)
    assert(get_cell(76, 76).tile == ramp.tile_index and get_cell(77, 77).tile == 322)
end
function checks.repair()
    assert(get_string("Structures", "0") == building("Americans", "GAPOWR", 79, 0))
    assert(get_string("Structures", "1") == building("Russians", "NAPOWR", 85, 1))
end
function checks.ore()
    local changed = 0
    for i, first in ipairs(ore) do
        for x = 88, 93 do
            local value = get_cell(x, 70 + i).overlay
            assert(value >= first and value < limits[i])
            if value ~= first then changed = changed + 1 end
        end
    end
    assert(changed > 0 and get_cell(76, 77).overlay == 12)
end
function checks.cliffs()
    assert(get_cell(78, 78):is_hidden() and not get_cell(74, 75):is_hidden())
    assert(not get_cell(77, 77):is_hidden())
end
function checks.basic()
    assert(get_cell(78, 78):is_hidden() and get_cell(77, 77):is_hidden())
    assert(not get_cell(74, 75):is_hidden())
end
function checks.default()
    checks.basic()
    assert(get_cell(75, 75):is_hidden())
end
function checks.objects()
    local count = 0
    for _, c in ipairs(get_cells()) do
        local occupied = c.infantry_1 >= 0 or c.infantry_2 >= 0 or c.infantry_3 >= 0
            or c.unit >= 0 or c.aircraft >= 0 or c.building >= 0
        assert(occupied == c:is_hidden(), c.x .. "," .. c.y)
        if occupied then count = count + 1 end
    end
    assert(count >= 8)
end

assert(checks[test], "Choose one case from doc/FScript.md")
local previous = get_string(gate, "Case", "")
if previous ~= "" then
    assert(test == previous, "Reopen the blank map before starting another case")
    checks[test]()
    print("HDM FScript passed", test)
    return
end

for _, section in ipairs({"Units", "Infantry", "Aircraft", "Structures", "GAPOWR", "NAPOWR"}) do
    assert(#get_keys(section) == 0, "Expected an empty test map: " .. section)
end
write_string("General", "RepairStep", "50")
write_string("GAPOWR", "Strength", "1")
write_string("NAPOWR", "Strength", "1800")
write_string("Structures", "0", building("Americans", "GAPOWR", 79, 1))
write_string("Structures", "1", building("Russians", "NAPOWR", 85, 1))
write_string("Units", "0", "Americans,MTNK,256,73,81,0,Guard,None,0,-1,0,-1,0,0")
write_string("Infantry", "0", "Americans,E1,256,75,81,4,Guard,0,None,0,-1,0,0,0")
write_string("Aircraft", "0", "Americans,ORCA,256,77,81,0,Guard,None,0,-1,0,0")
place_tile(75, 75, land, 2, 0)
place_tile(69, 69, land, 2, 0)
place_tile(76, 76, ramp, 1, 0)
place_tile(77, 77, get_tile_block(322, 0), 0, 0)
place_tile(78, 78, cliff, 0, 0)
place_tile(74, 75, get_tile_block(0, 0), 2, 0)
place_tile(76, 77, ramp, 1, 0)
place_overlay(76, 76, 102, 4)
place_overlay(75, 75, 102, 4)
place_overlay(76, 77, 12, 0)
for i, first in ipairs(ore) do
    for x = 88, 93 do place_overlay(x, 70 + i, first, 5) end
end
assert(get_cell(76, 76).overlay == 102 and get_cell(76, 77).overlay == 12)
assert(get_cell(75, 75).tile == land.tile_index and not get_cell(78, 78):is_hidden())
assert(get_cell(73, 81).unit >= 0 and get_cell(79, 81).building >= 0)
assert(get_cell(75, 81).infantry_1 >= 0 and get_cell(77, 81).aircraft >= 0)
write_string(gate, "Case", test)
print("Ready for HDM FScript", test)
