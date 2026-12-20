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

local function exerciseLayers()
    -- The placement API fills the three available infantry positions.
    for _ = 1, 4 do place_infantry("Americans", "E1", 157, 153) end
    assert(infantry_count() == 3)
    local occupied = get_cell(157, 153)
    assert(occupied.infantry_1 == 0 and occupied.infantry_2 == 1 and occupied.infantry_3 == 2)
    -- Existing maps may contain several rows at one position.
    for i, owner in ipairs({"Americans", "Russians"}) do
        local key = tostring(i - 1)
        write_string("Units", key, owner .. ",MTNK,256,152,158,32,Guard,None,0,-1,0,-1,0,0")
        write_string("Aircraft", key, owner .. ",ORCA,256,162,148,32,Guard,None,0,-1,0,0")
        write_string("Structures", key, owner .. ",GAPILL,256,167,143,0,None,0,0,1,0,0,None,None,None,1,0")
    end
    for i = 0, 2 do
        local row = get_string("Infantry", tostring(i))
        write_string("Infantry", tostring(i + 3), (row:gsub("^Americans,", "Russians,")))
    end
    assert(unit_count() == 2 and aircraft_count() == 2 and building_count() == 2)
    assert(infantry_count() == 6)
    local c = get_cell(157, 153)
    assert(c.infantry_1 == 3 and c.infantry_2 == 4 and c.infantry_3 == 5)
    assert(get_cell(152, 158).unit == 1 and get_cell(162, 148).aircraft == 1)
    assert(get_cell(167, 143).building == 1)
    remove_unit(0)
    write_string("Units", "0", "Americans,APOC,256,152,158,32,Guard,None,0,-1,0,-1,0,0")
    assert(get_cell(152, 158).unit == 0 and get_unit(1).house == "Russians")
    assert(#get_keys("Units") == 2 and #get_keys("Infantry") == 6)
    redraw_window()
    remove_unit(0)
    remove_infantry(3)
    remove_aircraft(1)
    remove_building(1)
    assert(get_cell(152, 158).unit == 0 and get_unit(0).house == "Russians")
    assert(get_cell(157, 153).infantry_1 == 0 and infantry_count() == 5)
    assert(get_cell(162, 148).aircraft == 0 and get_cell(167, 143).building == 0)
    redraw_window()
end

local function exerciseLuaIdentity()
    for _, item in ipairs({
        {"Units", get_unit, "Americans,MTNK,256,152,158,32,Guard,None,0,-1,0,-1,0,0"},
        {"Aircraft", get_aircraft, "Americans,ORCA,256,162,148,32,Guard,None,0,-1,0,0"},
        {"Infantry", get_infantry, "Americans,E1,256,157,153,4,Guard,32,None,0,-1,0,0,0"},
        {"Structures", get_building, "Americans,GAPILL,256,167,143,0,None,0,0,1,0,0,None,None,None,1,0"},
    }) do
        local section, get, row = item[1], item[2], item[3]
        write_string(section, "0", row .. ",BOTTOM")
        write_string(section, "1", row .. ",TOP")
        local upper, stale = get(1), get(1)
        upper:remove()
        assert(#get_keys(section) == 1 and get_string(section, "0") == row .. ",BOTTOM", section)
        upper:place()
        -- Placing a removed infantryman falls back to the next free position.
        local placed = section == "Infantry" and row:gsub(",153,4,", ",153,2,") or row
        assert(get_string(section, "1") == placed .. ",TOP", section)
        stale:remove()
        assert(#get_keys(section) == 2, section)
        upper:remove()
        assert(#get_keys(section) == 1 and get_string(section, "0") == row .. ",BOTTOM", section)
    end
end

for _, check in ipairs({exercise, exerciseLayers, exerciseLuaIdentity}) do
    save_undo_objects()
    local ok, message = pcall(check)
    do_undo()
    assert(ok, message)
    expectEmpty()
end
print("MapObjectStore smoke test passed")
