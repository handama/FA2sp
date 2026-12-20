#include "../Helpers/STDHelpers.h"
#include "../ExtraWindow/Common.h"
#include "../ExtraWindow/CNewLocalVariables/CNewLocalVariables.h"
#include "../FA2sp.h"
#include "../ExtraWindow/CNewComboUInputDlg/CNewComboUInputDlg.h"
#include "../Helpers/Translations.h"
#include "../Ext/CMapData/Body.h"
#include "../Ext/CIsoView/Body.h"
#include "../LogicObjects/Store.h"
#include <CInputMessageBox.h>
#include "EditorHost.h"

namespace FScript
{
    namespace
    {
        using Kind = MapObjects::Kind;
        using MapObjects::Objects;

        INISection* Houses(bool countries)
        {
            auto* section = CINIExt::CurrentDocument->GetSection(countries ? "Countries" : "Houses");
            if (section && !section->GetEntities().empty()) return section;
            return CINI::Rules->GetSection("Countries");
        }

        int Count(INISection* section)
        {
            return section ? static_cast<int>(section->GetEntities().size()) : 0;
        }

        std::string HouseAt(INISection* section, int index)
        {
            if (index >= 0 && index < Count(section))
                if (const auto* value = section->GetValueAt(index)) return value->GetString();
            return {};
        }

        void Load(MultimapHelper& data, Arguments p, size_t i)
        {
            if (i < p.size()) ExtraWindow::LoadFrom(data, p[i]);
            else data.AddINI(&CINIExt::CurrentDocument);
        }

        // These two native switches predate the general boolean parser.
        bool Enabled(const std::string& value)
        {
            return _stricmp(value.c_str(), "false") && _stricmp(value.c_str(), "no");
        }

    }

    const FString& EditorHost::Text(const char* key, const char* fallback)
    {
        // Keys are literals. Cache the translated fragments for this run only.
        auto [it, inserted] = labels_.try_emplace(key);
        if (inserted) it->second = Translations::TranslateOrDefault(key, fallback);
        return it->second;
    }

    Result EditorHost::Execute(const Program& program, const std::string& name)
    {
        Result result;
        {
            Logic::Batch batch;
            MapObjects::DisplayBatch display;
            result = Run(program, *this, FString(name) + " " + Text("FScript.Report", "report:") + "\r\n\r\n");
        }
        // UpdateDialogs(FALSE, ...) reloads every image, recreates the object
        // browser and resets the selected house. Instanced rows already publish
        // their own notifications. Only resize and arbitrary INI edits need it.
        if (reload_) CFinalSunDlg::Instance->UpdateDialogs(FALSE, keepPosition_);
        if (variablesChanged_ && ::IsWindowVisible(CNewLocalVariables::GetHandle()))
        {
            ::SendMessage(CNewLocalVariables::GetHandle(), 114514, 0, 0);
            ::SetForegroundWindow(window_);
        }
        if (redraw_ || reload_)
        {
            auto& frame = CFinalSunDlg::Instance->MyViewFrame;
            if (frame.Minimap.m_hWnd) ::InvalidateRect(frame.Minimap.m_hWnd, nullptr, FALSE);
            ::InvalidateRect(frame.pIsoView->m_hWnd, nullptr, FALSE);
        }
        return result;
    }

    void EditorHost::ShowReport(const std::string& text)
    {
        if (displayed_ == text.size()) return;
        // One append per user-visible checkpoint, never one per instruction.
        if (!displayed_) ::SetWindowText(report_, text.c_str());
        else
        {
            ::SendMessage(report_, EM_SETSEL, INT_MAX, INT_MAX);
            ::SendMessage(report_, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str() + displayed_));
        }
        ::SendMessage(report_, EM_SETSEL, INT_MAX, INT_MAX);
        ::SendMessage(report_, EM_SCROLLCARET, 0, 0);
        displayed_ = text.size();
    }

    LoopChoice EditorHost::ConfirmLoop()
    {
        DisableOtherWindowsScope scope(window_);
        const int choice = ::MessageBox(window_,
            Text("FScript.Loop", "This script has exceeded 300 jumps. Yes removes the limit and risks an infinite loop. No asks again after 300 more jumps. Cancel stops the script."),
            Text("FScript.LoopTitle", "Loop limit exceeded"), MB_YESNOCANCEL | MB_DEFBUTTON2 | MB_ICONWARNING);
        return choice == IDYES ? LoopChoice::Continue : choice == IDNO ? LoopChoice::AskAgain : LoopChoice::Cancel;
    }

    std::string EditorHost::Read(Builtin name)
    {
        auto& map = CMapData::Instance();
        switch (name)
        {
        case Builtin::Width: return std::to_string(map.Size.Width);
        case Builtin::Height: return std::to_string(map.Size.Height);
        case Builtin::IsoSize: return std::to_string(map.MapWidthPlusHeight);
        case Builtin::WaypointCount: return std::to_string(Objects(Kind::Waypoint).Size());
        case Builtin::UnitCount: return std::to_string(Objects(Kind::Unit).Size());
        case Builtin::InfantryCount: return std::to_string(Objects(Kind::Infantry).Size());
        case Builtin::StructureCount: return std::to_string(Objects(Kind::Building).Size());
        case Builtin::AircraftCount: return std::to_string(Objects(Kind::Aircraft).Size());
        case Builtin::TerrainCount: return std::to_string(Objects(Kind::Terrain).Size());
        case Builtin::Theater: return CINIExt::CurrentDocument->GetString("Map", "Theater").GetString();
        case Builtin::PlayerCount:
        {
            if (!map.IsMultiOnly()) return "1";
            const auto& pool = Objects(Kind::Waypoint);
            int count = 0;
            for (int slot : pool.Ordered())
            {
                if (count == 8 || pool.At(slot)->KeyNumber != count) break;
                ++count;
            }
            return std::to_string(count);
        }
        case Builtin::CountriesCount:
        case Builtin::HousesCount: return std::to_string(Count(Houses(name == Builtin::CountriesCount)));
        default: return {};
        }
    }

    void EditorHost::Invoke(Context& context, Op code, Arguments p)
    {
        switch (code)
        {
        case Op::AskContinue: case Op::Message: case Op::Ask:
        case Op::UInputGetInteger: case Op::UInputGetString: case Op::UInputGetHouse:
        case Op::UInputGetCountry: case Op::UInputGetTag: case Op::UInputGetTrigger:
        case Op::UInputSelect:
        case Op::AllowAdd: case Op::AllowDelete: case Op::SetSafeMode: case Op::Resize:
            Input(context, code, p);
            break;
        case Op::GetIniKey: case Op::SetIniKey: case Op::GetHouse: case Op::GetCountry:
        case Op::AddTrigger: case Op::AddTag: case Op::AddAITrigger:
        case Op::GetAvailableIndex: case Op::KeyExists: case Op::SectionExists:
        case Op::GetAvailableKey: case Op::GetKeyAt: case Op::GetValueAt:
            Ini(context, code, p);
            break;
        case Op::RequiresMP: case Op::RequiresSP:
            if ((code == Op::RequiresMP) != CMapData::Instance->IsMultiOnly())
            {
                context.Fail(code == Op::RequiresMP
                    ? Text("FScript.MP", "This script requires a multiplayer map.")
                    : Text("FScript.SP", "This script requires a single-player map."));
            }
            break;
        case Op::RequireFA2SPHE:
            context.Print(Text("UserScriptRequireFA2SPHE", "This script requires FA2SP HDM Edition."));
            break;
        case Op::GetTheater: context.Set(p[0], std::to_string(CMapDataExt::CurrentTheaterIndex)); break;
        case Op::WaypointToString: context.Set(p[0], STDHelpers::WaypointToString(atoi(p[1].c_str())).GetString()); break;
        case Op::StringToWaypoint: context.Set(p[0], STDHelpers::StringToWaypointStr(p[1])); break;
        case Op::PlaceTileAt: case Op::IsCoordInMap: case Op::GetCellInfo:
        case Op::SetHeightAt: case Op::DeleteSmudge: case Op::SetOverlay: case Op::SetOverlayData:
        case Op::HideTileAt: case Op::HideTileSet: case Op::HideTileIndex:
        case Op::MultiSelectTileAt: case Op::MultiSelectTileSet: case Op::MultiSelectTileIndex:
            Tile(context, code, p);
            break;
        default: Object(context, code, p); break;
        }
    }

    void EditorHost::Input(Context& context, Op code, Arguments p)
    {
        // The only script operations with a nested message loop. Keep the
        // document fixed even when other modeless editors or Lua are open.
        DisableOtherWindowsScope scope(window_);
        if (context.AutoUpdate) ShowReport(context.Output.Report);
        auto& map = CMapData::Instance();
        auto request = [&](const FString& title, const FString& message, const std::string& reason) {
            const std::string body = message + "\n\n" + reason.c_str() + "\n\n" + title;
            return ::MessageBox(window_, body.c_str(), title, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES;
        };
        switch (code)
        {
        case Op::AskContinue:
            if (::MessageBox(window_, p[0].c_str(), Text("FScript.Continue", "Continue?"), MB_YESNO) != IDYES)
                context.Cancel();
            break;
        case Op::Message:
            ::MessageBox(window_, p[0].c_str(), p[1].c_str(), MB_OK);
            break;
        case Op::Ask:
            context.Set(p[0], ::MessageBox(window_, p[1].c_str(), p[2].c_str(), MB_YESNO) == IDYES ? "1" : "0");
            break;
        case Op::AllowAdd:
            if (request(Text("FScript.AllowAdd", "Allow adding objects?"),
                Text("FScript.AddReason", "This script wants to add objects or triggers. This may damage your map. Reason given by the script:"), p[0]))
                context.AddAllowed = true;
            break;
        case Op::AllowDelete:
            if (request(Text("FScript.AllowDelete", "Allow deleting objects?"),
                Text("FScript.DeleteReason", "This script wants to delete objects or triggers. This may damage your map. Reason given by the script:"), p[0]))
                context.DeleteAllowed = true;
            break;
        case Op::SetSafeMode:
        {
            const bool enable = Enabled(p[0]);
            if (!enable && !request(Text("FScript.DisableProtection", "Disable INI protection?"),
                Text("FScript.ProtectionReason", "This script wants to write directly to your map INI. This may damage your map. Reason given by the script:"), p[1])) break;
            context.SafeMode = enable;
            context.Print(enable ? Text("FScript.Protected", "INI protection enabled")
                : Text("FScript.Unprotected", "INI protection disabled"));
            break;
        }
        case Op::Resize:
        {
            if (::MessageBox(window_, Text("FScript.Resize", "This script wants to resize the map. Resize map?"),
                Text("FScript.ResizeTitle", "Resize map?"), MB_YESNO | MB_DEFBUTTON2) != IDYES) break;
            const int w = atoi(p[2].c_str()), h = atoi(p[3].c_str());
            if (w <= 0 || h <= 0 || w > 200 || h > 200)
                return context.Fail(Text("FScript.BadSize", "Invalid map dimensions."));
            MapObjects::DisplayBatch::Flush(); // cell indices change with the map width
            map.ResizeMap(atoi(p[0].c_str()), atoi(p[1].c_str()), w, h);
            keepPosition_ = false;
            reload_ = true;
            break;
        }
        case Op::UInputGetInteger: case Op::UInputGetString:
        {
            const bool integer = code == Op::UInputGetInteger;
            for (;;)
            {
                auto value = CInputMessageBox::GetString(p[1].c_str(), integer
                    ? Text("FScript.Integer", "Enter Integer") : Text("FScript.String", "Enter String"));
                if (value.IsEmpty()) return context.Cancel();
                const int n = atoi(value);
                if (integer && ((!p[2].empty() && n < atoi(p[2].c_str())) ||
                    (!p[3].empty() && n > atoi(p[3].c_str())))) continue;
                context.Set(p[0], integer ? std::to_string(n) : value.GetString());
                break;
            }
            break;
        }
        default:
        {
            CNewComboUInputDlg dlg;
            dlg.m_type = COMBOUINPUT_ALL_CUSTOM;
            dlg.m_Caption = p[1];
            std::vector<std::string> ids;
            if (code == Op::UInputSelect)
            {
                dlg.m_type = COMBOUINPUT_MANUAL;
                dlg.m_Section = p[2];
                Load(dlg.mmh, p, 4);
                if (p.size() > 4) dlg.LoadFrom = atoi(p[4].c_str());
                dlg.ReadValue = p.size() <= 5 || !IsTrue(p[5]);
                dlg.LoadValueAsName = p.size() > 6 && IsTrue(p[6]);
                dlg.UseStrictOrder = p.size() > 7 && IsTrue(p[7]);
            }
            else if (code == Op::UInputGetHouse || code == Op::UInputGetCountry)
            {
                auto* section = Houses(code == Op::UInputGetCountry);
                for (int i = 0; i < Count(section); ++i)
                {
                    auto id = HouseAt(section, i);
                    if (id.empty() || id == "GDI" || id == "Nod") continue;
                    dlg.m_CustomStrings.push_back(Translations::ParseHouseName(id, true));
                    ids.push_back(std::move(id));
                }
            }
            else
            {
                const bool trigger = code == Op::UInputGetTrigger;
                for (const auto& item : Logic::Current().ListedRows(trigger ? Logic::Kind::Trigger : Logic::Kind::Tag))
                {
                    dlg.m_CustomStrings.push_back(trigger ? item->DisplayName : item->ID + " " + item->Name);
                    ids.push_back(item->ID);
                }
            }
            dlg.DoModal();
            // Custom rows are in insertion order. A translated display name
            // can contain spaces or be shared by more than one object.
            if (code == Op::UInputSelect) context.Set(p[0], dlg.m_Combo);
            else
            {
                const auto index = static_cast<size_t>(dlg.SelectedIndex);
                context.Set(p[0], index < ids.size() ? ids[index] : std::string{});
            }
            break;
        }
        }
    }

    void EditorHost::Ini(Context& context, Op code, Arguments p)
    {
        auto& ini = CINIExt::CurrentDocument();
        auto set = [&](const std::string& value) { context.Set(p[0], value); };
        switch (code)
        {
        case Op::GetIniKey:
        case Op::KeyExists:
        {
            if (code == Op::GetIniKey && p.size() <= 4)
            {
                set(ini.GetString(p[1].c_str(), p[2].c_str()).GetString());
                break;
            }
            MultimapHelper data;
            Load(data, p, 4);
            auto* value = data.TryGetString(p[1].c_str(), p[2].c_str());
            if (code == Op::KeyExists) set(value ? "1" : "0");
            else
            {
                FString copy = value ? value->GetString() : "";
                copy.Trim();
                set(copy);
            }
            break;
        }
        case Op::SectionExists:
        {
            MultimapHelper data;
            Load(data, p, 3);
            set(data.GetSection(p[1].c_str()).empty() ? "0" : "1");
            break;
        }
        case Op::SetIniKey:
            if (context.SafeMode) break;
            ini.WriteString(p[0].c_str(), p[1].c_str(), p[2].c_str());
            context.Print(p[0] + "->" + p[1] + " " + Text("FScript.SetTo", "set to").c_str() + " \"" + p[2] + "\"");
            if (p[0] == "VariableNames") variablesChanged_ = true;
            else if (MapObjects::SectionKind(p[0]) != Kind::Count || Logic::Active().Manages(p[0].c_str()))
                redraw_ = true;
            else reload_ = true;
            break;
        case Op::GetHouse:
        case Op::GetCountry:
            set(HouseAt(Houses(code == Op::GetCountry), atoi(p[1].c_str())));
            break;
        case Op::GetAvailableIndex:
            set(CMapDataExt::GetAvailableIndex().GetString());
            break;
        case Op::GetAvailableKey:
            set(CINI::GetAvailableKey(p[1].c_str()).GetString());
            break;
        case Op::GetKeyAt:
        case Op::GetValueAt:
        {
            const int index = atoi(p[2].c_str());
            const int load = p.size() > 4 ? atoi(p[4].c_str()) : 0;
            const bool key = code == Op::GetKeyAt;
            if (index < 0) break;
            const auto* section = p[1].c_str();
            if (load == 1 || load == 2)
            {
                auto& source = load == 1 ? Variables::Rules : Variables::RulesMap;
                const auto value = key ? source.GetKeyAt(section, index) : source.GetValueAt(section, index);
                if (!value.IsEmpty()) set(value.GetString());
            }
            else
            {
                auto* source = ini.GetSection(section);
                if (index >= Count(source)) break;
                if (auto* value = key ? source->GetKeyAt(index) : source->GetValueAt(index)) set(value->GetString());
            }
            break;
        }
        case Op::AddTrigger:
        case Op::AddTag:
        case Op::AddAITrigger:
        {
            if (!context.AddAllowed) break;
            const FString id = CMapDataExt::GetAvailableIndex();
            if (!p[0].empty()) set(id);
            FString type, name;
            if (code == Op::AddTrigger)
            {
                type = Text("FScript.Trigger", "Trigger");
                name = Field(p[1], 2);
                ini.WriteString("Triggers", id, p[1].c_str());
                ini.WriteString("Events", id, p[2].c_str());
                ini.WriteString("Actions", id, p[3].c_str());
                if (Enabled(p[4]))
                {
                    const FString tag = "0," + name + "," + id;
                    ini.WriteString("Tags", CMapDataExt::GetAvailableIndex(), tag);
                }
            }
            else
            {
                const bool tag = code == Op::AddTag;
                type = tag ? FString("Tag") : Text("FScript.AITrigger", "AI Trigger");
                name = Field(p[1], tag ? 1 : 0);
                ini.WriteString(tag ? "Tags" : "AITriggerTypes", id, p[1].c_str());
            }
            context.Print(type + " " + FString(name) + " " + Text("FScript.Added", "added"));
            redraw_ = true;
            break;
        }
        }
    }
}
