-- Run in the editor on a disposable map copy named LogicObjectsTest.yrm.
-- Leaves one linked group in the copy for save/reopen and cross-window tests.
assert(map_path():lower():match("logicobjectstest%.yrm$"), "Use a disposable LogicObjectsTest.yrm")
for _, id in ipairs({"QA_S", "QA_F", "QA_T", "QA_T2"}) do
    assert(#get_keys(id) == 0, "Unexpected pre-existing section " .. id)
end
local triggers, tags = trigger_count(), tag_count()
-- Unapplied objects, multiple holders and nested tags reserve IDs too.
local free = get_free_id(3)
local holder = team.new(free)
local other = team.new(free)
holder:release_id()
assert(get_free_id(3) ~= free)
other:release_id()
assert(get_free_id(3) == free)
local draft = trigger.new("QA_Draft")
local tagID = get_free_id(2)
draft:add_tag(tagID, "Reserved", 1)
assert(get_free_id(2) ~= tagID)
draft:delete_tag(1, false)
assert(get_free_id(2) == tagID)
draft:release_id()
local s = script.new("QA_S")
s.name = "Patrol"
s:add_action(3, 12)
s:apply()
local f = task_force.new("QA_F")
f.name = "Convoy"
f:add_number(3, "MTNK")
f:apply()
local t = team.new("QA_T")
t.name, t.script, t.task_force = "Rangers", s.id, f.id
t.tag, t.priority, t.waypoint = "QA_G", "8", "27"
t:apply()
for _, section in ipairs({"TeamTypes", "ScriptTypes", "TaskForces"}) do
    local nextKey = get_free_key(section)
    assert(get_string(section, nextKey, "free") == "free")
end
local a = ai_trigger.new("QA_A")
a.name, a.team1, a.team2 = "Deploy", t.id, t.id
a.amount, a.comparator, a.init_weight = 15, "3", 51.125
a:apply()
local r = trigger.new("QA_R")
r.name = "Start"
r:add_tag("QA_G", "Gate", 1)
r:add_tag("QA_G2", "Spare", 2)
r:add_event("13,0,5", 0)
r:add_event("13,0,9", 0)
r:add_action("4,1,QA_T,0,0,0,0,A", 0)
r:apply()
assert(trigger_count() == triggers + 1 and tag_count() == tags + 2)
assert(get_team(t.id).name == "Rangers" and get_team(t.id).script == s.id)
assert(get_task_force(f.id).numbers[1] == 3)
assert(get_script(s.id).params[1] == 12)
assert(get_ai_trigger(a.id).amount == 15 and get_ai_trigger(a.id).init_weight == 51.125)
assert(#get_trigger(r.id).events == 2 and #get_trigger(r.id).tags == 2)
assert(get_string("Events", r.id) == "2,13,0,5,13,0,9")
assert(get_string("Tags", "QA_G") == "1,Gate,QA_R")
assert(get_string(t.id, "Waypoint") == "AB")
assert(get_string("AITriggerTypesEnable", a.id) == "yes")
write_string("Tags", "QA_G2", "0,Back gate,QA_R")
write_string(t.id, "Mod.Keep", "extra,fields,")
write_string(t.id, "Priority", "0009")
write_string(s.id, "4", "201,0,mod")
t = get_team(t.id)
assert(t.priority == "9")
t.name = "Scouts"
t:apply()
assert(get_string(t.id, "Priority") == "0009" and get_string(t.id, "Mod.Keep") == "extra,fields,")
local rows = get_script(s.id)
assert(#rows.actions == 2)
rows.name = "Escort"
rows:apply()
assert(get_string(s.id, "4") == "201,0,mod")
-- Raw teams may omit waypoints or have a disabled but populated origin.
write_string("TeamTypes", get_free_key("TeamTypes"), "QA_T2")
write_string("QA_T2", "Name", "Plain")
write_string("QA_T2", "TransportWaypoint", "AZ")
write_string("QA_T2", "UseTransportOrigin", "no")
local plain = get_team("QA_T2")
plain.name = "Changed"
plain:apply()
assert(get_string("QA_T2", "Waypoint", "absent") == "absent")
assert(get_string("QA_T2", "UseTransportOrigin") == "no")
assert(get_string("QA_T2", "TransportWaypoint") == "AZ")
delete_team("QA_T2")
local transient = team.new("QA_T2")
transient.name = "Removed"
transient:apply()
local old = get_team(transient.id)
delete_team(transient.id)
local replacement = team.new("QA_T2")
replacement.name = "Replacement"
replacement:apply()
old.name = "Stale"
old:apply()
assert(get_team(transient.id).name == "Replacement")
delete_team(transient.id)
assert(get_string("Tags", "QA_G2") == "0,Back gate,QA_R")
print("LogicObjects smoke test passed")
