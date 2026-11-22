#include "FA2Expand.h"

#include "CAITriggerEnable/Body.h"
#include "CAITriggerTypesEnable/Body.h"
#include "CBasic/Body.h"
#include "CCellTag/Body.h"
#include "CChangeMapSize/Body.h"
#include "CCreateMap1/Body.h"
#include "CCreateMap2/Body.h"
#include "CCreateMap3A/Body.h"
#include "CCreateMap3B/Body.h"
#include "CCreateMap4/Body.h"
#include "CCredits/Body.h"
#include "CScriptsSelectionDialog/Body.h"
#include "CMapValidator/Body.h"
#include "CEasterEgg/Body.h"
#include "CHouses/Body.h"
#include "CINIEditorImport/Body.h"
#include "CLighting/Body.h"
#include "CLoading/Body.h"
#include "CLoadingGraphics/Body.h"
#include "CMapD/Body.h"
#include "CMapScripts/Body.h"
#include "CMinimap/Body.h"
#include "CMMX/Body.h"
#include "CNewHouse/Body.h"
#include "COptions/Body.h"
// CProperty* dialogs migrated to CNewProperty* (ExtraWindow), no longer need Ext headers
// #include "CPropertyAircraft/Body.h"
// #include "CPropertyBuilding/Body.h"
// #include "CPropertyInfantry/Body.h"
// #include "CPropertyUnit/Body.h"
#include "CRandomTree/Body.h"
#include "CSaveOption/Body.h"
#include "CSingleplayerSettings/Body.h"
#include "CSpecialFlags/Body.h"
#include "CTags/Body.h"
#include "CTileSetBrowserFrame/Body.h"
#include "CTileSetBrowserView/Body.h"
#include "CUpdateProgress/Body.h"
#include "CFinalSunDlg/Body.h"
#include "CIsoView/Body.h"
#include "CCreateMap3B/Body.h"

void __stdcall FA2Expand::ExeRun()
{
    CFinalSunDlgExt::ProgramStartupInit();
    CCreditsExt::ProgramStartupInit();
    CHousesExt::ProgramStartupInit();
    CLightingExt::ProgramStartupInit();
    CCreateMap3BExt::ProgramStartupInit();
    CMapValidatorExt::ProgramStartupInit();
    CMapDExt::ProgramStartupInit();
    CAITriggerTypesEnableExt::ProgramStartupInit();
    //CIsoViewExt::ProgramStartupInit();
    // CProperty* dialogs migrated to CNewProperty* (ExtraWindow), vtable patching no longer needed
    // CPropertyAircraftExt::ProgramStartupInit();
    // CPropertyBuildingExt::ProgramStartupInit();
    // CPropertyInfantryExt::ProgramStartupInit();
    // CPropertyUnitExt::ProgramStartupInit();
    CMinimapExt::ProgramStartupInit();
    CTileSetBrowserFrameExt::ProgramStartupInit();
    CSingleplayerSettingsExt::ProgramStartupInit();
    //CTagsExt::ProgramStartupInit();
    //CTaskForceExt::ProgramStartupInit();
    COptionsExt::ProgramStartupInit();
}

FA2Expand::FA2Expand()
{

}


FA2Expand::~FA2Expand()
{

}