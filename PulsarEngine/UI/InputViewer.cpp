#include <MarioKartWii/Kart/KartManager.hpp>
#include <UI/InputViewer.hpp>
#include <Settings/Settings.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <SillyKartWii.hpp>
#include <UI/RainbowHUD.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>

// Credits: Hinz, Bodacious
// Ported from MKW-SP by Pablo Stebler
// https://github.com/mkw-sp/mkw-sp

namespace Pulsar {
namespace UI {

const s8 CtrlRaceInputViewer::DPAD_HOLD_FOR_N_FRAMES = 10;

void CtrlRaceInputViewer::Init() {
    char name[32];
    bool isBrakedriftToggled = System::sInstance->IsContext(PULSAR_200);
    RacedataScenario& raceScenario = Racedata::sInstance->racesScenario;
    
    for (int i = 0; i < (int)DpadState_Count; ++i) {
        DpadState state = static_cast<DpadState>(i);
        const char* stateName = CtrlRaceInputViewer::DpadStateToName(state);
        
        snprintf(name, 32, "Dpad%.*s", strlen(stateName), stateName);
        nw4r::lyt::Pane* pane = this->layout.GetPaneByName(name);
        this->SetPaneVisibility(name, state == DpadState_Off);
        this->m_dpadPanes[i] = pane;
        
        this->HudSlotColorEnable(name, true);
    }
    
    for (int i = 0; i < (int)AccelState_Count; ++i) {
        AccelState state = static_cast<AccelState>(i);
        const char* stateName = CtrlRaceInputViewer::AccelStateToName(state);
        
        snprintf(name, 32, "Accel%.*s", strlen(stateName), stateName);
        nw4r::lyt::Pane* pane = this->layout.GetPaneByName(name);
        this->SetPaneVisibility(name, state == AccelState_Off);
        this->m_accelPanes[i] = pane;
        
        this->HudSlotColorEnable(name, true);
    }
    
    for (int i = 0; i < (int)Trigger_Count; ++i) {
        Trigger trigger = static_cast<Trigger>(i);
        const char* triggerName = CtrlRaceInputViewer::TriggerToName(trigger);
        
        for (int j = 0; j < (int)TriggerState_Count; ++j) {
            TriggerState state = static_cast<TriggerState>(j);
            const char* stateName = CtrlRaceInputViewer::TriggerStateToName(state);
            
            snprintf(name, 32, "Trigger%.*s%.*s", strlen(triggerName), triggerName, strlen(stateName), stateName);
            nw4r::lyt::Pane* pane = this->layout.GetPaneByName(name);
            this->SetPaneVisibility(name, state == TriggerState_Off);
            if (!isBrakedriftToggled && trigger == Trigger_BD) {
                this->SetPaneVisibility(name, false);
            }
            this->m_triggerPanes[i][j] = pane;
            
            this->HudSlotColorEnable(name, true);
        }
    }
    
    this->m_stickPane = this->layout.GetPaneByName("Stick");
    if (this->m_stickPane) {
        this->m_stickOrigin = this->m_stickPane->trans;
        this->HudSlotColorEnable("Stick", true);
        this->HudSlotColorEnable("StickBackdrop", true);
    }
    this->m_playerId = this->GetPlayerId();

    LayoutUIControl::Init();
}

void CtrlRaceInputViewer::OnUpdate() {
    this->UpdatePausePosition();

    u8 playerId = this->GetPlayerId();
    if (playerId != m_playerId) {
        m_dpadTimer = 0;
        m_playerId = playerId;
    }

    RacedataScenario& raceScenario = Racedata::sInstance->racesScenario;
    if (playerId < raceScenario.playerCount) {
        RaceinfoPlayer* player = Raceinfo::sInstance->players[playerId];
        if (player) {
            Input::State* input = &player->realControllerHolder->inputStates[0];

            DpadState dpadState = (DpadState)input->motionControlFlick;
            Vec2 stick = input->stick;

            if (raceScenario.settings.modeFlags & 1) {
                stick.x = -stick.x;

                if (input->motionControlFlick == DpadState_Left) {
                    dpadState = DpadState_Right;
                } else if (input->motionControlFlick == DpadState_Right) {
                    dpadState = DpadState_Left;
                }
            }
            
            bool accel = input->buttonActions & 0x1;
            bool L = input->buttonActions & 0x4;
            bool R = (input->buttonActions & 0x8) || (input->buttonActions & 0x2);

            setDpad(dpadState);
            setAccel(accel ? AccelState_Pressed : AccelState_Off);

            setTrigger(Trigger_L, L ? TriggerState_Pressed : TriggerState_Off);
            setTrigger(Trigger_R, R ? TriggerState_Pressed : TriggerState_Off);
            setStick(stick);
        }
    }
    
    // ===== Rainbow Integration Point =====
    // i made this cause hah funny colors - weebo
    u8 rainbowSetting = Settings::Mgr::Get().GetSettingValue(
        Settings::SETTINGSTYPE_MISC, 
        SETTINGMISC_RADIO_RAINBOW_HUD
    );
    
    if(rainbowSetting == MISCSETTING_RAINBOW_HUD_ENABLED) {
        u8 r, g, b;
        RainbowHUD::GetColors(r, g, b);  // Get synchronized color for this frame
        
        // Apply to D-pad state panes (DpadOff, DpadUp, DpadDown, DpadLeft, DpadRight)
        for(int i = 0; i < DpadState_Count; ++i) {
            char name[32];
            const char* stateName = DpadStateToName((DpadState)i);
            snprintf(name, 32, "Dpad%s", stateName);
            SetPaneColors(this, name, r, g, b);
        }
        
        // Apply to acceleration state panes (AccelOff, AccelPressed)
        for(int i = 0; i < AccelState_Count; ++i) {
            char name[32];
            const char* stateName = AccelStateToName((AccelState)i);
            snprintf(name, 32, "Accel%s", stateName);
            SetPaneColors(this, name, r, g, b);
        }
        
        // Apply to trigger state panes (TriggerL/R/BD + Off/Pressed combinations)
        for(int i = 0; i < Trigger_Count; ++i) {
            const char* triggerName = TriggerToName((Trigger)i);
            for(int j = 0; j < TriggerState_Count; ++j) {
                char name[32];
                const char* stateName = TriggerStateToName((TriggerState)j);
                snprintf(name, 32, "Trigger%s%s", triggerName, stateName);
                SetPaneColors(this, name, r, g, b);
            }
        }
        
        // Apply to analog stick panes (stick position indicator and backdrop)
        SetPaneColors(this, "Stick", r, g, b);
        SetPaneColors(this, "StickBackdrop", r, g, b);
    }
    // When rainbow is disabled, HudSlotColorEnable (called in Init) applies static colors
}

u32 CtrlRaceInputViewer::Count() {
    if(Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_MENU, SETTINGMENU_RADIO_INPUTVIEWER) == 1) {
        const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
        u32 localPlayerCount = scenario.localPlayerCount;
        const SectionId sectionId = SectionMgr::sInstance->curSection->sectionId;
        if(sectionId >= SECTION_WATCH_GHOST_FROM_CHANNEL && sectionId <= SECTION_WATCH_GHOST_FROM_MENU) localPlayerCount += 1;
        if(localPlayerCount == 0 && (scenario.settings.gametype & GAMETYPE_ONLINE_SPECTATOR)) localPlayerCount = 1;
        return localPlayerCount;
    }
    return 0;
}

void CtrlRaceInputViewer::Create(Page& page, u32 index, u32 count) {
    u8 variantId = (count == 3) ? 4 : count;
    for(int i = 0; i < count; ++i) {
        CtrlRaceInputViewer* inputViewer = new CtrlRaceInputViewer;
        page.AddControl(index + i, *inputViewer, 0);

        char variant[0x20];
        int pos = i;
        snprintf(variant, 0x20, "InputDisplay_%u_%u", variantId, pos);

        inputViewer->Load(variant, i);
    }
}

static CustomCtrlBuilder INPUTVIEWER(CtrlRaceInputViewer::Count, CtrlRaceInputViewer::Create);

void CtrlRaceInputViewer::Load(const char* variant, u8 id) {
    this->hudSlotId = id;
    ControlLoader loader(this);
    const char* groups[] = { nullptr, nullptr };
    
    // Always use normal InputViewer layout for all controllers
    loader.Load(UI::raceFolder, "PULInputViewer", variant, groups);
}

void CtrlRaceInputViewer::setDpad(DpadState state) {
    if (state == m_dpadState) {
        return;
    }

    if (state == DpadState_Off && m_dpadTimer != 0 && --m_dpadTimer) {
        return;
    }

    m_dpadPanes[static_cast<u32>(m_dpadState)]->flag &= ~1;
    m_dpadPanes[static_cast<u32>(state)]->flag |= 1;
    m_dpadState = state;
    m_dpadTimer = DPAD_HOLD_FOR_N_FRAMES;
}

void CtrlRaceInputViewer::setAccel(AccelState state) {
    if (state == m_accelState) {
        return;
    }

    m_accelPanes[static_cast<u32>(m_accelState)]->flag &= ~1;
    m_accelPanes[static_cast<u32>(state)]->flag |= 1;
    m_accelState = state;
}

void CtrlRaceInputViewer::setTrigger(Trigger trigger, TriggerState state) {
    u32 t = static_cast<u32>(trigger);
    if (state == m_triggerStates[t]) {
        return;
    }

    m_triggerPanes[t][static_cast<u32>(m_triggerStates[t])]->flag &= ~1;
    m_triggerPanes[t][static_cast<u32>(state)]->flag |= 1;
    m_triggerStates[t] = state;
}

void CtrlRaceInputViewer::setStick(Vec2 state) {
    if (state.x == m_stickState.x && state.z == m_stickState.z) {
        return;
    }

    if (!m_stickPane) {
        return;
    }

    float scale = 5.0f / 19.0f;
    m_stickPane->trans.x =
            m_stickOrigin.x + scale * state.x * m_stickPane->scale.x * m_stickPane->size.x;
    m_stickPane->trans.y =
            m_stickOrigin.y + scale * state.z * m_stickPane->scale.z * m_stickPane->size.z;

    m_stickState = state;
}

} // namespace UI
} // namespace Pulsar
