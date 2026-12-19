#include "Body.h"
#include "../../ExtraWindow/CNewEasterEgg/CNewEasterEgg.h"

CCredits* CCreditsExt::Instance = nullptr;

void CCreditsExt::ProgramStartupInit()
{
	RunTime::ResetMemoryContentAt(0x592810, &CCreditsExt::PreTranslateMessageExt);
}

BOOL CCreditsExt::PreTranslateMessageExt(MSG* pMsg)
{
	if (this->DrawHappyFace && pMsg->message == WM_LBUTTONUP)
	{
		static int game = STDHelpers::RandomSelectInt(0, 3);
		switch (game)
		{
		case 0:
			if (auto hwnd = CChineseChess::GetHandle()) SetForegroundWindow(hwnd);
			else CChineseChess::Create(CFinalSunDlg::Instance);
			break;
		case 1:
			if (auto hwnd = CGoBang::GetHandle()) SetForegroundWindow(hwnd);
			else CGoBang::Create(CFinalSunDlg::Instance);
			break;
		case 2:
			CInternationalChess::Create(CFinalSunDlg::Instance);
			break;
		}
		game = (game + 1) % 3;
		return TRUE;
	}
	else if (this->DrawHappyFace && pMsg->message == WM_LBUTTONDOWN)
	{
		return TRUE;
	}
	return this->ppmfc::CDialog::PreTranslateMessage(pMsg);
}