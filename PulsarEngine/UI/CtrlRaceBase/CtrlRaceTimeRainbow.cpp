#include <kamek.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceTime.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <UI/RainbowHUD.hpp>
#include <Settings/Settings.hpp>

namespace Pulsar {
namespace UI {

// Hook InitSelf to enable HudSlotColorEnable for timer panes
void CtrlRaceTimeInitSelfHook(CtrlRaceTime* raceTime) {
    raceTime->CtrlRaceTime::InitSelf();
    
    // Enable HudSlotColorEnable for all timer panes so they can receive rainbow colors
    raceTime->HudSlotColorEnable("time_01", true);
    raceTime->HudSlotColorEnable("time_02", true);
    raceTime->HudSlotColorEnable("time_03", true);
    raceTime->HudSlotColorEnable("time_04", true);
    raceTime->HudSlotColorEnable("time_05", true);
    raceTime->HudSlotColorEnable("time_06", true);
    raceTime->HudSlotColorEnable("coron00", true);
    raceTime->HudSlotColorEnable("coron01", true);
    raceTime->HudSlotColorEnable("set_p", true);
    raceTime->HudSlotColorEnable("race_null", true);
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

static void UpdateRainbowForTimer() {
    // ===== Rainbow Integration Point =====
    // Same pattern as Speedometer and InputViewer, but using RaceFrameHook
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
    RainbowHUD::GetColors(r, g, b);  // Get synchronized color for this frame
    
    // Find the timer control and apply rainbow colors
    for(u32 ctrlId = 0x00; ctrlId < raceHUD->controlGroup.controlCount; ++ctrlId) {
        UIControl* uiCtrl = raceHUD->controlGroup.controlArray[ctrlId];
        if(uiCtrl == nullptr) continue;
        
        // CRITICAL: Check if this is a LayoutUIControl before casting
        if(!IsLayoutUIControl(uiCtrl)) continue;
        
        LayoutUIControl* layoutCtrl = static_cast<LayoutUIControl*>(uiCtrl);
        
        // Check if this is a CtrlRaceTime by looking for timer panes
        nw4r::lyt::Pane* testPane = layoutCtrl->layout.GetPaneByName("time_01");
        
        if(testPane != nullptr) {
            // Found timer control - apply rainbow to all timer panes using ONLY tevColours[1]
            SetPaneColors(layoutCtrl, "time_01", r, g, b);
            SetPaneColors(layoutCtrl, "time_02", r, g, b);
            SetPaneColors(layoutCtrl, "time_03", r, g, b);
            SetPaneColors(layoutCtrl, "time_04", r, g, b);
            SetPaneColors(layoutCtrl, "time_05", r, g, b);
            SetPaneColors(layoutCtrl, "time_06", r, g, b);
            SetPaneColors(layoutCtrl, "coron00", r, g, b);
            SetPaneColors(layoutCtrl, "coron01", r, g, b);
            SetPaneColors(layoutCtrl, "set_p", r, g, b);
            SetPaneColors(layoutCtrl, "race_null", r, g, b);
        }
    }
    // When rainbow is disabled, HudSlotColorEnable (called in InitSelf hook) applies static colors
}

// Hook InitSelf at vtable offset 0x18 (not 0x1C, that's the comment style indicating it's virtual function #7)
// VTable address: 0x808D4010, InitSelf is at offset 0x18
kmWritePointer(0x808D4010 + 0x18, CtrlRaceTimeInitSelfHook);

// Use RaceFrameHook to update every frame (like NintendoHUDRainbow)
static RaceFrameHook timerRainbowHook(UpdateRainbowForTimer);

} // namespace UI
} // namespace Pulsar