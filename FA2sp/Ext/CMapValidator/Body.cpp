#include "Body.h"

#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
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
std::vector<FString> CMapValidatorExt::AttachedTriggers;
std::vector<FString> CMapValidatorExt::LoopedTriggers;
std::list<ValidatorJumpTarget> CMapValidatorExt::JumpTargets;

namespace
{
	void RepairTrigger(FString& triggerdata)
	{
		if (triggerdata.GetParam(3).empty()) triggerdata.SetParam(3, "0");
		if (triggerdata.GetParam(4).empty()) triggerdata.SetParam(4, "1");
		if (triggerdata.GetParam(5).empty()) triggerdata.SetParam(5, "1");
		if (triggerdata.GetParam(6).empty()) triggerdata.SetParam(6, "1");
		if (triggerdata.GetParam(7).empty()) triggerdata.SetParam(7, "0");
	}
}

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

	std::unordered_set<std::string> triggerKeys;
	if (auto pTriggers = ini.GetSection("Triggers"))
	{
		for (const auto& [key, value] : pTriggers->GetEntities())
			triggerKeys.insert(key.GetString());
	}

	if (auto pTags = ini.GetSection("Tags"))
	{
		for (const auto& [key, value] : pTags->GetEntities())
		{
			FString trigger = FString::GetParam(value.GetString(), 2);
			if (triggerKeys.count(trigger.c_str()))
				continue;

			auto buffer = FetchLanguageString("MV_TriggerMissing", "Trigger %1 missing (Linked by %2 %3)");
			buffer.ReplaceNumString(1, trigger.c_str());
			buffer.ReplaceNumString(2, "Tag");
			buffer.ReplaceNumString(3, key);
			InsertString(buffer, true, PushObjectTarget(ValidatorJumpType::Tag, key));
		}
	}

	// useless
	//if (auto pTriggers = ini.GetSection("Triggers"))
	//{
	//	for (const auto& [key, value] : pTriggers->GetEntities())
	//	{
	//		FString repaired = value.GetString();
	//		RepairTrigger(repaired);
	//		if (repaired != value.GetString())
	//			ini.WriteString("Triggers", key, repaired);
	//	}
	//}

	if (auto pTriggers = ini.GetSection("Triggers"))
	{
		for (const auto& [key, value] : pTriggers->GetEntities())
		{
			FString attachedTrigger = FString::GetParam(value.GetString(), 1);
			if (attachedTrigger == "<none>" || triggerKeys.count(attachedTrigger.c_str()))
				continue;

			auto buffer = FetchLanguageString("MV_TriggerMissing", "Trigger %1 missing (Linked by %2 %3)");
			buffer.ReplaceNumString(1, attachedTrigger.c_str());
			buffer.ReplaceNumString(2, "Trigger");
			buffer.ReplaceNumString(3, key);
			InsertString(buffer, true, PushObjectTarget(ValidatorJumpType::Trigger, key));
		}
	}

	std::unordered_set<std::string> taskforceValues;
	if (auto pTaskForces = ini.GetSection("TaskForces"))
	{
		for (const auto& [key, value] : pTaskForces->GetEntities())
			taskforceValues.insert(value.GetString());
	}

	std::unordered_set<std::string> scriptValues;
	if (auto pScriptTypes = ini.GetSection("ScriptTypes"))
	{
		for (const auto& [key, value] : pScriptTypes->GetEntities())
			scriptValues.insert(value.GetString());
	}

	std::unordered_set<std::string> tagKeys;
	if (auto pTags = ini.GetSection("Tags"))
	{
		for (const auto& [key, value] : pTags->GetEntities())
			tagKeys.insert(key.GetString());
	}

	if (auto pTeamTypes = ini.GetSection("TeamTypes"))
	{
		for (const auto& [key, teamID] : pTeamTypes->GetEntities())
		{
			auto pTeam = ini.GetSection(teamID);
			if (!pTeam)
				continue;

			auto taskforce = pTeam->GetString("TaskForce");
			if (taskforce.GetLength() > 0 && !taskforceValues.count(taskforce.GetString()))
			{
				auto buffer = FetchLanguageString("MV_TaskForceMissing", "Taskforce %1 missing (Linked by Teamtype %2)");
				buffer.ReplaceNumString(1, taskforce);
				buffer.ReplaceNumString(2, teamID);
				InsertString(buffer, true, PushObjectTarget(ValidatorJumpType::Team, teamID));
			}

			auto scripttype = pTeam->GetString("Script");
			if (scripttype.GetLength() > 0 && !scriptValues.count(scripttype.GetString()))
			{
				auto buffer = FetchLanguageString("MV_ScripttypeMissing", "Scripttype %1 missing (Linked by Teamtype %2)");
				buffer.ReplaceNumString(1, scripttype);
				buffer.ReplaceNumString(2, teamID);
				InsertString(buffer, true, PushObjectTarget(ValidatorJumpType::Team, teamID));
			}

			if (pTeam->TryGetString("Tag"))
			{
				auto tag = pTeam->GetString("Tag");
				if (!tagKeys.count(tag.GetString()))
				{
					auto buffer = FetchLanguageString("MV_TagMissing", "Tag %1 missing (Linked by %2 %3)");
					buffer.ReplaceNumString(1, tag);
					buffer.ReplaceNumString(2, "Teamtype");
					buffer.ReplaceNumString(3, teamID);
					InsertString(buffer, true, PushObjectTarget(ValidatorJumpType::Team, teamID));
				}
			}
		}
	}

	if (auto pCellTags = ini.GetSection("CellTags"))
	{
		for (const auto& [key, value] : pCellTags->GetEntities())
		{
			if (tagKeys.count(value.GetString()))
				continue;

			const int cell = atoi(key);
			const int x = cell / 1000;
			const int y = cell % 1000;

			ppmfc::CString pos;
			pos.Format("%d/%d", x, y);

			auto buffer = FetchLanguageString("MV_TagMissing", "Tag %1 missing (Linked by %2 %3)");
			buffer.ReplaceNumString(1, value);
			buffer.ReplaceNumString(2, "Celltag");
			buffer.ReplaceNumString(3, pos);
			InsertString(buffer, true, PushCoordTarget(MapCoord{ x, y }));
		}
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
	std::vector<std::vector<std::string>> Occupied;
	int length = CMapData::Instance->MapWidthPlusHeight;
	length *= length;
	Occupied.resize(length);

	if (auto pSection = CMapData::Instance->INI.GetSection("Structures"))
	{
		for (const auto& [_, Data] : pSection->GetEntities())
		{
			const auto splits = STDHelpers::SplitString(Data, 4);

			// In the list, ignore it.
			if (StructureOverlappingIgnores.count(splits[1].GetString()))
				continue;

			const int Index = CMapDataExt::GetBuildingTypeIndex(splits[1]);
			const int Y = atoi(splits[3]);
			const int X = atoi(splits[4]);
			const auto& DataExt = CMapDataExt::BuildingDataExts[Index];

			if (!DataExt.IsCustomFoundation())
			{
				for (int dx = 0; dx < DataExt.Height; ++dx)
				{
					for (int dy = 0; dy < DataExt.Width; ++dy)
					{
						MapCoord coord = { X + dx, Y + dy };
						if (CMapData::Instance->IsCoordInMap(coord.X, coord.Y))
							Occupied[CMapData::Instance->GetCoordIndex(coord.X, coord.Y)].emplace_back(splits[1].GetString());
					}
				}
			}
			else
			{
				for (const auto& block : *DataExt.Foundations)
				{
					MapCoord coord = { X + block.Y, Y + block.X };
					if (CMapData::Instance->IsCoordInMap(coord.X, coord.Y))
						Occupied[CMapData::Instance->GetCoordIndex(coord.X, coord.Y)].emplace_back(splits[1].GetString());
				}
			}
		}
	}

	ppmfc::CString Format = this->FetchLanguageString(
		"MV_OverlapStructures", "%1 structures overlap at (%2, %3): ");
	for (int i = 0; i < length; ++i)
	{
		if (Occupied[i].size() > 1)
		{
			int x = CMapData::Instance->GetXFromCoordIndex(i);
			int y = CMapData::Instance->GetYFromCoordIndex(i);
			auto buffer = Format;
			buffer.ReplaceNumString(1, Occupied[i].size());
			buffer.ReplaceNumString(2, y);
			buffer.ReplaceNumString(3, x);
			for (size_t k = 0; k < Occupied[i].size() - 1; ++k)
			{
				buffer += Occupied[i][k].c_str();
				buffer += ", ";
			}
			buffer += Occupied[i].back().c_str();

			this->InsertString(buffer, true, PushCoordTarget(MapCoord{ x, y }));
		}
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
	if (auto pSection = CMapData::Instance->INI.GetSection("TaskForces"))
	{
		for (auto& pair : pSection->GetEntities())
		{
			if (auto pTaskforce = CMapData::Instance->INI.GetSection(pair.second))
			{
				for (auto& pair2 : pTaskforce->GetEntities())
				{
					if (atoi(pair2.first) > 5)
					{
						auto tmp = Format1;
						tmp.ReplaceNumString(1, pair.second);
						InsertString(tmp, true, PushObjectTarget(ValidatorJumpType::Taskforce, pair.second));
						break;
					}
				}
				std::vector<ppmfc::CString> taskforces;
				bool end = false;
				for (int i = 0; i < 6; i++)
				{
					
					char buffer[10];
					_itoa(i, buffer, 10);
					auto pID = CMapData::Instance->INI.GetString(pair.second, buffer);
					if (pID != "")
					{
						taskforces.push_back(pID);
						for (size_t j = 0; j < taskforces.size() - 1; ++j) 
						{
							if (taskforces[j] == pID)
							{
								auto tmp = Format2;
								tmp.ReplaceNumString(1, pair.second);
								InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Taskforce, pair.second));
								end = true;
								break;
							}
						}
					}
					if (end)
						break;
				}
			}

		}
	}
}

void CMapValidatorExt::ValidateLoopTrigger_loop(ppmfc::CString attachedTrigger)
{

	auto trigger2 = CMapData::Instance->INI.GetString("Triggers", attachedTrigger);
	auto atoms2 = STDHelpers::SplitString(trigger2);
	if (atoms2.size() < 3)
		return;
	auto& attachedTrigger2 = atoms2[1];
	if (attachedTrigger2 == "<none>")
		return;
	for (auto& tri : AttachedTriggers)
	{
		if (tri == attachedTrigger2)
		{
			for (auto& tri2 : AttachedTriggers)
			{
				LoopedTriggers.push_back(tri2);
			}
			
			return;
		}
	}
	AttachedTriggers.push_back(attachedTrigger2);

	ValidateLoopTrigger_loop(attachedTrigger2);
}

void CMapValidatorExt::ValidateLoopTrigger(BOOL& result)
{
	ppmfc::CString Format1 = this->FetchLanguageString(
		"MV_ValidateLoopTrigger", "Trigger - %1 is in a loop of attached trigger! This will make game stuck.");

	LoopedTriggers.clear();
	if (auto pSection = CMapData::Instance->INI.GetSection("Triggers"))
	{
		for (auto& pair : pSection->GetEntities())
		{
			AttachedTriggers.clear();
			auto atoms = STDHelpers::SplitString(pair.second);
			if (atoms.size() < 3)
				continue;
			auto& attachedTrigger = atoms[1];

			if (attachedTrigger == "<none>")
				continue;

			AttachedTriggers.push_back(attachedTrigger);
			ValidateLoopTrigger_loop(attachedTrigger);
		}
	}
	if (LoopedTriggers.size() > 0)
	{
		std::sort(LoopedTriggers.begin(), LoopedTriggers.end());
		auto last = std::unique(LoopedTriggers.begin(), LoopedTriggers.end());
		LoopedTriggers.erase(last, LoopedTriggers.end());

		for (auto& loop : LoopedTriggers)
		{
			auto tmp = Format1;
			tmp.ReplaceNumString(1, loop.c_str());
			InsertStringAsError(tmp, PushObjectTarget(ValidatorJumpType::Trigger, loop));
		}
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

	auto getLoadSectionName = [](const ppmfc::CString& index) {
			ppmfc::CString result = "";
			if (atoi(index) < 500)
				return index;
			if (auto pSectionNewParamTypes = CINI::FAData().GetSection("NewParamTypes"))
			{
				auto atoms3 = STDHelpers::SplitString(CINI::FAData().GetString("NewParamTypes", index), 4);
				result = atoms3[0];
			}
			return result;
		};
	auto isTeam = [](const ppmfc::CString& param)
	{
		return param == "15" || param == "TeamTypes";
	};
	auto teamExists = [](ppmfc::CString team) {
			if (auto pSection = CINIExt::CurrentDocument->GetSection("TeamTypes")) {
				for (auto& pair : pSection->GetEntities()) {
					if (pair.second == team)
						return true;
				}
			}
			return false;
		};

	for (auto& triggerPair : CMapDataExt::Triggers)
	{
		auto& trigger = triggerPair.second;
		int badEvent = -1;
		int badAction = -1;
		for (size_t i = 0; i < trigger->Events.size(); ++i)
		{
			auto& thisEvent = trigger->Events[i];
			auto eventInfos = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("EventsRA2"), thisEvent.EventNum, "MISSING,0,0,0,0,MISSING,0,1,0"), 8);
			FString paramType[2];
			paramType[0] = eventInfos[1];
			paramType[1] = eventInfos[2];
			std::vector<FString> pParamTypes[2];
			pParamTypes[0] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[0], "MISSING,0"));
			pParamTypes[1] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[1], "MISSING,0"));
			FString thisTeam = "-1";
			if (thisEvent.Params[0] == "2")
			{
				if (isTeam(getLoadSectionName(pParamTypes[0][1])))
				{
					thisTeam = thisEvent.Params[1];
					if (!teamExists(thisTeam) && badEvent < 0) badEvent = (int)i;
				}
				if (isTeam(getLoadSectionName(pParamTypes[1][1])))
				{
					thisTeam = thisEvent.Params[2];
					if (!teamExists(thisTeam) && badEvent < 0) badEvent = (int)i;
				}
			}
			else
			{
				if (isTeam(getLoadSectionName(pParamTypes[1][1])))
				{
					thisTeam = thisEvent.Params[1];
					if (!teamExists(thisTeam) && badEvent < 0) badEvent = (int)i;
				}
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
			auto& thisAction = trigger->Actions[actionIndex];
			auto actionInfos = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ActionsRA2"), thisAction.ActionNum, "MISSING,0,0,0,0,0,0,0,0,0,MISSING,0,1,0"), 13);
			FString thisTeam = "-1";
			FString paramType[7];
			for (int i = 0; i < 7; i++)
				paramType[i] = actionInfos[i + 1];

			std::vector<FString> pParamTypes[6];
			for (int i = 0; i < 6; i++)
				pParamTypes[i] = FString::SplitString(CINI::FAData->GetString(ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[i], "MISSING,0"));

			for (int i = 0; i < 6; i++)
			{
				auto& param = pParamTypes[i];
				if (isTeam(getLoadSectionName(param[1])))
				{
					thisTeam = thisAction.Params[i];
					if (!teamExists(thisTeam) && badAction < 0) badAction = (int)actionIndex;
				}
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
