-- Run in the FA2sp Lua console on a disposable 200 x 200 TEMPERATE YR map.
-- This exercises the actual x86 hooks. The in-process unit test DLL cannot load
-- the editor DLL at the same time. Never run it on a map containing user work.
assert(map_path():lower():match("mapobjectstoretest%.yrm$"), "Use a copy named MapObjectStoreTest.yrm")
assert(get_string("Map", "Size") == "0,0,200,200" and get_string("Map", "Theater") == "TEMPERATE")
local sections = {"Units", "Infantry", "Aircraft", "Structures", "Terrain", "Waypoints", "CellTags"}
local function expectEmpty()
    for _, name in ipairs(sections) do
        assert(#get_keys(name) == 0, "Expected an empty " .. name .. " section")
    end
end
expectEmpty()

local function exercise()
    local house = "Americans"
    for i = 0, 2 do
        local x = 150 + 10 * i
        place_unit(house, "MTNK", x, 146)
        place_aircraft(house, "ORCA", x, 147)
        place_infantry(house, "E1", x, 148)
        place_building(house, "GAPOWR", x, 152, true)
        place_terrain(x, 156, "TREE09")
        place_celltag(x, 157, "TestTag" .. i)
        assert(place_waypoint(x, 158, 10+i) == 10+i)
        assert(get_cell(x, 146).unit == i and get_cell(x, 147).aircraft == i)
        assert(get_cell(x, 152).building == i and get_infantry(i).x == x)
        assert(get_cell(x, 156).terrain == i and get_cell(x, 157).cell_tag == i)
        assert(get_cell(x, 158).waypoint == i and get_waypoint(i) == 10+i)
    end
    remove_unit(0)
    remove_aircraft(0)
    remove_infantry(0)
    remove_building(0)
    remove_terrain(150, 156)
    remove_celltag(150, 157)
    remove_waypoint_at(150, 158)
    assert(get_unit(0).x == 160 and get_cell(160, 146).unit == 0)
    assert(get_aircraft(0).x == 160 and get_cell(160, 147).aircraft == 0)
    assert(get_infantry(0).x == 160 and get_infantry(1).x == 170)
    assert(get_building(0).x == 160 and get_cell(160, 152).building == 0)
    assert(get_cell(160, 156).terrain == 0 and get_cell(160, 157).cell_tag == 0)
    assert(get_waypoint(0) == 11 and get_cell(160, 158).waypoint == 0)
    for _, name in ipairs(sections) do
        assert(#get_keys(name) == 2, name)
    end
    assert(get_free_key("Units") == "0" and get_ordered_values("Units")[1])
    local line = house .. ",MTNK,135,161,146,96,Guard,None,0,-1,0,-1,0,1,EXTRA"
    write_string("Units", "1", line)
    write_string("Waypoints", "11", "158161")
    assert(get_unit(0).x == 161 and get_unit(0).health == "135")
    assert(get_cell(160, 146).unit == -1 and get_cell(161, 146).unit == 0)
    assert(get_cell(160, 158).waypoint == -1 and get_cell(161, 158).waypoint == 0)
    write_string("CellTags", "157160", "OtherTag")
    remove_celltags("OtherTag")
    assert(get_cell(160, 157).cell_tag == -1)
    delete_key("Aircraft", "1")
    delete_section("Infantry")
    assert(aircraft_count() == 1 and get_aircraft(0).x == 170 and infantry_count() == 0)
    place_unit(house, "MTNK", 180, 146)
    assert(unit_count() == 3 and get_unit(1).x == 161 and get_string("Units", "1") == line)
    local a = get_aircraft(0)
    a:remove()
    assert(aircraft_count() == 0)
    a:place()
    assert(aircraft_count() == 1)
    redraw_window()
end

save_undo_objects()
local ok, message = pcall(exercise)
do_undo()
assert(ok, message)
expectEmpty()
print("MapObjectStore smoke test passed")
