#include "CCsfEditor.h"
#include "CsfTriggerTarget.h"
#include "CsfListOrder.h"
#include "CsfFileState.h"
#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/MultimapHelper.h"
#include "../Common.h"

#include <CLoading.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CMapData/Body.h"
#include "../CObjectSearch/CObjectSearch.h"
#include "../CSearhReference/CSearhReference.h"
#include "../CNewTrigger/CNewTrigger.h"
#include "../../Miscs/StringtableLoader.h"
#include "../../Miscs/DialogStyle.h"
#include "../../Ext/CFinalSunApp/Body.h"


#include "../../Helpers/ReferenceParameters.h"
#include "../../Helpers/Helper.h"
#include "../../Miscs/Hooks.INI.h"
#include <CFinalSunApp.h>
#include <commdlg.h>
#include <filesystem>
#include "../../Miscs/CsfStorage.h"

namespace
{
    using UI = CCsfEditor;
    using File = StringtableLoader::File;
    namespace fs = std::filesystem;
    struct WorkingFile : File
    {
        bool dirty = false;
        bool detached = false;
        Csf::EditState edits;

        void updateDirty(size_t edited = std::string::npos)
        {
            dirty = original.empty() || edits.Changed(data, edited);
        }
    };
    using Row = Csf::ListRow;
    Csf::ListOrder displayOrder;
    using Reference = UI::Reference;
    std::map<std::string, std::vector<Reference>> references;
    std::vector<WorkingFile> files;
    std::vector<Row> rows;
    // Sorted label indices survive searches and selection changes. Only the
    // merged view and the most recently selected file need to be retained.
    std::vector<Row> mergedRows, fileRows;
    int indexedFile = -1;
    bool mergedValid = false;

    void invalidateIndex()
    {
        mergedValid = false;
        indexedFile = -1;
    }
    int selected = -1;
    unsigned revision = 0;
    bool refreshing = false;
    bool followingSelection = false;
    HWND dialog;
    HWND sourceTip;
    std::string sourceDetails;
    int listWidth = 0;

    void fitColumns(HWND list)
    {
        RECT rc{};
        GetClientRect(list, &rc);
        if (rc.right <= 0 || listWidth == rc.right) return;
        listWidth = rc.right;
        const int label = MulDiv(listWidth, 20, 100);
        const int file = MulDiv(listWidth, 21, 100);
        const int refs = MulDiv(listWidth, 11, 100);
        ListView_SetColumnWidth(list, 0, label);
        ListView_SetColumnWidth(list, 1, listWidth - label - file - refs);
        ListView_SetColumnWidth(list, 2, file);
        ListView_SetColumnWidth(list, 3, refs);
    }

    std::string tr(const char* key, const char* fallback)
    {
        return Translations::TranslateOrDefault(key, fallback).c_str();
    }


    HWND control(int id) { return GetDlgItem(dialog, id); }
    int filter()
    {
        auto combo = control(UI::SelectedCSF);
        int row = SendMessage(combo, CB_GETCURSEL, 0, 0);
        return row <= 0 ? -1 : static_cast<int>(SendMessage(combo, CB_GETITEMDATA, row, 0));
    }
    int current() { return selected < 0 ? filter() : rows[selected].file; }
    bool writable(int index) { return index >= 0 && index < files.size(); }
    bool checked(int id) { return IsDlgButtonChecked(dialog, id) == BST_CHECKED; }
    int prompt(const std::string& message, UINT flags = MB_ICONWARNING)
    {
        return MessageBox(dialog, message.c_str(), tr("CsfEditorTitle", "CSF Editor").c_str(), flags);
    }

    // Re-enumerate live data for renames. Never retain trigger or INI pointers across map changes.
    void scan(const std::string& oldKey = {}, const std::string& replacement = {})
    {
        references.clear();
        auto record = [&](FString value, Reference reference) {
            value.Trim();
            auto key = Csf::Key(value.c_str());
            if (key.empty() || key.starts_with("nostr:") || key == "<none>")
                return false;
            const bool rename = !reference.indirect && key == oldKey;
            references[key].push_back(std::move(reference));
            return rename;
        };
        ReferenceParameters parameters(CINI::FAData(), ExtraWindow::GetTranslatedSectionName);
        std::vector<std::shared_ptr<Trigger>> changedTriggers;
        for (auto& [id, trigger] : CMapDataExt::Triggers())
        {
            bool changed = false;
            auto visit = [&](FString& value, Reference::Kind kind, int index) {
                if (record(value, {trigger->ID.c_str(), {}, false, kind, index}))
                {
                    value = replacement.c_str();
                    changed = true;
                }
            };
            int index = 0;
            for (auto& action : trigger->Actions)
            {
                auto& desc = parameters.GetAction(action.ActionNum);
                for (int i = 0; i < 6; ++i)
                    if (desc.params[i] == ReferenceParameters::Kind::Csf)
                        visit(action.Params[i], Reference::Kind::Action, index);
                ++index;
            }
            index = 0;
            for (auto& event : trigger->Events)
            {
                auto& types = parameters.GetEvent(event.EventNum);
                const bool two = event.Params[0] == "2";
                for (int i = two ? 0 : 1; i < 2; ++i)
                    if (types[i] == ReferenceParameters::Kind::Csf)
                        visit(event.Params[two ? i + 1 : 1], Reference::Kind::Event, index);
                ++index;
            }
            if (changed)
                changedTriggers.push_back(trigger);
        }
        for (auto& trigger : changedTriggers)
            trigger->Save();

        std::vector<std::pair<std::string, std::string>> changes;
        for (auto& [name, section] : CINIExt::CurrentDocument->Dict)
        {
            if (!_stricmp(name.GetString(), "Basic"))
            {
                for (auto field : {"Name", "Briefing", "LoadBriefing", "LSLoadMessage", "LSLoadBriefing", "LSLoadBriefingShort"})
                    if (auto value = section.TryGetString(field))
                    {
                        // Basic.Name may be a literal map title.
                        const auto key = Csf::Key(value->GetString());
                        if ((!strcmp(field, "Name") || !strcmp(field, "Briefing")) &&
                            !UI::CurrentCSFMap.contains(key.c_str()) &&
                            (key.find(':') == key.npos || key.find(' ') != key.npos))
                            continue;
                        if (record(*value, {name.GetString(), std::string("[Basic] ") + field}))
                            changes.emplace_back(name.GetString(), field);
                    }
            }
            for (const char* field : {"UIName", "UIDescription", "SW.Name", "SW.Description",
                "Message.Launch", "Message.Ready", "Message.Detected", "Message.Activate", "Message.Abort",
                "Message.CannotFire", "Message.InsufficientFunds", "Message.Impatient", "Message.SelectTarget"})
                if (auto value = section.TryGetString(field))
                    if (record(*value, {name.GetString(), std::string("[") + name.GetString() + "] " + field}))
                        changes.emplace_back(name.GetString(), field);
        }
        for (auto& [name, field] : changes)
            CINIExt::CurrentDocument->WriteString(name.c_str(), field.c_str(), replacement.c_str());

        if (!checked(UI::Objects)) return;
        for (auto& pool : MapObjects::Current())
            if (MapObjects::IsTechno(pool.Type()) || pool.Type() == MapObjects::Kind::Terrain)
                for (int slot : pool.Ordered())
                    if (auto obj = pool.At(slot))
                    {
                        for (auto type : {&obj->TypeID, &obj->Upgrade1, &obj->Upgrade2, &obj->Upgrade3})
                        {
                            if (type->empty() || *type == "None")
                                continue;
                            auto label = Variables::RulesMap.GetString(*type, "UIName", "");
                            if (!label.IsEmpty())
                                record(label, {type->c_str(), std::string("[") + type->c_str() + "] UIName (" +
                                    std::to_string(obj->X) + ", " + std::to_string(obj->Y) + ")", true});
                        }
                    }
    }

    int countRefs(const std::string& key)
    {
        auto it = references.find(key);
        if (it == references.end())
            return 0;
        if (checked(UI::Objects))
            return it->second.size();
        return std::count_if(it->second.begin(), it->second.end(), [](auto& r) { return !r.indirect; });
    }

    void updateSortArrow(HWND list)
    {
        auto header = ListView_GetHeader(list);
        for (int i = 0; i < Header_GetItemCount(header); ++i)
        {
            HDITEM item{};
            item.mask = HDI_FORMAT;
            if (!Header_GetItem(header, i, &item)) continue;
            item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
            if (i == displayOrder.column)
                item.fmt |= displayOrder.descending ? HDF_SORTDOWN : HDF_SORTUP;
            Header_SetItem(header, i, &item);
        }
        InvalidateRect(header, nullptr, FALSE);
    }

    void reorderVisibleRows(HWND list)
    {
        // Preserve the RichEdit selection, undo stack and pending changes when
        // moving the selected row in this owner-data list.
        TempValueHolder<bool> guard(refreshing, true);
        selected = displayOrder.Apply(rows, files, selected, countRefs);
        ListView_SetItemState(list, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_SetSelectionMark(list, selected);
        if (selected >= 0)
        {
            ListView_SetItemState(list, selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            ListView_EnsureVisible(list, selected, FALSE);
        }
        InvalidateRect(list, nullptr, FALSE);
    }

    std::string destination(const WorkingFile& f)
    {
        return f.path.empty() ? std::string(CFinalSunApp::FilePath()) + f.name : f.path;
    }

    int pending()
    {
        return std::count_if(files.begin(), files.end(), [](auto& f) { return f.dirty; });
    }

    void status()
    {
        int i = current();
        bool edit = writable(i);
        EnableWindow(control(UI::Save), edit && files[i].dirty);
        EnableWindow(control(UI::SaveAs), edit);
        EnableWindow(control(UI::SaveAll), pending() != 0);
        EnableWindow(control(UI::Rename), edit && selected >= 0);
        EnableWindow(control(UI::Delete), edit && selected >= 0);
        EnableWindow(control(UI::Clone), selected >= 0 && i >= 0 && edit);
        EnableWindow(control(UI::References), selected >= 0 && countRefs(rows[selected].key));
        EnableWindow(control(UI::Apply), selected >= 0 && i >= 0);
        SendMessage(control(UI::CSFEditor), EM_SETREADONLY, !edit || selected < 0, 0);
        std::string info;
        if (i >= 0)
        {
            auto& f = files[i];
            info = f.archive.empty() ? destination(f) : f.archive + " > " + f.name;
            if (!f.archive.empty())
                info += "\r\n" + tr("CsfDestination", "Save to") + "  " + destination(f);
            if (f.dirty)
                info = "* " + info;
        }
        sourceDetails = std::move(info);
        const auto shortPath = sourceDetails.substr(0, sourceDetails.find('\r'));
        SetDlgItemText(dialog, UI::Source, shortPath.c_str());
        auto summary = tr("CsfRows", "Labels") + "  " + std::to_string(rows.size()) + "     " +
            tr("CsfPending", "Unsaved files") + "  " + std::to_string(pending());
        SetDlgItemText(dialog, UI::Status, summary.c_str());
    }

    void populate(int index = -1)
    {
        invalidateIndex();
        auto combo = control(UI::SelectedCSF);
        SendMessage(combo, CB_RESETCONTENT, 0, 0);
        SendMessage(combo, CB_ADDSTRING, 0, (LPARAM)tr("CsfAll", "All files").c_str());
        int selectedRow = 0;
        for (int i : Csf::Priority(files))
        {
            int row = SendMessage(combo, CB_ADDSTRING, 0, (LPARAM)files[i].name.c_str());
            SendMessage(combo, CB_SETITEMDATA, row, i);
            if (index == i) selectedRow = row;
        }
        SendMessage(combo, CB_SETCURSEL, selectedRow, 0);
    }

    void clearRows()
    {
        refreshing = true;
        selected = -1;
        rows.clear();
        ListView_SetItemCount(control(UI::CSFViewer), 0);
        refreshing = false;
    }

    void loadSession()
    {
        clearRows();
        files.clear();
        files.reserve(StringtableLoader::Files.size());
        for (auto& file : StringtableLoader::Files)
        {
            auto& working = files.emplace_back(WorkingFile{file});
            // Pin the extraction target even if the host switches game directories.
            if (!working.archive.empty())
                working.path = destination(working);
        }
        revision = StringtableLoader::Revision;
        populate();
    }

    void refreshHost()
    {
        CFinalSunDlg::LastSucceededOperation = 9;
        StringtableLoader::CSFFiles_Stringtable.clear();
        StringtableLoader::LoadCSFFiles();
        revision = StringtableLoader::Revision;
        if (auto view = (CViewObjectsExt*)CFinalSunDlg::Instance->MyViewFrame.pViewObjects)
            view->Redraw();
        for (auto& trigger : CNewTrigger::Instance)
            if (IsWindowVisible(trigger.GetHandle()))
                trigger.OnSelchangeActionListbox(false);
    }

    bool samePath(const std::string& a, const std::string& b);

    bool choosePath(std::string& path)
    {
        char buffer[MAX_PATH]{};
        if (path.size() >= sizeof(buffer))
            return false;
        const fs::path suggested(path);
        const auto directory = suggested.parent_path().string();
        strcpy_s(buffer, suggested.filename().string().c_str());
        OPENFILENAMEA ofn{sizeof(ofn)};
        ofn.hwndOwner = dialog;
        ofn.lpstrFilter = "CSF (*.csf)\0*.csf\0LLF (*.llf)\0*.llf\0ECS (*.ecs)\0*.ecs\0INI (*.ini)\0*.ini\0";
        auto type = Csf::FileFormat(path);
        if (type == Csf::Format::Unknown) type = Csf::Format::Binary;
        static constexpr const char* extensions[] = {"csf", "llf", "ecs", "ini"};
        ofn.nFilterIndex = static_cast<DWORD>(type) + 1;
        ofn.lpstrInitialDir = directory.empty() ? nullptr : directory.c_str();
        ofn.lpstrFile = buffer;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = extensions[ofn.nFilterIndex - 1];
        ofn.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_OVERWRITEPROMPT;
        // The native picker scope suspends FA2's forced theme for the entire dialog.
        if (!DarkTheme::MyGetSaveFileNameA(&ofn))
            return false;
        path = buffer;
        if (Csf::FileFormat(path) == Csf::Format::Unknown)
        {
            prompt(tr("CsfBadPath", "Select a CSF, LLF, ECS or INI file."));
            return false;
        }
        return true;
    }

    bool samePath(const std::string& a, const std::string& b)
    {
        return !_stricmp(fs::path(a).lexically_normal().string().c_str(), fs::path(b).lexically_normal().string().c_str());
    }

    bool available(const std::string& path, int except)
    {
        for (int i = 0; i < files.size(); ++i)
            if (i != except && samePath(path, destination(files[i])))
            {
                prompt(tr("CsfInUse", "That file is already open.") + "\n" + path);
                return false;
            }
        return true;
    }

    bool save(int index, bool saveAs)
    {
        if (!writable(index) || (!saveAs && !files[index].dirty))
            return false;
        auto& file = files[index];
        auto path = destination(file);
        if (saveAs && (!choosePath(path) || !available(path, index)))
            return false;
        bool copy = !samePath(path, destination(file));
        bool exists = GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        if (!copy && (exists || !file.original.empty()) &&
            (!file.archive.empty() ? exists : !Csf::Matches(path, file.original)))
        {
            if (prompt(tr("CsfConflict", "The target has changed. Overwrite it?") + "\n" + path,
                MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
                return false;
        }
        const auto source = Csf::FileFormat(file.name);
        auto format = Csf::FileFormat(path);
        if (format == Csf::Format::Unknown) format = Csf::Format::Binary;
        std::string bytes;
        if (format == Csf::Format::Binary)
            bytes = file.data.Encode();
        else
        {
            Csf::Document converted;
            if (source != format)
            {
                // Text formats have one value per label. Never silently discard binary metadata.
                if (std::any_of(file.data.entries.begin(), file.data.entries.end(), [](auto& e) {
                        return e.values.size() > 1 || (!e.values.empty() && e.values.front().extended);
                    }) && prompt(tr("CsfPlainExport", "Export only the first text value of each label?"),
                        MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
                    return false;
                converted = file.data;
                for (auto& e : converted.entries)
                {
                    e.sourceLine = 0;
                    if (!e.values.empty())
                    {
                        auto& text = e.values.front().text;
                        for (auto pos = text.find(L"\r\n"); pos != text.npos; pos = text.find(L"\r\n", pos))
                            text.erase(pos, 1);
                    }
                }
            }
            Csf::TextTable table(format);
            if (!table.Encode(source == format ? file.data : converted,
                source == format ? std::string_view(file.original) : std::string_view{}, bytes))
            {
                prompt(tr("CsfTextError", "This format cannot preserve all labels or text. Save as CSF instead."));
                return false;
            }
        }
        if (!Csf::Write(path, bytes, exists, format))
        {
            prompt(tr("CsfWriteError", "Could not save. Try Save as.") + "\n" + path);
            return false;
        }
        // Detached exports can remain open after the engine reload. Refresh original line offsets.
        if (format != Csf::Format::Binary)
            Csf::TextTable::Parse(format, bytes, file.data);
        file.original = std::move(bytes);
        file.name = fs::path(path).filename().string();
        file.path = path;
        file.archive.clear();
        file.edits = {};
        file.dirty = false;
        file.detached = true;
        return true;
    }

    // Reconcile actual load priority after saving, including new stringtableNN files.
    // Keep other pending documents and exports outside the engine search path.
    void reconcile(std::string focus)
    {
        clearRows();
        auto previous = std::move(files);
        refreshHost();
        loadSession();
        for (auto& file : previous)
        {
            if (!file.dirty && !file.detached)
                continue;
            auto it = std::find_if(files.begin(), files.end(), [&](auto& f) {
                return samePath(destination(f), destination(file));
            });
            if (it == files.end())
            {
                if (!file.dirty && !focus.empty() && samePath(focus, destination(file)))
                    prompt(tr("CsfExternal", "Saved outside the loaded string tables. The game may not load this file.") + "\n" + focus);
                files.push_back(std::move(file));
            }
            else if (file.dirty)
                *it = std::move(file);
        }
        int index = -1;
        for (int i = 0; i < files.size(); ++i)
            if (!focus.empty() && samePath(focus, destination(files[i])))
                index = i;
        populate(index);
    }

    bool saveAll()
    {
        bool ok = true;
        for (int i = 0; i < files.size(); ++i)
            if (files[i].dirty && !save(i, false))
            {
                ok = false;
                break;
            }
        reconcile({});
        return ok;
    }

    bool confirmChanges()
    {
        if (!pending())
            return true;
        switch (prompt(tr("CsfConfirm", "Save changes? No discards all unsaved CSF edits."),
            MB_YESNOCANCEL | MB_ICONQUESTION))
        {
        case IDYES: return saveAll();
        case IDNO: loadSession(); return true;
        default: return false;
        }
    }

    int newFile()
    {
        std::string path;
        for (int i = 0; i < 100; ++i)
        {
            char name[32];
            sprintf_s(name, "stringtable%02d.csf", i);
            path = std::string(CFinalSunApp::FilePath()) + name;
            if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
                std::none_of(files.begin(), files.end(), [&](auto& f) { return !_stricmp(f.name.c_str(), name); }))
                break;
            path.clear();
        }
        if (!choosePath(path) || !available(path, -1))
            return -1;
        auto& f = files.emplace_back();
        f.name = fs::path(path).filename().string();
        f.path = path;
        if (Csf::FileFormat(f.name) == Csf::Format::Binary)
            f.data = Csf::NewDocument(StringtableLoader::Files);
        f.dirty = f.detached = true;
        return files.size() - 1;
    }

    LRESULT CALLBACK OwnerProc(HWND window, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
    {
        if (msg == WM_NCDESTROY)
            RemoveWindowSubclass(window, OwnerProc, id);
        const int command = LOWORD(wp);
        const bool switchMap = msg == WM_COMMAND && (command == 57600 || command == 40001 ||
            command == 40018 || command == 40003 || (command >= 40140 && command < 40149));
        if ((switchMap || msg == WM_CLOSE || msg == WM_DROPFILES) && pending() && IsWindow(dialog))
        {
            bool proceed = confirmChanges();
            SendMessage(dialog, 114516, 0, 0);
            if (!proceed)
            {
                if (msg == WM_DROPFILES)
                    DragFinish(reinterpret_cast<HDROP>(wp));
                return 0;
            }
        }
        return DefSubclassProc(window, msg, wp, lp);
    }

    void showReferences(CFinalSunDlg* parent, const std::string& key, bool follow)
    {
        if (key.empty() || (follow && (!CSearhReference::bFollowActiveWindow || !CSearhReference::GetHandle())))
            return;
        TempValueHolder<bool> following(followingSelection, follow);
        CSearhReference::SetSearchType(CSearhReference::CsfSearch);
        CSearhReference::SetSearchID(key.c_str());
        CSearhReference::SetTriggerCaller(UI::TriggerCaller);
        if (!CSearhReference::GetHandle())
            CSearhReference::Create(parent);
        else
            SendMessage(CSearhReference::GetHandle(), follow ? 114515 : 114514, 0, 0);
    }

    struct LabelDialog
    {
        int file;
        std::string label;
        bool rename;

        static INT_PTR CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
        {
            auto combo = GetDlgItem(hwnd, UI::SelectedCSF);
            auto self = reinterpret_cast<LabelDialog*>(GetWindowLongPtr(hwnd, DWLP_USER));
            if (msg == WM_INITDIALOG)
            {
                SetWindowLongPtr(hwnd, DWLP_USER, lp);
                self = reinterpret_cast<LabelDialog*>(lp);
                SetWindowText(hwnd, tr("CsfEditorTitle", "CSF Editor").c_str());
                SetDlgItemText(hwnd, 1012, tr("CsfEditorSetLabelName", "Label").c_str());
                SetDlgItemText(hwnd, 1000, tr("CsfEditorSelectedCsfFile", "CSF file").c_str());
                SetDlgItemText(hwnd, IDOK, tr("CsfOK", "OK").c_str());
                SetDlgItemText(hwnd, IDCANCEL, tr("CsfCancel", "Cancel").c_str());
                SetDlgItemText(hwnd, UI::SetLabel, self->label.c_str());
                int choice = 0;
                for (int i : Csf::Priority(files))
                {
                    int n = SendMessage(combo, CB_ADDSTRING, 0, (LPARAM)files[i].name.c_str());
                    SendMessage(combo, CB_SETITEMDATA, n, i);
                    if (i == self->file)
                        choice = n;
                }
                int n = SendMessage(combo, CB_ADDSTRING, 0, (LPARAM)tr("CsfEditorNewFile", "New file").c_str());
                SendMessage(combo, CB_SETITEMDATA, n, -1);
                SendMessage(combo, CB_SETCURSEL, self->file < 0 ? n : choice, 0);
                EnableWindow(combo, !self->rename);
                return TRUE;
            }
            if (msg == WM_COMMAND && LOWORD(wp) == IDOK)
            {
                char buffer[512];
                GetDlgItemText(hwnd, UI::SetLabel, buffer, sizeof(buffer));
                self->label = buffer;
                auto n = SendMessage(combo, CB_GETCURSEL, 0, 0);
                self->file = SendMessage(combo, CB_GETITEMDATA, n, 0);
                auto key = Csf::Key(self->label);
                if (key.empty() || key.find_first_of(" \t,;\r\n") != std::string::npos ||
                    GetWindowTextLength(GetDlgItem(hwnd, UI::SetLabel)) >= sizeof(buffer) ||
                    (self->file >= 0 && std::any_of(files[self->file].data.entries.begin(),
                        files[self->file].data.entries.end(), [&](auto& e) {
                            return Csf::Key(e.label) == key && !(self->rename && rows[selected].key == key);
                        })))
                {
                    MessageBox(hwnd, tr("CsfInvalid", "Invalid or duplicate label.").c_str(), "CSF", MB_ICONWARNING);
                    return TRUE;
                }
                EndDialog(hwnd, IDOK);
                return TRUE;
            }
            if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL))
            {
                EndDialog(hwnd, IDCANCEL);
                return TRUE;
            }
            return FALSE;
        }
    };
}

HWND CCsfEditor::m_hwnd;
CFinalSunDlg* CCsfEditor::m_parent;

HWND CCsfEditor::hSelectedCSF;
HWND CCsfEditor::hNewFile;
HWND CCsfEditor::hSearch;
HWND CCsfEditor::hAdd;
HWND CCsfEditor::hClone;
HWND CCsfEditor::hDelete;
HWND CCsfEditor::hCSFViewer;
HWND CCsfEditor::hCSFEditor;
HWND CCsfEditor::hSave;
HWND CCsfEditor::hSetLabel;
HWND CCsfEditor::hReload;
HWND CCsfEditor::hApply;
FMap<FString>& CCsfEditor::CurrentCSFMap = StringtableLoader::CSFFiles_Stringtable;
FString CCsfEditor::CurrentSelectedCSF;
FString CCsfEditor::CurrentSelectedCSFApply;
bool CCsfEditor::NeedUpdate = false;
int CCsfEditor::TriggerCaller = 0;
HWND CCsfEditor::TriggerParameter = nullptr;
WNDPROC CCsfEditor::g_pOriginalListViewProc = nullptr;


FString CCsfEditor::m_SearchText;
TransparencyHelper CCsfEditor::m_transparency;

void CCsfEditor::Create(CFinalSunDlg* pWnd)
{
    static HMODULE hModule = LoadLibrary(TEXT("Msftedit.dll"));
    if (!hModule)
    {
        MessageBox(NULL, "Could not load Msftedit.dll", Translations::TranslateOrDefault("Error", "Error"), MB_ICONERROR);
        return;
    }

    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(311),
        pWnd->GetSafeHwnd(),
        CCsfEditor::DlgProc
    );

    if (m_hwnd)
    {
        SetWindowSubclass(pWnd->GetSafeHwnd(), OwnerProc, 311, 0);
        ShowWindow(m_hwnd, SW_SHOW);
    }
    else
    {
        Logger::Error("Failed to create CCsfEditor.\n");
        m_parent = NULL;
        return;
    }
}

void CCsfEditor::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("CsfEditorTitle", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
    {
        HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
        if (Translations::GetTranslationItem(pLabelName, buffer))
            SetWindowText(hTarget, buffer);
    };

    Translate(1000, "CsfEditorSelectedCsfFile");
    Translate(1002, "CsfEditorNewFile");
    Translate(1003, "CsfEditorSearchLabelText");
    Translate(1005, "CsfEditorAdd");
    Translate(1006, "CsfEditorClone");
    Translate(1007, "CsfEditorDelete");
    Translate(MapOnly, "CsfMapOnly");
    Translate(Objects, "CsfObjects");
    Translate(References, "SearchReferenceTitle");
    Translate(Rename, "CsfRename");
    Translate(SaveAs, "CsfSaveAs");
    Translate(SaveAll, "CsfSaveAll");

    Translate(1011, "CsfEditorSave");
    Translate(1012, "CsfEditorSetLabelName");
    Translate(1015, "CsfEditorReload");
    Translate(1016, "CsfEditorApply");

    hSelectedCSF = GetDlgItem(hWnd, Controls::SelectedCSF);
    hNewFile = GetDlgItem(hWnd, Controls::NewFile);
    hSearch = GetDlgItem(hWnd, Controls::Search);
    hAdd = GetDlgItem(hWnd, Controls::Add);
    hClone = GetDlgItem(hWnd, Controls::Clone);
    hDelete = GetDlgItem(hWnd, Controls::Delete);
    hCSFViewer = GetDlgItem(hWnd, Controls::CSFViewer);
    hCSFEditor = GetDlgItem(hWnd, Controls::CSFEditor);
    hSave = GetDlgItem(hWnd, Controls::Save);
    hSetLabel = GetDlgItem(hWnd, Controls::SetLabel);
    hReload = GetDlgItem(hWnd, Controls::Reload);
    hApply = GetDlgItem(hWnd, Controls::Apply);

    SetWindowLongPtr(hCSFViewer, GWL_STYLE, GetWindowLongPtr(hCSFViewer, GWL_STYLE) | LVS_OWNERDATA);
    SendMessage(hCSFViewer, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT);

    sourceTip = CreateWindowEx(WS_EX_TOPMOST, TOOLTIPS_CLASS, nullptr,
        WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, hWnd, nullptr,
        static_cast<HINSTANCE>(FA2sp::hInstance), nullptr);
    TOOLINFO tool{sizeof(tool)};
    tool.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
    tool.hwnd = hWnd;
    tool.uId = reinterpret_cast<UINT_PTR>(control(Source));
    tool.lpszText = LPSTR_TEXTCALLBACK;
    SendMessage(sourceTip, TTM_ADDTOOL, 0, (LPARAM)&tool);
    SendMessage(sourceTip, TTM_SETMAXTIPWIDTH, 0, 640);

    listWidth = 0;
    auto column = [&](int index, const char* name, const char* fallback) {
        auto text = tr(name, fallback);
        LVCOLUMN col{};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        col.iSubItem = index;
        col.pszText = text.data();
        col.cx = 0;
        ListView_InsertColumn(hCSFViewer, index, &col);
    };
    column(0, "CsfEditorColumnLabel", "Label");
    column(1, "CsfEditorColumnText", "Text");
    column(2, "CsfFile", "File");
    column(3, "CsfCount", "Refs");
    ListView_SetUnicodeFormat(hCSFViewer, TRUE);
    updateSortArrow(hCSFViewer);
    // CSF stores plain text. Keep one format for loaded text, IME input and paste.
    SendMessageW(hCSFEditor, EM_SETTEXTMODE, TM_PLAINTEXT | TM_MULTICODEPAGE, 0);
    auto options = SendMessageW(hCSFEditor, EM_GETLANGOPTIONS, 0, 0);
    SendMessageW(hCSFEditor, EM_SETLANGOPTIONS, 0, options & ~IMF_AUTOFONT);
    CHARFORMAT2W format{};
    format.cbSize = sizeof(format);
    SendMessageW(hCSFEditor, EM_GETCHARFORMAT, SCF_DEFAULT, (LPARAM)&format);
    format.dwMask = CFM_SIZE;
    format.yHeight = MulDiv(format.yHeight, 14, 10);
    LOGFONTW font{};
    if (GetObjectW(DarkTheme::GetModernDefaultGUIFont(), sizeof(font), &font) && font.lfFaceName[0])
    {
        format.dwMask |= CFM_FACE | CFM_CHARSET;
        wcscpy_s(format.szFaceName, font.lfFaceName);
        format.bCharSet = font.lfCharSet;
        format.bPitchAndFamily = font.lfPitchAndFamily;
    }
    if (ExtConfigs::EnableDarkMode)
    {
        format.dwMask |= CFM_COLOR;
        format.dwEffects &= ~CFE_AUTOCOLOR;
        format.crTextColor = DarkColors::TextColor;
    }
    SendMessageW(hCSFEditor, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&format);
    SendMessage(hCSFEditor, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    SendMessage(hCSFEditor, EM_SETEVENTMASK, 0, ENM_CHANGE);
    CheckDlgButton(hWnd, MapOnly, BST_CHECKED);
    loadSession();

    g_pOriginalListViewProc = (WNDPROC)GetWindowLongPtr(hCSFViewer, GWLP_WNDPROC);

    if (ExtConfigs::EnableDarkMode)
    {
        ::SendMessage(hCSFEditor, EM_SETBKGNDCOLOR, (WPARAM)FALSE, (LPARAM)RGB(32, 32, 32));
        SetWindowSubclass(hCSFEditor, DarkTheme::EditSubclassProc, 0, 0);
        ::SendMessage(hCSFViewer, LVM_SETTEXTBKCOLOR, 0, RGB(32, 32, 32));
        ::SendMessage(hCSFViewer, LVM_SETTEXTCOLOR, 0, RGB(220, 220, 220));

        DarkTheme::SubclassListViewHeader(hCSFViewer);
        InvalidateRect(hCSFViewer, NULL, TRUE);
    }

    Update(hWnd);
}

void CCsfEditor::Close(HWND& hWnd)
{
    if (confirmChanges())
        ShowWindow(hWnd, SW_HIDE);
    Update(hWnd);
}

std::vector<CCsfEditor::Reference> CCsfEditor::FindReferences(const std::string& key)
{
    // Selection notifications already have a current map scan. Manual refresh and
    // host document notifications still rebuild it.
    if (!followingSelection) scan();
    std::vector<Reference> result;
    if (auto it = references.find(key); it != references.end())
        for (const auto& ref : it->second)
            if (!ref.indirect || checked(Objects))
                result.push_back(ref);
    return result;
}

void CCsfEditor::BuildDisplayData()
{
    selected = -1;
    rows.clear();
    const int index = filter();
    const bool mapOnly = checked(MapOnly);
    const bool objects = checked(Objects);
    const auto less = [](const Row& a, const Row& b) { return a.key < b.key; };
    if (index >= 0 && index != indexedFile)
    {
        fileRows.clear();
        const auto& entries = files[index].data.entries;
        fileRows.reserve(entries.size());
        for (int j = 0; j < entries.size(); ++j)
            fileRows.push_back({index, j, Csf::Key(entries[j].label)});
        std::stable_sort(fileRows.begin(), fileRows.end(), less);
        indexedFile = index;
    }
    if (index < 0 && !mergedValid)
    {
        mergedRows.clear();
        for (int i : Csf::Priority(files))
        {
            const auto& entries = files[i].data.entries;
            for (int j = static_cast<int>(entries.size()) - 1; j >= 0; --j)
                mergedRows.push_back({i, j, Csf::Key(entries[j].label)});
        }
        std::stable_sort(mergedRows.begin(), mergedRows.end(), less);
        mergedRows.erase(std::unique(mergedRows.begin(), mergedRows.end(), [](auto& a, auto& b) {
            return a.key == b.key;
        }), mergedRows.end());
        mergedValid = true;
    }

    LabelMatcher matcher(m_SearchText);
    auto append = [&](const Row& row) {
        if (!m_SearchText.empty() && !matcher.Match(row.key.c_str()) &&
            (row.file < 0 || !matcher.Match(Csf::EncodeString(files[row.file].data.entries[row.entry].Text(), CP_ACP).c_str())))
            return;
        rows.push_back(row);
    };
    const auto& sorted = index < 0 ? mergedRows : fileRows;
    if (!mapOnly && index >= 0)
    {
        for (const auto& row : sorted) append(row);
        return;
    }
    // Map references are already ordered. Merge missing labels in one pass
    // and avoid materializing every string when showing only map references.
    auto it = sorted.begin();
    for (const auto& [key, refs] : references)
    {
        if (!objects && std::none_of(refs.begin(), refs.end(), [](auto& ref) { return !ref.indirect; }))
            continue;
        if (mapOnly)
            it = std::lower_bound(it, sorted.end(), Row{-1, -1, key}, less);
        else
            while (it != sorted.end() && it->key < key) append(*it++);
        if (it != sorted.end() && it->key == key)
        {
            do { append(*it++); } while (it != sorted.end() && it->key == key);
        }
        else if (index < 0)
            append({-1, -1, key});
    }
    if (!mapOnly)
        while (it != sorted.end()) append(*it++);
}

void CCsfEditor::RefreshListView()
{
    refreshing = true;
    if (displayOrder.column != Csf::ListOrder::Label || displayOrder.descending)
        displayOrder.Apply(rows, files, -1, countRefs);
    ListView_SetItemState(hCSFViewer, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_SetItemCount(hCSFViewer, rows.size());
    fitColumns(hCSFViewer);
    InvalidateRect(hCSFViewer, nullptr, TRUE);
    SetWindowTextW(hCSFEditor, L"");
    SetWindowText(hSetLabel, "");
    CurrentSelectedCSFApply.clear();
    refreshing = false;
    status();
}

void CCsfEditor::Update(HWND& hWnd)
{
    if (revision != StringtableLoader::Revision)
    {
        if (!pending())
            loadSession();
        else
        {
            revision = StringtableLoader::Revision;
            if (confirmChanges())
                loadSession();
        }
    }
    scan();
    OnEditchangeSearch();
}

namespace
{
    void selectLabel(const std::string& key)
    {
        for (int i = 0; i < rows.size(); ++i)
            if (rows[i].key == key)
            {
                auto list = control(UI::CSFViewer);
                ListView_SetItemState(list, i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                ListView_EnsureVisible(list, i, FALSE);
                break;
            }
    }

    void textChanged()
    {
        if (refreshing || selected < 0 || !writable(current()))
            return;
        auto editor = control(UI::CSFEditor);
        std::wstring value(GetWindowTextLengthW(editor) + 1, L'\0');
        value.resize(GetWindowTextW(editor, value.data(), value.size()));
        auto& f = files[current()];
        auto& entry = f.data.entries[rows[selected].entry];
        // RichEdit returns CRLF even when the source uses LF.
        if (entry.Text().find(L"\r\n") == std::wstring::npos)
            std::erase(value, L'\r');
        if (entry.Text() == value)
            return;
        const bool wasDirty = f.dirty;
        const auto index = rows[selected].entry;
        f.edits.Edit(f.data)[index].SetText(std::move(value));
        f.updateDirty(index);
        if (wasDirty != f.dirty)
            status();
        ListView_RedrawItems(control(UI::CSFViewer), selected, selected);
    }
}

BOOL CALLBACK CCsfEditor::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
        dialog = hWnd;
        Initialize(hWnd);
        m_transparency.Init(hWnd, "CsfEditorOpacity");
        return TRUE;
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "CsfEditorOpacity"))
            return TRUE;
        int id = LOWORD(wParam), code = HIWORD(wParam);
        if (id == CSFEditor && code == EN_CHANGE)
        {
            textChanged();
            return TRUE;
        }
        if ((id == Search && code == EN_CHANGE) || (id == SelectedCSF && code == CBN_SELCHANGE))
        {
            OnEditchangeSearch();
            return TRUE;
        }
        if (code != BN_CLICKED)
            break;
        int i = current();
        auto key = selected < 0 ? std::string() : rows[selected].key;
        switch (id)
        {
        case IDCANCEL:
            Close(hWnd);
            return TRUE;
        case MapOnly:
            OnEditchangeSearch();
            return TRUE;
        case Objects:
            Update(hWnd);
            return TRUE;
        case Apply:
            OnClickApply();
            return TRUE;
        case References:
            showReferences(m_parent, key, false);
            return TRUE;
        case Reload:
            if (confirmChanges())
            {
                refreshHost();
                loadSession();
            }
            Update(hWnd);
            return TRUE;
        case Save:
        case SaveAs:
            if (save(i, id == SaveAs))
            {
                auto path = destination(files[i]);
                reconcile(path);
                if (filter() >= 0 && !files[filter()].detached)
                {
                    auto it = CurrentCSFMap.find(key.c_str());
                    if (it != CurrentCSFMap.end())
                        for (auto& e : files[filter()].data.entries)
                            if (Csf::Key(e.label) == key && it->second != Csf::EncodeString(e.Text(), CP_ACP).c_str())
                            {
                                prompt(tr("CsfShadow", "Another file overrides this label.") + "\n" + key);
                                break;
                            }
                }
                Update(hWnd);
                selectLabel(key);
            }
            return TRUE;
        case SaveAll:
            saveAll();
            Update(hWnd);
            selectLabel(key);
            return TRUE;
        case NewFile:
            i = newFile();
            if (i < 0)
                return TRUE;
            key.clear();
            break;
        case Delete:
            if (selected < 0 || !writable(i))
                return TRUE;
            scan();
            if (prompt(tr("CsfRemove", "Delete label? Map references will remain.") + "\n" + key +
                "  (" + std::to_string(references[key].size()) + ")", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
                return TRUE;
            invalidateIndex();
            files[i].edits.Edit(files[i].data).erase(files[i].data.entries.begin() + rows[selected].entry);
            files[i].updateDirty();
            Update(hWnd);
            return TRUE;
        case Add:
        case Rename:
        case Clone:
        {
            if (id != Add && (selected < 0 || !writable(i)))
                return TRUE;
            Csf::Entry entry;
            if (id != Add)
                entry = files[i].data.entries[rows[selected].entry];
            else if (selected >= 0 && i < 0)
                entry.label = key;
            int target = i;
            if (id != Rename)
            {
                target = Csf::DefaultTarget(files, [](const auto& f) {
                    const DWORD attributes = GetFileAttributesA(destination(f).c_str());
                    return attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_READONLY);
                });
            }
            LabelDialog request{target, entry.label, id == Rename};
            if (DialogBoxParam(static_cast<HINSTANCE>(FA2sp::hInstance), MAKEINTRESOURCE(899),
                hWnd, LabelDialog::Proc, (LPARAM)&request) != IDOK)
                return TRUE;
            i = request.file;
            if (i < 0 && (i = newFile()) < 0)
                return TRUE;
            auto& entries = files[i].edits.Edit(files[i].data);
            if (id == Rename)
            {
                scan();
                if (key != Csf::Key(request.label) && std::any_of(references[key].begin(), references[key].end(),
                    [](auto& ref) { return !ref.indirect; }))
                {
                    int choice = prompt(tr("CsfSync", "Rename direct map references now? This edits the map separately."),
                        MB_YESNOCANCEL | MB_ICONQUESTION);
                    if (choice == IDCANCEL)
                        return TRUE;
                    if (choice == IDYES)
                        scan(key, request.label);
                }
                entries[rows[selected].entry].label = request.label;
            }
            else if (request.file >= 0 || entries.empty() || Csf::Key(entries.front().label) != Csf::Key(request.label))
            {
                entry.label = request.label;
                entry.sourceLine = 0;
                if (entry.values.empty())
                    entry.SetText({});
                entries.push_back(std::move(entry));
            }
            key = Csf::Key(request.label);
            files[i].updateDirty();
            break;
        }
        default:
            return FALSE;
        }
        populate(i);
        CheckDlgButton(hWnd, MapOnly, BST_UNCHECKED);
        SetWindowText(hSearch, "");
        Update(hWnd);
        selectLabel(key);
        SetFocus(hCSFEditor);
        return TRUE;
    }
    case WM_NOTIFY:
    {
        auto header = reinterpret_cast<NMHDR*>(lParam);
        if (header->hwndFrom == sourceTip && header->code == TTN_GETDISPINFOA)
        {
            reinterpret_cast<NMTTDISPINFOA*>(lParam)->lpszText = sourceDetails.data();
            return TRUE;
        }
        if (header->idFrom != CSFViewer)
            break;
        if (header->code == LVN_COLUMNCLICK)
        {
            int column = reinterpret_cast<NMLISTVIEW*>(header)->iSubItem;
            if (column >= Csf::ListOrder::Label && column <= Csf::ListOrder::References)
            {
                displayOrder.Click(column);
                updateSortArrow(hCSFViewer);
                reorderVisibleRows(hCSFViewer);
            }
            return TRUE;
        }
        if (header->code == LVN_GETDISPINFOA || header->code == LVN_GETDISPINFOW)
        {
            auto& item = reinterpret_cast<NMLVDISPINFOA*>(lParam)->item;
            if (!(item.mask & LVIF_TEXT) || item.iItem < 0 || item.iItem >= rows.size())
                return TRUE;
            auto& row = rows[item.iItem];
            auto entry = row.file < 0 ? nullptr : &files[row.file].data.entries[row.entry];
            std::string value;
            switch (item.iSubItem)
            {
            case 0: value = entry ? entry->label : row.key; break;
            case 1:
                if (entry && header->code == LVN_GETDISPINFOW)
                {
                    lstrcpynW(reinterpret_cast<LPWSTR>(item.pszText), entry->Text().c_str(), item.cchTextMax);
                    return TRUE;
                }
                value = entry ? Csf::EncodeString(entry->Text(), CP_ACP) : tr("CsfMissing", "<Missing>");
                break;
            case 2: value = entry ? files[row.file].name : "-"; break;
            case 3: value = std::to_string(countRefs(row.key)); break;
            }
            if (header->code == LVN_GETDISPINFOW)
                MultiByteToWideChar(CP_ACP, 0, value.c_str(), -1, reinterpret_cast<LPWSTR>(item.pszText), item.cchTextMax);
            else
                lstrcpynA(item.pszText, value.c_str(), item.cchTextMax);
            return TRUE;
        }
        if (header->code == NM_CUSTOMDRAW)
        {
            auto draw = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
            auto index = draw->nmcd.dwItemSpec;
            if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT && index < rows.size() && rows[index].file < 0)
                draw->clrText = RGB(220, 76, 68);
            SetWindowLongPtr(hWnd, DWLP_MSGRESULT, draw->nmcd.dwDrawStage == CDDS_PREPAINT
                ? CDRF_NOTIFYITEMDRAW : CDRF_DODEFAULT);
            return TRUE;
        }
        if (header->code == LVN_ITEMCHANGED && !refreshing)
            OnViewerSelectedChange(header);
        else if (header->code == NM_DBLCLK && selected >= 0)
        {
            if (current() < 0)
                SendMessage(hWnd, WM_COMMAND, Add, 0);
            else
                OnClickApply();
        }
        break;
    }
    case WM_CLOSE:
        Close(hWnd);
        return TRUE;
    case 114514:
        Update(hWnd);
        SetWindowPos(hWnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        return TRUE;
    case 114515:
        if (!CurrentSelectedCSF.empty())
        {
            SendMessage(hSelectedCSF, CB_SETCURSEL, 0, 0);
            CheckDlgButton(hWnd, MapOnly, BST_UNCHECKED);
            if (GetWindowTextLength(hSearch))
                SetWindowText(hSearch, "");
            else
                OnEditchangeSearch();
            selectLabel(Csf::Key(CurrentSelectedCSF));
            SetFocus(hCSFViewer);
        }
        CurrentSelectedCSF.clear();
        return TRUE;
    case 114516:
        Update(hWnd);
        return TRUE;
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "CsfEditorOpacity"))
            return TRUE;
    }
    return FALSE;
}

void CCsfEditor::OnViewerSelectedChange(NMHDR* header)
{
    auto change = reinterpret_cast<NMLISTVIEW*>(header);
    if (!(change->uChanged & LVIF_STATE) || !(change->uNewState & LVIS_SELECTED)
        || change->iItem < 0 || change->iItem >= rows.size())
        return;
    refreshing = true;
    selected = change->iItem;
    auto& row = rows[selected];
    auto entry = row.file < 0 ? nullptr : &files[row.file].data.entries[row.entry];
    SetWindowTextW(hCSFEditor, entry ? entry->Text().c_str() : L"");
    SendMessage(hCSFEditor, EM_EMPTYUNDOBUFFER, 0, 0);
    SetWindowText(hSetLabel, entry ? entry->label.c_str() : row.key.c_str());
    CurrentSelectedCSFApply = entry ? row.key.c_str() : "";
    status();
    refreshing = false;
    showReferences(m_parent, row.key, true);
}

void CCsfEditor::OnClickApply()
{
    if (CurrentSelectedCSFApply.IsEmpty())
        return;

    int active = -1;
    std::vector<Csf::TriggerTarget> candidates;
    for (int i = 0; i < TRIGGER_EDITOR_MAX_COUNT; ++i)
    {
        auto& editor = CNewTrigger::Instance[i];
        if (!IsWindowVisible(editor.GetHandle()) || editor.HeadlessMode)
            continue;
        if (i == TriggerCaller)
            active = i;
        if (!editor.CurrentTrigger || editor.SelectedTriggerIndex < 0)
            continue;

        auto collect = [&](bool event, int row, size_t count, const auto& types, const auto& controls) {
            if (row < 0 || row >= count) return;
            for (int slot = 0; slot < std::size(types); ++slot)
                if (types[slot] == ParamType::CSF && IsWindowEnabled(controls[slot]) && IsWindowVisible(controls[slot]))
                    candidates.push_back({i, event, slot, controls[slot]});
        };
        collect(false, editor.SelectedActionIndex, editor.CurrentTrigger->Actions.size(),
            editor.ActionParamType, editor.hActionParameter);
        collect(true, editor.SelectedEventIndex, editor.CurrentTrigger->Events.size(),
            editor.EventParamType, editor.hEventParameter);
    }
    auto target = Csf::ChooseTarget(candidates, active, TriggerParameter);
    if (!target)
    {
        if (!candidates.empty())
            prompt(tr("CsfSelectParameter", "Select a CSF parameter in the trigger editor first."), MB_ICONINFORMATION);
        return;
    }

    auto& editor = CNewTrigger::Instance[target->editor];
    FString text = CurrentSelectedCSFApply;
    if (!target->event && ExtConfigs::TutorialTexts_Viewer && selected >= 0 && current() >= 0)
    {
        text += " - ";
        text += Csf::EncodeString(files[current()].data.entries[rows[selected].entry].Text(), CP_ACP).c_str();
    }
    SendMessage(target->control, CB_SETCURSEL, -1, 0);
    SetWindowText(target->control, text.c_str());
    if (target->event)
        editor.OnSelchangeEventParam(target->slot, true);
    else
        editor.OnSelchangeActionParam(target->slot, true);
    TriggerCaller = target->editor;
    TriggerParameter = target->control;
    scan();
    status();
    if (displayOrder.column == Csf::ListOrder::References)
        reorderVisibleRows(hCSFViewer);
    else
        InvalidateRect(hCSFViewer, nullptr, FALSE);
}

void CCsfEditor::OnEditchangeSearch()
{
    char buffer[512]{ 0 };
    GetWindowText(hSearch, buffer, 511);
    m_SearchText = buffer;

    BuildDisplayData();
    RefreshListView();
    NeedUpdate = false;
}

bool CCsfEditor::OnEnterKeyDown(HWND& hWnd)
{
    if (hWnd == hSearch)
        OnEditchangeSearch();
    else
        return false;
    return true;
}
