#include <kamek.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceTime.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceLap.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceItemWindow.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <UI/RainbowHUD.hpp>
#include <Settings/Settings.hpp>
#include <PulsarSystem.hpp>

namespace Pulsar {
namespace UI {

static void ApplyRainbowToPaneByName(LayoutUIControl* ctrl, const char* paneName, u8 r, u8 g, u8 b) {
    if(ctrl == nullptr || paneName == nullptr) return;
    
    nw4r::lyt::Pane* pane = ctrl->layout.GetPaneByName(paneName);
    if(pane == nullptr) return;
    
    nw4r::lyt::Material* material = pane->GetMaterial();
    if(material == nullptr) return;
    
    material->tevColours[1].r = r;
    material->tevColours[1].g = g;
    material->tevColours[1].b = b;
}

static bool IsLayoutUIControl(UIControl* ctrl) {
    if(ctrl == nullptr) return false;
    
    u32 vtablePtr = *reinterpret_cast<u32*>(ctrl);
    if(vtablePtr < 0x80000000 || vtablePtr > 0x81800000) return false;
    
    const char* className = ctrl->GetClassName();
    if(className == nullptr) return false;
    
    LayoutUIControl* layoutCtrl = static_cast<LayoutUIControl*>(ctrl);
    
    u32* layoutPtr = reinterpret_cast<u32*>(&layoutCtrl->layout);
    u32 layoutVtable = *layoutPtr;
    
    if(layoutVtable < 0x80000000 || layoutVtable > 0x81800000) return false;
    
    return true;
}

static void UpdateRainbowForNintendoHUD() {
    u8 rainbowSetting = Settings::Mgr::Get().GetSettingValue(
        Settings::SETTINGSTYPE_MISC, 
        SETTINGMISC_RADIO_RAINBOW_HUD
    );
    
    if(rainbowSetting != MISCSETTING_RAINBOW_HUD_ENABLED) {
        return;
    }
    
    Pages::RaceHUD* raceHUD = Pages::RaceHUD::sInstance;
    if(raceHUD == nullptr) return;
    
    u8 r, g, b;
    RainbowHUD::GetColors(r, g, b);
    
    for(u32 ctrlId = 0x00; ctrlId < raceHUD->controlGroup.controlCount; ++ctrlId) {
        UIControl* uiCtrl = raceHUD->controlGroup.controlArray[ctrlId];
        if(uiCtrl == nullptr) continue;
        
        if(!IsLayoutUIControl(uiCtrl)) continue;
        
        LayoutUIControl* layoutCtrl = static_cast<LayoutUIControl*>(uiCtrl);
        
        // Timer is now handled in CtrlRaceTimeRainbow.cpp via OnUpdate hook
        // Keeping lap counter and item boxes here
        
        nw4r::lyt::Pane* testPane = layoutCtrl->layout.GetPaneByName("lap_riight");
        if(testPane != nullptr) {
            ApplyRainbowToPaneByName(layoutCtrl, "lap_riight", r, g, b);
            ApplyRainbowToPaneByName(layoutCtrl, "slash", r, g, b);
            ApplyRainbowToPaneByName(layoutCtrl, "lap_text", r, g, b);
            ApplyRainbowToPaneByName(layoutCtrl, "race_null", r, g, b);
            continue;
        }
        
        testPane = layoutCtrl->layout.GetPaneByName("item_curr");
        if(testPane != nullptr) {
            ApplyRainbowToPaneByName(layoutCtrl, "item_curr", r, g, b);
            ApplyRainbowToPaneByName(layoutCtrl, "item_next", r, g, b);
            ApplyRainbowToPaneByName(layoutCtrl, "item_bonus", r, g, b);
            ApplyRainbowToPaneByName(layoutCtrl, "hilight_curr", r, g, b);
            ApplyRainbowToPaneByName(layoutCtrl, "hilight_next", r, g, b);
            ApplyRainbowToPaneByName(layoutCtrl, "hilight_bonus", r, g, b);
            continue;
        }
    }
}

static RaceFrameHook nintendoHUDRainbow(UpdateRainbowForNintendoHUD);

} // namespace UI
} // namespace Pulsar