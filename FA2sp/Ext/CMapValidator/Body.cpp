#include "Body.h"

#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../LogicObjects/References.h"
#include "../../Ext/CMapData/Body.h"
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../FA2sp.h"

#include <CMapData.h>
#include "../../ExtraWindow/Common.h"
#include "../../Miscs/DialogStyle.h"

#include "../../ExtraWindow/CNewAITrigger/CNewAITrigger.h"
#include "../../ExtraWindow/CNewScript/CNewScript.h"
#include "../../ExtraWindow/CNewTag/CNewTag.h"
#include "../../ExtraWindow/CNewTaskforce/CNewTaskforce.h"
#include "../../ExtraWindow/CNewTeamTypes/CNewTeamTypes.h"
#include "../../ExtraWindow/CNewTrigger/CNewTrigger.h"

std::unordered_set<std::string> CMapValidatorExt::StructureOverlappingIgnores;
std::list<ValidatorJumpTarget> CMapValidatorExt::JumpTargets;

void CMapValidatorExt::ProgramStartupInit()
{
    RunTime::ResetMemoryContentAt(0x594D60, &CMapValidatorExt::PreTranslateMessageExt);
    RunTime::ResetMemoryContentAt(0x594D94, &CMapValidatorExt::OnOKExt);
    RunTime::ResetMemoryContentAt(0x594D98, &CMapValidatorExt::OnCancelExt);
}

LPARAM CMapValidatorExt::PushCoordTarget(const MapCoord& coord)
{
	JumpTargets.emplace_back();
	auto& target = JumpTargets.back();
	target.kind = ValidatorJumpTarget::Kind::MapCoord;
	target.coord = coord;
	return LPARAM(&target);
}

LPARAM CMapValidatorExt::PushObjectTarget(ValidatorJumpType type, const FString& id, int eventIndex, int actionIndex)
{
	JumpTargets.emplace_back();
	auto& target = JumpTargets.back();
	target.kind = ValidatorJumpTarget::Kind::Object;
	target.type = type;
	target.id = id;
	target.eventIndex = eventIndex;
	target.actionIndex = actionIndex;
	return LPARAM(&target);
}

int CMapValidatorExt::DoValidator()
{
	::EnableWindow(CFinalSunDlg::Instance->GetSafeHwnd(), TRUE);
	CFinalSunDlgExt::MapValidatorAlive = true;

	JumpTargets.clear();

	MapObjects::FlushAll();
	CMapData::Instance->UpdateINIFile(SaveMapFlag::ValidateMap);
	CMapData::Instance->UpdateCurrentDocument();

	BOOL result = TRUE;

	ValidateMapStructureChecks(result);

	ValidateOverlayLimit(result);
	ValidateStructureOverlapping(result);
	ValidateMissingParams(result);
	ValidateRepeatingTaskforce(result);
	ValidateValueLength(result);
	ValidateBaseNode(result);
	ValidateLoopTrigger(result);
	ValidateEmptyTeamTrigger(result);
	ValidateTubes(result);

	if (IsYRMap())
		InsertString(FetchLanguageString("NeedsYR", "This map will need Yuri's Revenge to be played."), true);

	return result;
}

bool CMapValidatorExt::IsYRMap()
{
	using IsYRMapFn = int(__thiscall*)(CMapData*);
	return ((IsYRMapFn)0x4C8200)(&CMapData::Instance.get()) != 0;
}

void CMapValidatorExt::ValidateMapStructureChecks(BOOL& result)
{
	CINI& ini = CMapData::Instance->INI;

	if (!ini.GetSection("Map"))
	{
		result = FALSE;
		InsertStringAsError(FetchLanguageString("MV_NoMap", "This is no map"));
	}

	const int declaredPlayers = ini.GetInteger("Basic", "MaxPlayers");
	const bool vera20k = ExtConfigs::Vera20kPlayerLocations
		|| (CMapData::Instance->IsMultiOnly() && declaredPlayers > MapFormat::OriginalPlayerStarts);
	auto checkWaypointIndex = [&]()
	{
		auto pWaypoints = ini.GetSection("Waypoints");
		if (!pWaypoints)
			return;

		for (const auto& [key, value] : pWaypoints->GetEntities())
		{
			if (atoi(key) > (vera20k ? 18277 : 99))
			{
				if (vera20k)
					InsertString(FetchLanguageString("Vera20k.WaypointLimit",
						"VERA20k supports waypoint IDs from 0 through 18277."), true);
				else
					InsertString(FetchLanguageString("MV_>100Waypoint",
						"The map has at least one waypoint with an ID greater than 99"), true);
				break;
			}
		}
	};

	auto pBasic = ini.GetSection("Basic");
	if (!pBasic || pBasic->GetEntities().empty())
	{
		result = FALSE;
		InsertStringAsError(FetchLanguageString("MV_NoBasic", "Basic settings don't exist"));
		checkWaypointIndex();
		return;
	}

	if (ini.GetString("Basic", "Name", "").GetLength() == 0)
		InsertString(FetchLanguageString("MV_NoName", "The map has no name (Edit->Basic)"), true);

	if (vera20k && CMapData::Instance->MapWidthPlusHeight > MapFormat::Vera20kMaxSpan)
		InsertString(FetchLanguageString("Vera20k.MapSizeLimit",
			"VERA20k requires the map width plus height to be at most 1024."), true);

	if (CMapData::Instance->IsMultiOnly() && vera20k)
	{
		if (declaredPlayers > MapFormat::Vera20kMaxPlayerStarts)
			InsertString(FetchLanguageString("Vera20k.TooManyPlayers",
				"VERA20k supports a MaxPlayers value of up to 120."), true);
		else if (declaredPlayers > MapFormat::OriginalPlayerStarts)
		{
			const auto cells = CMapDataExt::ReadPlayerWaypointCells(ini);
			for (int id = 0; id < declaredPlayers; ++id)
			{
				const int cell = cells[id];
				if (CMapData::Instance->IsCoordInMap(cell / MapFormat::PackedCellBase,
					cell % MapFormat::PackedCellBase))
					continue;

				auto message = FetchLanguageString("Vera20k.MissingPlayerLocation",
					"VERA20k requires consecutive valid starts for the declared MaxPlayers. Waypoint %1 is missing or invalid.");
				message.ReplaceNumString(1, STDHelpers::IntToString(id));
				InsertString(message, true);
				break;
			}
		}
	}

	if (!ini.GetSection("Houses"))
	{
		int below8found = 0;
		if (auto pWaypoints = ini.GetSection("Waypoints"))
		{
			for (const auto& [key, value] : pWaypoints->GetEntities())
			{
				if (atoi(key) < 8)
					++below8found;
			}
		}

		if (below8found < 8)
		{
			if (!STDHelpers::IsTrue(ini.GetString("Basic", "Official")))
			{
				InsertString(FetchLanguageString("MV_Not8Waypoints",
					"Only for RA2 before version 1.005: Official is set to no, but not all waypoints 0-7 do exist "
					"(probably random starting points, ignore this warning when saving as MMX map)"), true);
			}

			if (below8found < 2)
			{
				InsertString(FetchLanguageString("MV_HousesNoWaypoints",
					"Multiplayermaps need the waypoints 0-7 as starting locations"), true);
			}
		}

		if (STDHelpers::IsTrue(ini.GetString("Basic", "Official")))
		{
			InsertString(FetchLanguageString("MV_OfficialYes",
				"Official is set to yes - automatic map transfer disabled "
				"(ignore this warning when saving as MMX map)"), true);
		}
	}

	const auto& logic = Logic::Current();
	const auto missingTrigger = [&](const FString& id, const FString& source, ValidatorJumpType type) {
		if (logic.Get<Trigger>(id)) return;
		auto buffer = FetchLanguageString("MV_TriggerMissing", "Trigger %1 missing (Linked by %2 %3)");
		buffer.ReplaceNumString(1, id.c_str());
		buffer.ReplaceNumString(2, type == ValidatorJumpType::Tag ? "Tag" : "Trigger");
		buffer.ReplaceNumString(3, source.c_str());
		InsertString(buffer, true, PushObjectTarget(type, source));
	};
	for (const auto& object : logic.Sorted(Logic::Kind::Tag))
		missingTrigger(static_cast<const Logic::Tag&>(*object).TriggerID, object->ID, ValidatorJumpType::Tag);
	for (const auto& [id, trigger] : logic.Triggers())
		if (trigger->AttachedTrigger != "<none>")
			missingTrigger(trigger->AttachedTrigger, id, ValidatorJumpType::Trigger);

	for (const auto& object : logic.Sorted(Logic::Kind::Team))
	{
		const auto& team = static_cast<const Logic::Team&>(*object);
		auto report = [&](const char* key, const char* fallback, const FString& id) {
			auto buffer = FetchLanguageString(key, fallback);
			buffer.ReplaceNumString(1, id.c_str());
			buffer.ReplaceNumString(2, team.ID.c_str());
			InsertString(buffer, true, PushObjectTarget(ValidatorJumpType::Team, team.ID));
		};
		if (!team.TaskForce.empty() && !logic.Get<Logic::TaskForce>(team.TaskForce))
			report("MV_TaskForceMissing", "Taskforce %1 missing (Linked by Teamtype %2)", team.TaskForce);
		if (!team.Script.empty() && !logic.Get<Logic::Script>(team.Script))
			report("MV_ScripttypeMissing", "Scripttype %1 missing (Linked by Teamtype %2)", team.Script);
		if (!team.Tag.empty() && !logic.Get<Logic::Tag>(team.Tag))
		{
			auto buffer = FetchLanguageString("MV_TagMissing", "Tag %1 missing (Linked by %2 %3)");
			buffer.ReplaceNumString(1, team.Tag.c_str());
			buffer.ReplaceNumString(2, "Teamtype");
			buffer.ReplaceNumString(3, team.ID.c_str());
			InsertString(buffer, true, PushObjectTarget(ValidatorJumpType::Team, team.ID));
		}
	}

	const auto& cells = MapObjects::Objects(MapObjects::Kind::CellTag);
	for (int slot : cells.Ordered())
	{
		const auto& cell = *cells.At(slot);
		if (logic.Get<Logic::Tag>(cell.Tag)) continue;
		ppmfc::CString pos;
		pos.Format("%d/%d", cell.X, cell.Y);
		auto buffer = FetchLanguageString("MV_TagMissing", "Tag %1 missing (Linked by %2 %3)");
		buffer.ReplaceNumString(1, cell.Tag.c_str());
		buffer.ReplaceNumString(2, "Celltag");
		buffer.ReplaceNumString(3, pos);
		InsertString(buffer, true, PushCoordTarget(MapCoord{ cell.X, cell.Y }));
	}

	checkWaypointIndex();
}

void CMapValidatorExt::ValidateOverlayLimit(BOOL& result)
{
	const bool preferVera20kFormat = ExtConfigs::Vera20kPlayerLocations
		&& CMapData::Instance->MapWidthPlusHeight <= MapFormat::Vera20kMaxSpan;
	bool needNewIniFormat = !preferVera20kFormat
		&& CINIExt::CurrentDocument->GetInteger("Basic", "NewINIFormat", 4) > 4;
	if (!needNewIniFormat)
	{
		for (const auto& cellExt : CMapDataExt::CellDataExts)
		{
			if (cellExt.NewOverlay != 0xffff && cellExt.NewOverlay >= 0xff)
			{
				needNewIniFormat = true;
			}
		}
	}
	if (needNewIniFormat)
	{
		if (ExtConfigs::Vera20kPlayerLocations
			&& CMapData::Instance->MapWidthPlusHeight <= MapFormat::Vera20kMaxSpan)
			InsertString(Translations::TranslateOrDefault("Vera20k.OverlayLimit",
				"This map uses overlay IDs of 255 or higher, which VERA20k cannot read. It will be saved with NewINIFormat=5."), true);
		else
			InsertString(Translations::TranslateOrDefault("MV_OverlayLimit",
				"Overlay index exceeds 255, map will be saved with NewINIFormat = 5."), true);
	}
}

void CMapValidatorExt::ValidateStructureOverlapping(BOOL& result)
{
	using namespace MapObjects;
	const auto& buildings = Objects(Kind::Building);
	auto& map = CMapData::Instance();
	// Keep fallback records alive until the report strings have been built.
	Pool unprojected(Kind::Building);
	std::map<int, std::vector<const MapObjects::Object*>> overlaps;

	// The projection already covers rectangular and custom foundations. Only
	// look at shared cells and preserve the original coordinate order of warnings.
	if (buildings.Loaded() && buildings.Capacity() <= SHRT_MAX + 1)
	{
		for (const auto& [pos, cell] : CMapDataExt::GetColdEntries())
		{
			if (cell.Structures.size() < 2 ||
				!map.IsCoordInMap(map.GetXFromCoordIndex(pos), map.GetYFromCoordIndex(pos))) continue;
			for (const auto& [slot, type] : cell.Structures)
			{
				const auto* obj = buildings.At(slot);
				if (obj && !StructureOverlappingIgnores.contains(obj->TypeID))
					overlaps[pos].push_back(obj);
			}
		}
	}
	else
	{
		// An oversized input can contain objects beyond the host's signed index
		// range. They still belong in the report, even without a render slot.
		if (!buildings.Loaded()) ReadSection(map.INI, unprojected);
		const auto& all = buildings.Loaded() ? buildings : unprojected;
		for (int slot : all.Ordered())
		{
			const auto* obj = all.At(slot);
			if (StructureOverlappingIgnores.contains(obj->TypeID) ||
				!CMapDataExt::IsCoordInFullMap(obj->X, obj->Y)) continue;
			const auto index = CMapDataExt::GetBuildingTypeIndex(obj->TypeID);
			CMapDataExt::BuildingDataExts[index].VisitFoundation([&](int dx, int dy) {
				const auto x = obj->X + dx, y = obj->Y + dy;
				if (map.IsCoordInMap(x, y)) overlaps[map.GetCoordIndex(x, y)].push_back(obj);
			});
		}
	}

	const auto format = FetchLanguageString("MV_OverlapStructures", "%1 structures overlap at (%2, %3): ");
	for (const auto& [pos, objects] : overlaps)
	{
		if (objects.size() < 2) continue;
		const int x = map.GetXFromCoordIndex(pos), y = map.GetYFromCoordIndex(pos);
		auto buffer = format;
		buffer.ReplaceNumString(1, objects.size());
		buffer.ReplaceNumString(2, y);
		buffer.ReplaceNumString(3, x);
		for (size_t i = 0; i < objects.size(); ++i)
		{
			if (i) buffer += ", ";
			buffer += objects[i]->TypeID.c_str();
		}
		InsertString(buffer, true, PushCoordTarget(MapCoord{ x, y }));
	}
}

void CMapValidatorExt::ValidateMissingParams(BOOL& result)
{
	auto ValidateSection = [&](const char* section)
	{
		if (auto pSection = CMapData::Instance->INI.GetSection(section))
		{
			ppmfc::CString Format = this->FetchLanguageString(
				"MV_LogicMissingParams", "%1 - %2 may have a missing param! Please check.");
			if (section=="Triggers")
				Format.ReplaceNumString(1, Translations::TranslateOrDefault("Trigger", "Trigger").c_str());
			else if (section == "Actions")
				Format.ReplaceNumString(1, Translations::TranslateOrDefault("Action", "Action").c_str());
			else if (section == "Events")
				Format.ReplaceNumString(1, Translations::TranslateOrDefault("Event", "Event").c_str());
			else if (section == "Tags")
				Format.ReplaceNumString(1, Translations::TranslateOrDefault("Tag", "Tag").c_str());

			const ValidatorJumpType jumpType =
				strcmp(section, "Tags") == 0 ? ValidatorJumpType::Tag : ValidatorJumpType::Trigger;

			for (const auto& [key, value] : pSection->GetEntities())
			{
				if (value.Find(",,") != -1) // has missing param!
				{
//					if (!ExtConfigs::ExtendedValidationNoError)
//						result = FALSE;
					auto tmp = Format;
					tmp.ReplaceNumString(2, key);
					InsertStringAsError(tmp, PushObjectTarget(jumpType, key));
				}

			}
		}
	};

	ValidateSection("Triggers");
	ValidateSection("Actions");
	ValidateSection("Events");
	ValidateSection("Tags");

	if (auto pSection = CMapData::Instance->INI.GetSection("Actions"))
	{
		ppmfc::CString Format = this->FetchLanguageString(
			"MV_LogicActionWrong", "Action - %1 has wrong params! Please check.");

		for (const auto& [key, value] : pSection->GetEntities())
		{
			auto atoms = STDHelpers::SplitString(value);
			if (atoms.empty())
			{
				continue;
			}
			int number = atoi(atoms[0]);
			if (atoms.size() != number * 8 + 1)
			{
				auto tmp = Format;
				tmp.ReplaceNumString(1, key);
				InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Trigger, key));
			}

		}
	}
	if (auto pSection = CMapData::Instance->INI.GetSection("Events"))
	{
		ppmfc::CString Format = this->FetchLanguageString(
			"MV_LogicEventWrong", "Event - %1 has wrong params! Please check.");

		
		for (const auto& [key, value] : pSection->GetEntities())
		{
			bool added = false;
			auto atoms = STDHelpers::SplitString(value);
			auto tmp = Format;
			tmp.ReplaceNumString(1, key);
			if (atoms.empty())
			{
				continue;
			}
			int number = atoi(atoms[0]);
			int pointer = 1;
			for (int i = 0; i < number; i++)
			{
				if (atoms.size() < pointer + 3)
				{
					InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Trigger, key));
					added = true;
					break;
				}
				auto param0 = atoms[pointer + 1];
				int eventLength = 3;
				if (param0 == "2")
					eventLength = 4;
				pointer += eventLength;
			}
			if (atoms.size() != pointer && !added)
				InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Trigger, key));
		}
	}
}

void CMapValidatorExt::ValidateRepeatingTaskforce(BOOL& result)
{
	ppmfc::CString Format1 = this->FetchLanguageString(
		"MV_ValidateRepeatingTaskforce_over5", "Taskforce - %1 has index over 5! They will be ignored by the game.");
	ppmfc::CString Format2 = this->FetchLanguageString(
		"MV_ValidateRepeatingTaskforce_repeat", "Taskforce - %1 has duplicate units! This will cause crash in game.");
	for (const auto& item : Logic::Current().Sorted(Logic::Kind::TaskForce))
	{
		const auto& force = static_cast<const Logic::TaskForce&>(*item);
		bool duplicate = false;
		std::set<std::pair<int, FString>> entries;
		for (const auto& member : force.Members)
		{
			if (member.Slot > 5)
			{
				auto tmp = Format1;
				tmp.ReplaceNumString(1, force.ID.c_str());
				InsertString(tmp, true, PushObjectTarget(ValidatorJumpType::Taskforce, force.ID));
				break;
			}
			if (!member.Unit.empty() && !entries.emplace(member.Count, member.Unit).second)
				duplicate = true;
		}
		if (duplicate)
		{
			auto tmp = Format2;
			tmp.ReplaceNumString(1, force.ID.c_str());
			InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Taskforce, force.ID));
		}
	}
}

void CMapValidatorExt::ValidateLoopTrigger(BOOL& result)
{
	ppmfc::CString Format1 = this->FetchLanguageString(
		"MV_ValidateLoopTrigger", "Trigger - %1 is in a loop of attached trigger! This will make game stuck.");

	for (const auto& loop : Logic::AttachmentCycles(Logic::Current()))
	{
		auto tmp = Format1;
		tmp.ReplaceNumString(1, loop.c_str());
		InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Trigger, loop));
	}
}

void CMapValidatorExt::ValidateBaseNode(BOOL& result)
{
	ppmfc::CString Format1 = this->FetchLanguageString(
		"MV_ValidateBaseNode", "House - %1 has wrong base nodes! Please check.");

	if (auto pSection = CMapData::Instance->INI.GetSection("Houses"))
	{
		for (auto& pair : pSection->GetEntities())
		{
			bool end = false;
			int nodeCount = CMapData::Instance->INI.GetInteger(pair.second, "NodeCount", 0);
			if (nodeCount > 0)
			{
				for (int i = 0; i < nodeCount; i++)
				{
					char key[10];
					sprintf(key, "%03d", i);
					auto value = CMapData::Instance->INI.GetString(pair.second, key, "");
					if (value == "")
					{
						end = true;
						break;
					}
					auto atoms = STDHelpers::SplitString(value);
					if (atoms.size() < 3)
					{
						end = true;
						break;
					}
				}
			}
			if (end)
			{
				auto tmp = Format1;
				tmp.ReplaceNumString(1, pair.second);
				InsertStringAsError(tmp);
			}
		}
	}
}

void CMapValidatorExt::ValidateValueLength(BOOL& result)
{
	ppmfc::CString Format1 = this->FetchLanguageString(
		"MV_ValidateValueLength128", "[%1] - Length of [%2] is over 127! It only works with ares enabled.");
	ppmfc::CString Format2 = this->FetchLanguageString(
		"MV_ValidateValueLength512", "[%1] - Length of [%2] is over 511! The excess part cannot be read!");

	for (auto& section : CMapData::Instance->INI.Dict)
	{
		int Length = 128;
		if (ExtConfigs::ExtendedValidationAres)
			Length = 512;

		if (!strcmp(section.first, "Actions") 
			|| !strcmp(section.first, "Events") 
			|| !strcmp(section.first, "AITriggerTypes")
			|| !strcmp(section.first, "Tubes"))
			Length = 512; 

		if (!strcmp(section.first, "Annotations"))
			continue;

		if (!strcmp(section.first, "TriggerAnnotations"))
			continue;

		for (auto& pair : section.second.GetEntities())
		{
			auto line = pair.first + "=" + pair.second;
			if (line.GetLength() >= Length)
			{
				ppmfc::CString tmp;
				if (Length == 128)
					tmp = Format1;
				else
					tmp = Format2;

				tmp.ReplaceNumString(1, section.first);
				tmp.ReplaceNumString(2, pair.first);
				if (Length == 128)
					InsertString(tmp, true);
				else
					InsertStringAsError(tmp);
			}
		}

	}
}

void CMapValidatorExt::ValidateEmptyTeamTrigger(BOOL& result)
{
	ppmfc::CString Format1 = this->FetchLanguageString(
		"MV_ValidateEmptyTeamTriggerEvent", "Event - %1 has wrong Team params! Please check.");
	ppmfc::CString Format2 = this->FetchLanguageString(
		"MV_ValidateEmptyTeamTriggerAction", "Action - %1 has wrong Team params! Please check.");

	ReferenceParameters parameters(CINI::FAData(), ExtraWindow::GetTranslatedSectionName);
	const auto& teams = Logic::Current().All(Logic::Kind::Team);
	const auto missingTeam = [&](const FString& id) { return !teams.contains(id); };

	for (auto& triggerPair : CMapDataExt::Triggers())
	{
		auto& trigger = triggerPair.second;
		int badEvent = -1;
		int badAction = -1;
		for (size_t i = 0; i < trigger->Events.size(); ++i)
		{
			const auto& event = trigger->Events[i];
			if (parameters.MatchEvent(event.EventNum, event.Params, ReferenceParameters::Kind::Team, missingTeam))
			{
				badEvent = static_cast<int>(i);
				break;
			}
		}
		if (badEvent >= 0)
		{
			FString tmp = Format1;
			tmp.ReplaceNumString(1, trigger->ID);
			InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Trigger, trigger->ID, badEvent, -1));
		}

		for (size_t actionIndex = 0; actionIndex < trigger->Actions.size(); ++actionIndex)
		{
			const auto& action = trigger->Actions[actionIndex];
			if (parameters.GetAction(action.ActionNum).Matches(action.Params, ReferenceParameters::Kind::Team, missingTeam))
			{
				badAction = static_cast<int>(actionIndex);
				break;
			}
		}
		if (badAction >= 0)
		{
			FString tmp = Format2;
			tmp.ReplaceNumString(1, trigger->ID);
			InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Trigger, trigger->ID, -1, badAction));
		}
	}
}

void CMapValidatorExt::ValidateTubes(BOOL& result)
{
	CMapDataExt::Tubes.clear();
	if (auto pSection = CINIExt::CurrentDocument->GetSection("Tubes"))
	{
		for (const auto& [key, value] : pSection->GetEntities())
		{
			auto atom = STDHelpers::SplitString(value, 5);
			auto& tube = CMapDataExt::Tubes.emplace_back();
			tube.StartCoord = { atoi(atom[1]),atoi(atom[0]) };
			tube.EndCoord = { atoi(atom[4]),atoi(atom[3]) };
			tube.StartFacing = atoi(atom[2]);
			for (int i = 5; i < atom.size(); ++i)
			{
				int facing = atoi(atom[i]);
				if (facing < 0) break;
				tube.Facings.push_back(facing);
			}
			tube.PathCoords = CIsoViewExt::GetPathFromDirections(tube.StartCoord.X, tube.StartCoord.Y, tube.Facings);

			int pos_start = tube.StartCoord.X * 1000 + tube.StartCoord.Y;
			int pos_end = tube.EndCoord.X * 1000 + tube.EndCoord.Y;
			tube.PositiveFacing = pos_end > pos_start;
			tube.key = key;
		}
	}

	ppmfc::CString Format1 = this->FetchLanguageString(
		"MV_ValidateTubeTooLong", "Tunnel - %1 is longer than 100! Please check.");

	ppmfc::CString Format2 = this->FetchLanguageString(
		"MV_ValidateTubeUnidirection", "Tunnel - %1 is unidirectional! Please check.");

	ppmfc::CString Format3 = this->FetchLanguageString(
		"MV_ValidateTubeMultiShare", "Multiple tunnels share endpoints at %1. Please check.");

	auto getTubeName = [](const TubeData& tube)
		{
			ppmfc::CString ret;
			ret.Format("%s (%d, %d)->(%d, %d)", tube.key, tube.StartCoord.Y, tube.StartCoord.X, tube.EndCoord.Y, tube.EndCoord.X);
			return ret;
		};

	std::map<MapCoord, char> start_end_coords;
	std::set<ppmfc::CString> warnedTubes;
	for (const auto& tube : CMapDataExt::Tubes)
	{
		if (tube.PathCoords.size() > 100)
		{
			ppmfc::CString tmp = Format1;
			tmp.ReplaceNumString(1, getTubeName(tube));
			InsertStringAsError(tmp);
		}
		start_end_coords[tube.StartCoord] += 1;
		start_end_coords[tube.EndCoord] += 2;
	}
	for (auto& [coord, sum] : start_end_coords)
	{
		if (sum < 3)
		{
			for (const auto& tube : CMapDataExt::Tubes)
			{
				if (tube.StartCoord == coord || tube.EndCoord == coord)
				{
					if (warnedTubes.find(tube.key) == warnedTubes.end())
					{
						ppmfc::CString tmp = Format2;
						tmp.ReplaceNumString(1, getTubeName(tube));

						InsertStringAsError(tmp, PushCoordTarget(tube.StartCoord));
						warnedTubes.insert(tube.key);
						break;
					}
				}
			}
		}
		else if (sum > 3)
		{
			ppmfc::CString tmp = Format3;
			ppmfc::CString tmp2;
			tmp2.Format("(%d, %d)", coord.Y, coord.X);

			tmp.ReplaceNumString(1, tmp2);
			InsertStringAsError(tmp, PushCoordTarget(coord));
		}
	}
}

bool CMapValidatorExt::JumpToObject(const ValidatorJumpTarget& target)
{
	const char* id = target.id.c_str();

	switch (target.type)
	{
	case ValidatorJumpType::Team:
	{
		if (CNewTeamTypes::GetHandle() == NULL)
			CNewTeamTypes::Create(CFinalSunDlg::Instance);

		auto dlg = ::GetDlgItem(CNewTeamTypes::GetHandle(), CNewTeamTypes::Controls::SelectedTeam);
		auto index = ::SendMessage(dlg, CB_FINDSTRINGEXACT, 0, (LPARAM)ExtraWindow::GetTeamDisplayName(id).c_str());
		if (index == CB_ERR)
			return false;

		::SendMessage(dlg, CB_SETCURSEL, index, NULL);
		CNewTeamTypes::OnSelchangeTeamtypes();
		::SetWindowPos(CNewTeamTypes::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		return true;
	}

	case ValidatorJumpType::Trigger:
	{
		auto& editor = CNewTrigger::GetFirstValidInstance();
		if (editor.GetHandle() == NULL)
			editor.Create(CFinalSunDlg::Instance);

		auto dlg = ::GetDlgItem(editor.GetHandle(), CNewTrigger::Controls::SelectedTrigger);
		auto index = ::SendMessage(dlg, CB_FINDSTRINGEXACT, 0, (LPARAM)ExtraWindow::GetTriggerDisplayName(id).c_str());
		if (index == CB_ERR)
			return false;

		::SendMessage(dlg, CB_SETCURSEL, index, NULL);
		editor.OnSelchangeTrigger(false,
			target.eventIndex < 0 ? 0 : target.eventIndex,
			target.actionIndex < 0 ? 0 : target.actionIndex);
		::SetWindowPos(editor.GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		return true;
	}

	case ValidatorJumpType::Tag:
	{
		if (CNewTag::GetHandle() == NULL)
			CNewTag::Create(CFinalSunDlg::Instance);

		auto dlg = ::GetDlgItem(CNewTag::GetHandle(), CNewTag::Controls::SelectedTag);
		auto index = ::SendMessage(dlg, CB_FINDSTRINGEXACT, 0, (LPARAM)ExtraWindow::GetTagDisplayName(id).c_str());
		if (index == CB_ERR)
			return false;

		CNewTag::OnSelchangeTag(false, index);
		::SetWindowPos(CNewTag::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		return true;
	}

	case ValidatorJumpType::Taskforce:
	{
		if (CNewTaskforce::GetHandle() == NULL)
			CNewTaskforce::Create(CFinalSunDlg::Instance);

		auto dlg = ::GetDlgItem(CNewTaskforce::GetHandle(), CNewTaskforce::Controls::SelectedTaskforce);
		auto index = ::SendMessage(dlg, CB_FINDSTRINGEXACT, 0, (LPARAM)ExtraWindow::GetTeamDisplayName(id).c_str());
		if (index == CB_ERR)
			return false;

		::SendMessage(dlg, CB_SETCURSEL, index, NULL);
		CNewTaskforce::OnSelchangeTaskforce();
		::SetWindowPos(CNewTaskforce::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		return true;
	}

	case ValidatorJumpType::Script:
	{
		if (CNewScript::GetHandle() == NULL)
			CNewScript::Create(CFinalSunDlg::Instance);

		auto dlg = ::GetDlgItem(CNewScript::GetHandle(), CNewScript::Controls::SelectedScript);
		auto index = ::SendMessage(dlg, CB_FINDSTRINGEXACT, 0, (LPARAM)ExtraWindow::GetTeamDisplayName(id).c_str());
		if (index == CB_ERR)
			return false;

		::SendMessage(dlg, CB_SETCURSEL, index, NULL);
		CNewScript::OnSelchangeScript();
		::SetWindowPos(CNewScript::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		return true;
	}

	case ValidatorJumpType::AITrigger:
	{
		if (CNewAITrigger::GetHandle() == NULL)
			CNewAITrigger::Create(CFinalSunDlg::Instance);

		auto dlg = ::GetDlgItem(CNewAITrigger::GetHandle(), CNewAITrigger::Controls::SelectedAITrigger);
		auto index = ::SendMessage(dlg, CB_FINDSTRINGEXACT, 0, (LPARAM)ExtraWindow::GetAITriggerDisplayName(id).c_str());
		if (index == CB_ERR)
			return false;

		::SendMessage(dlg, CB_SETCURSEL, index, NULL);
		CNewAITrigger::OnSelchangeAITrigger();
		::SetWindowPos(CNewAITrigger::GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		return true;
	}

	default:
		return false;
	}
}

ppmfc::CString CMapValidatorExt::FetchLanguageString(const char* Key, const char* def)
{
	ppmfc::CString buffer;

	if (!Translations::GetTranslationItem(Key, buffer))
		buffer = def;

	return buffer;
}

void CMapValidatorExt::InsertStringAsError(const char* String, LPARAM lParam)
{
	CLCResults.InsertItem(LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM, CLCResults.GetItemCount(), String, NULL, NULL, ExtConfigs::ExtendedValidationNoError, lParam);
}

void CMapValidatorExt::InsertString(const char* String, bool IsWarning, LPARAM lParam)
{
	CLCResults.InsertItem(LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM, CLCResults.GetItemCount(), String, NULL, NULL, IsWarning, lParam);
}

BOOL CMapValidatorExt::PreTranslateMessageExt(MSG* pMsg)
{
    HWND hList = this->GetDlgItem(1357)->GetSafeHwnd();

    if (pMsg->hwnd == hList)
    {
        if (pMsg->message == WM_LBUTTONDBLCLK)
        {
            POINT pt;
            pt.x = ((int)(short)LOWORD(pMsg->lParam));
            pt.y = ((int)(short)HIWORD(pMsg->lParam));
			
            LVHITTESTINFO hit{};
            hit.pt = pt;

            int index = ListView_HitTest(hList, &hit);

            if (index != -1)
            {
                LVITEM item{};
                item.mask = LVIF_PARAM;
                item.iItem = index;
				
                if (ListView_GetItem(hList, &item))
                {
                    if (LPARAM lp = item.lParam)
					{			
						auto target = (ValidatorJumpTarget*)lp;
						if (target->kind == ValidatorJumpTarget::Kind::Object)
						{
							JumpToObject(*target);
							return FALSE;
						}

						auto coord = target->coord;
						CMapDataExt::CellDataExt_FindCell.X = coord.X;
						CMapDataExt::CellDataExt_FindCell.Y = coord.Y;	
						CMapDataExt::CellDataExt_FindCell.drawCell = true;
					
						CIsoViewExt::MoveToMapCoord(coord.X, coord.Y);
					
						CMapDataExt::CellDataExt_FindCell.drawCell = false;
					}
                }
            }
        }
    }

	return this->ppmfc::CDialog::PreTranslateMessage(pMsg);
}

void CMapValidatorExt::OnOKExt()
{		
	CFinalSunDlgExt::MapValidatorAlive = false;
	CMapValidatorExt::JumpTargets.clear();
	this->ppmfc::CDialog::OnOK();
}

void CMapValidatorExt::OnCancelExt()
{		
	CFinalSunDlgExt::MapValidatorAlive = false;
	CMapValidatorExt::JumpTargets.clear();
	this->ppmfc::CDialog::OnCancel();
}
