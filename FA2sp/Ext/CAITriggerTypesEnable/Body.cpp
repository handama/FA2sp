#include "Body.h"
#include "../../LogicObjects/Store.h"
#include "../../Miscs/Hooks.INI.h"
#include <CFinalSunDlg.h>

namespace
{
    void PrepareNativeList()
    {
        auto& store = Logic::Active();
        store.Flush("AITriggerTypes");
        store.Flush("AITriggerTypesEnable");
    }

    FMap<FString> EnabledRows()
    {
        FMap<FString> result;
        if (auto* section = CINIExt::CurrentDocument().GetSection("AITriggerTypesEnable"))
            for (const auto& [key, value] : section->GetEntities()) result.emplace(key, value);
        return result;
    }
}

// The original dialog also lists entries from AI.ini. Keep its merge rules
// and only synchronize its two map sections when that dialog is visible.
void CAITriggerTypesEnableExt::RefreshIfVisible()
{
    auto& dialog = CFinalSunDlg::Instance->AITriggerTypesEnable;
    if (!::IsWindowVisible(dialog.m_hWnd)) return;
    PrepareNativeList();
    auto combo = ::GetDlgItem(dialog.m_hWnd, 1199);
    char selected[512]{};
    ::GetWindowText(combo, selected, sizeof(selected));
    FString id = selected;
    FString::TrimIndex(id);
    using Reload = LRESULT(__thiscall*)(CAITriggerTypesEnable*);
    reinterpret_cast<Reload>(0x408D20)(&dialog);
    if (!id.empty())
    {
        const int index = ExtraWindow::FindCBStringExactStart(combo, id + " ");
        if (index != CB_ERR) ::SendMessage(combo, CB_SETCURSEL, index, 0);
    }
}

CAITriggerTypesEnable* CAITriggerTypesEnableExt::Instance = nullptr;
TransparencyHelper CAITriggerTypesEnableExt::m_transparency;

void CAITriggerTypesEnableExt::ProgramStartupInit()
{
	RunTime::ResetMemoryContentAt(0x591C70, &CAITriggerTypesEnableExt::PreTranslateMessageExt);
	RunTime::ResetMemoryContentAt(0x591C58, &CAITriggerTypesEnableExt::OnCommandExt);
	RunTime::ResetMemoryContentAt(0x591C9C, &CAITriggerTypesEnableExt::OnInitDialogExt);
}

BOOL CAITriggerTypesEnableExt::PreTranslateMessageExt(MSG* pMsg)
{
	if (m_transparency.HandleMessage(GetSafeHwnd(), pMsg->message, pMsg->wParam, pMsg->lParam, "AITriggerTypesEnableOpacity"))
		return TRUE;
	switch (pMsg->message) {

	default:
		break;
	}
	return this->ppmfc::CDialog::PreTranslateMessage(pMsg);
}

BOOL CAITriggerTypesEnableExt::OnCommandExt(WPARAM wParam, LPARAM lParam)
{
	WORD nID = LOWORD(wParam);
	int alpha = -1;
	if (nID == TransparencyHelper::IDM_OPAQUE)           alpha = 255;
	else if (nID == TransparencyHelper::IDM_NEAR_FULL)   alpha = 191;
	else if (nID == TransparencyHelper::IDM_HALF)        alpha = 128;
	else if (nID == TransparencyHelper::IDM_TRANSPARENT) alpha = 64;
	else if (nID == TransparencyHelper::IDM_FULL_TRANSPARENT) alpha = 1;

	if (alpha != -1) {
		m_transparency.ApplyTransparency(GetSafeHwnd(), alpha, "AITriggerTypesEnableOpacity");
		return TRUE;
	}

	// The native add, remove and global buttons change the CINI dictionary
    // directly (409670, 409AC0, 409D40), bypassing CINIExt notifications.
    if (HIWORD(wParam) != BN_CLICKED || (nID != 1066 && nID != 1154 && nID != 1200))
        return this->ppmfc::CDialog::OnCommand(wParam, lParam);

    PrepareNativeList();
    const auto before = EnabledRows();
    const auto result = this->ppmfc::CDialog::OnCommand(wParam, lParam);
    const auto after = EnabledRows();
    auto& store = Logic::Active();
    store.BeginImport();
    for (const auto& [id, value] : before)
        if (!after.contains(id)) store.Import("AITriggerTypesEnable", id);
    for (const auto& [id, value] : after)
        if (auto it = before.find(id); it == before.end() || it->second != value)
            store.Import("AITriggerTypesEnable", id);
    store.EndImport();
    return result;
}

BOOL CAITriggerTypesEnableExt::OnInitDialogExt()
{
    PrepareNativeList();
	m_transparency.Init(GetSafeHwnd(), "AITriggerTypesEnableOpacity");
	return this->ppmfc::CDialog::OnInitDialog();
}
