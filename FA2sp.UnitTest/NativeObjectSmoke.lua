-- Run in the Lua console, run NativeObjectSmoke.fscript in Map Scripts,
-- then run this file again. Use a disposable copy after LogicObjectsSmoke.lua.
assert(map_path():lower():match("logicobjectstest%.yrm$"), "Use the disposable LogicObjectsTest.yrm")
local gate = "FA2sp.NativeObjectSmoke"
local stage = get_string(gate, "Stage", "new")
local cases = {
    {"Units",      get_unit,     remove_unit,     "MTNK",   "146,64,Guard,None,0,-1,0,-1,0,0"},
    {"Aircraft",   get_aircraft, remove_aircraft, "ORCA",   "147,64,Guard,None,0,-1,0,0"},
    {"Infantry",   get_infantry, remove_infantry, "E1",     "148,4,Guard,64,None,0,-1,0,0,0"},
    {"Structures", get_building, remove_building, "GAPOWR", "152,0,None,0,0,1,0,0,None,None,None,1,0"},
}
local function row(test, x, hp, extra)
    return string.format("Americans,%s,%d,%d,%s,%s", test[4], hp, x, test[5], extra)
end
local function upper(test)
    if test[1] == "Units" then
        -- The top tank follows the one our script edits underneath it.
        return "Americans,MTNK,251,160,146,32,Guard,None,0,-1,0,0,0,0,Top"
    end
    return row(test, 160, 251, "Top")
end
local function checkTop()
    assert(get_cell(160, 146).unit == 2 and get_cell(160, 147).aircraft == 2)
    assert(get_cell(160, 148).infantry_1 == 2 and get_cell(160, 152).building == 2)
end
if stage == "new" then
    assert(get_team("QA_T").name == "Scouts" and trigger_count() == 1 and tag_count() == 2)
    assert(#get_ai_triggers() == 1 and #get_keys(gate) == 0)
    for _, section in ipairs({"Terrain", "Waypoints", "CellTags"}) do
        assert(#get_keys(section) == 0, section)
    end
    for _, test in ipairs(cases) do assert(#get_keys(test[1]) == 0, test[1]) end
    for _, test in ipairs(cases) do
        local section = test[1]
        write_string(section, "0", row(test, 150, 256, "discard"))
        write_string(section, "49", row(test, 160, 256, "ModX,777"))
        write_string(section, "99", row(test, 170, 256, "ModY,333"))
        test[3](0)
        write_string(section, "149", upper(test))
        assert(test[2](0).x == 160 and test[2](1).x == 170, section)
    end
    checkTop()
    write_string(gate, "Stage", "14617")
    print("Run NativeObjectSmoke.fscript now")
    return
end
assert(stage == "finished", "Run NativeObjectSmoke.fscript before verifying")
for i, test in ipairs(cases) do
    local section, get = test[1], test[2]
    assert(get(0).x == 160 and get(0).health == tostring(134 + i), section)
    local second = i == 1 and 173 or 256
    assert(get(1).x == 170 and get(1).health == tostring(second), section)
    assert(#get_keys(section) == 3, section)
    assert(get_string(section, "149") == upper(test), section)
    assert(get_string(section, "49") == row(test, 160, 134 + i, "ModX,777"), section)
    assert(get_string(section, "99") == row(test, 170, second, "ModY,333"), section)
end
checkTop()
assert(get_string(gate, "CellIDs") == "2,2,2,2,0,0", get_string(gate, "CellIDs"))
assert(get_string(gate, "Counts") == "3,3,3,3,2,1")
assert(get_string(gate, "Flags") == "1,1,0,0,0,0")
assert(get_string(gate, "Key") == "49" and get_string(gate, "Value") == get_string("Units", "49"))
assert(get_string(gate, "Infantry") == get_string("Infantry", "49"))
assert(get_string(gate, "Team") == "LegacyTeam" and get_string(gate, "AI") == get_string("AITriggerTypes", "QA_A"))
assert(get_string(gate, "ID"):match("^%d+"))
assert(get_string(gate, "Vehicle") == row(cases[1], 170, 173, "ModY,333"))
-- Native AddTerrain and SetWaypoint take the high part of the packed cell
-- first. The Lua API takes the low part first.
assert(get_cell(150, 156).terrain == -1 and get_cell(160, 156).terrain >= 0)
assert(get_cell(170, 156).terrain >= 0 and #get_keys("Terrain") == 2)
assert(get_string("Terrain", "156160") == "TREE09" and get_string("Terrain", "156170") == "TREE09")
assert(get_cell(152, 158).waypoint == 0 and get_waypoint(0) == 77)
assert(get_string("Waypoints", "77") == "158152" and get_string(gate, "Position") == "158,152")
assert(get_cell(151, 157).cell_tag == 0 and get_string(gate, "Tag") == "QA_G")
assert(get_team("QA_T").name == "LegacyTeam")
assert(trigger_count() == 2 and tag_count() == 4 and #get_ai_triggers() == 2)
for _, id in ipairs(get_triggers()) do
    if id ~= "QA_R" then
        local t = get_trigger(id)
        assert(t.name == "NativeTrigger" and #t.tags == 2 and #t.events == 1 and #t.actions == 1)
        assert(get_string("Actions", id) == "1,4,1,QA_T,0,0,0,0,A")
    end
end
for _, id in ipairs(get_ai_triggers()) do
    if id ~= "QA_A" then
        local a = get_ai_trigger(id)
        assert(a.name == "NativeAI" and a.team1 == "QA_T")
    end
end
print("Native object smoke test passed")
