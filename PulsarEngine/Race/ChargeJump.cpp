#include <kamek.hpp>
#include <core/rvl/pad.hpp>
#include <core/rvl/wpad.hpp>
#include <MarioKartWii/Item/ItemManager.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/Kart/KartMovement.hpp>
#include <MarioKartWii/Kart/KartPhysics.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <Race/Players24/Players24.hpp>
#include <Settings/Settings.hpp>

namespace Pulsar {
namespace Race {

static const u32 CHARGE_JUMP_SLOTS = 24;
static const s32 CHARGE_JUMP_MIN_TIME = 18;
static const s32 CHARGE_JUMP_MAX_TIME = 360;
static const s32 CHARGE_JUMP_MT_MAX = 270;
static const s32 CHARGE_JUMP_MT_STEP = 4;
static const s32 CHARGE_JUMP_ORANGE = 100;
static const s32 CHARGE_JUMP_PURPLE = 200;
static const float CHARGE_JUMP_MIN_SPEED = 28.0f;
static const float CHARGE_JUMP_SINK_SCALE = 0.70f;
static const float CHARGE_JUMP_DRAG = 0.9985f;
static const float CHARGE_JUMP_STICK_REDUCTION = 0.35f;
static const u16 BUTTON_BRAKE = 0x2;

struct ChargeJumpState {
    bool isCharging[CHARGE_JUMP_SLOTS];
    s32 chargeTimer[CHARGE_JUMP_SLOTS];
    bool wasHoldingButton[CHARGE_JUMP_SLOTS];
    s32 rfhFrameCounter[CHARGE_JUMP_SLOTS];
    Vec3 originalScale[CHARGE_JUMP_SLOTS];
    bool hasOriginalScale[CHARGE_JUMP_SLOTS];
    float cruiseSpeed[CHARGE_JUMP_SLOTS];
    bool pendingBoost[CHARGE_JUMP_SLOTS];
    s16 pendingBoostTier[CHARGE_JUMP_SLOTS];
};

static ChargeJumpState chargeJumpState;

static void ResetCharge(u32 slot) {
    if(slot >= CHARGE_JUMP_SLOTS) return;
    chargeJumpState.isCharging[slot] = false;
    chargeJumpState.chargeTimer[slot] = 0;
    chargeJumpState.wasHoldingButton[slot] = false;
    chargeJumpState.rfhFrameCounter[slot] = 0;
    chargeJumpState.hasOriginalScale[slot] = false;
    chargeJumpState.cruiseSpeed[slot] = 0.0f;
    chargeJumpState.pendingBoost[slot] = false;
    chargeJumpState.pendingBoostTier[slot] = 0;
}

static bool IsGhostPlayer(u32 playerId) {
    if(Racedata::sInstance == nullptr) return false;
    return Players24::GetPlayer(Racedata::sInstance->racesScenario, static_cast<u8>(playerId)).playerType == PLAYER_GHOST;
}

static bool IsChargeJumpEnabled() {
    const bool settingOn = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_MISC, SETTINGMISC_RADIO_CHARGE_JUMP) == MISCSETTING_CHARGE_JUMP_ENABLED;
    System* system = System::sInstance;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(system != nullptr && controller != nullptr) {
        const RKNet::RoomType room = controller->roomType;
        if(room == RKNet::ROOMTYPE_FROOM_HOST || room == RKNet::ROOMTYPE_FROOM_NONHOST) {
            if(system->IsContext(PULSAR_CHARGEJUMP)) return true;
            return room == RKNet::ROOMTYPE_FROOM_HOST && settingOn;
        }
    }
    return settingOn;
}

static bool IsChargeButtonHeld(Input::ControllerHolder* holder) {
    if(holder == nullptr || holder->curController == nullptr) return false;
    const u16 buttonRaw = holder->inputStates[0].buttonRaw;
    const ControllerType controllerType = holder->curController->GetType();
    if(controllerType == GCN) {
        const bool brake = (buttonRaw & PAD::PAD_BUTTON_B) != 0;
        const bool drift = (buttonRaw & PAD::PAD_BUTTON_R) != 0;
        return brake && !drift;
    }
    if(controllerType == NUNCHUCK) {
        return (buttonRaw & WPAD::WPAD_BUTTON_1) != 0;
    }
    if(controllerType == WHEEL) {
        const bool brake = (buttonRaw & WPAD::WPAD_BUTTON_1) != 0;
        const bool drift = (buttonRaw & WPAD::WPAD_BUTTON_B) != 0;
        return brake && !drift;
    }
    if(controllerType == CLASSIC) {
        const bool brake = (buttonRaw & WPAD::WPAD_CL_BUTTON_B) != 0;
        const bool drift = (buttonRaw & WPAD::WPAD_CL_TRIGGER_R) != 0;
        return brake && !drift;
    }
    return false;
}

static void ClearBrake(Input::ControllerHolder* holder) {
    if(holder == nullptr || holder->curController == nullptr) return;
    Input::State& state = holder->inputStates[0];
    state.buttonActions &= static_cast<u16>(~BUTTON_BRAKE);
    const ControllerType controllerType = holder->curController->GetType();
    if(controllerType == GCN) state.buttonRaw &= static_cast<u16>(~PAD::PAD_BUTTON_B);
    else if(controllerType == NUNCHUCK || controllerType == WHEEL) state.buttonRaw &= static_cast<u16>(~WPAD::WPAD_BUTTON_1);
    else if(controllerType == CLASSIC) state.buttonRaw &= static_cast<u16>(~WPAD::WPAD_CL_BUTTON_B);
}

static void RestoreScale(Kart::Movement* movement, u32 slot) {
    if(movement != nullptr && chargeJumpState.hasOriginalScale[slot]) {
        movement->scale = chargeJumpState.originalScale[slot];
    }
    chargeJumpState.hasOriginalScale[slot] = false;
}

static void UseChargeJumpFeather(Item::Player& itemPlayer, s16 tier, float stickX) {
    const Kart::Pointers* pointers = itemPlayer.pointers;
    if(pointers == nullptr) return;
    Kart::Movement* movement = pointers->kartMovement;
    Kart::Status* status = pointers->kartStatus;
    if(movement == nullptr || status == nullptr) return;

    if(tier < 2) tier = 2;
    movement->driftState = tier;
    if(movement->mtCharge < CHARGE_JUMP_MT_MAX) movement->mtCharge = CHARGE_JUMP_MT_MAX;

    movement->ReleaseMt(1, 0);

    float velY = 24.0f;
    float multiplier = 1.25f;
    s16 frames = 40;
    if(tier >= 4) {
        velY = 36.0f;
        multiplier = 1.35f;
        frames = 75;
    }
    else if(tier >= 3) {
        velY = 30.0f;
        multiplier = 1.28f;
        frames = 55;
    }
    
    if(movement->boost.mtFrames < frames) {
        movement->boost.Activate(0, frames);
        movement->boost.multiplier = multiplier;
    }

    status->bitfield0 |= 0x80080;
    status->trickableTimer = 12;

    if(pointers->kartBody != nullptr && pointers->kartBody->kartPhysicsHolder != nullptr) {
        Kart::Physics* physics = pointers->kartBody->kartPhysicsHolder->physics;
        if(physics != nullptr) {
            physics->speed0.y += velY;
            if(stickX > 0.35f || stickX < -0.35f) {
                const Vec3 right = Vec3::Cross(movement->up, movement->dir);
                const Vec3 push = Vec3::MultiplyByScalar(stickX * 10.0f, right);
                physics->speed0.x += push.x;
                physics->speed0.z += push.z;
            }
        }
    }

    movement->hopFrame = 0;
    movement->hopVelY = velY * 0.25f;
    movement->hopPosY = 0.0f;
    
    movement->outsideDriftAngle = 0.0f;
    movement->conservedTurn = 0.0f;
    movement->effectiveTurn = 0.0f;
}

static void UpdateChargeJump() {
    Raceinfo* raceInfo = Raceinfo::sInstance;
    if(raceInfo == nullptr || raceInfo->stage != RACESTAGE_RACE) {
        for(u32 slot = 0; slot < CHARGE_JUMP_SLOTS; ++slot) ResetCharge(slot);
        return;
    }

    SectionMgr* sectionMgr = SectionMgr::sInstance;
    if(sectionMgr == nullptr) return;

    Item::Manager* itemManager = Item::Manager::sInstance;
    if(itemManager == nullptr) return;

    Racedata* racedata = Racedata::sInstance;
    if(racedata == nullptr) return;

    const SectionPad& pad = sectionMgr->pad;
    const bool chargeJumpEnabled = IsChargeJumpEnabled();

    for(u8 hudSlotId = 0; hudSlotId < 4; ++hudSlotId) {
        const u32 playerId = racedata->GetPlayerIdOfLocalPlayer(hudSlotId);
        if(playerId >= itemManager->playerCount || playerId >= CHARGE_JUMP_SLOTS) continue;

        Input::RealControllerHolder* controllerHolder = pad.padInfos[hudSlotId].controllerHolder;

        if(controllerHolder == nullptr || controllerHolder->curController == nullptr) {
            if(chargeJumpState.isCharging[playerId]) {
                Item::Player& itemPlayer = itemManager->players[playerId];
                if(itemPlayer.pointers != nullptr) RestoreScale(itemPlayer.pointers->kartMovement, playerId);
            }
            ResetCharge(playerId);
            continue;
        }

        const bool isGhost = IsGhostPlayer(playerId);
        if(!isGhost && !chargeJumpEnabled) {
            if(chargeJumpState.isCharging[playerId]) {
                Item::Player& itemPlayer = itemManager->players[playerId];
                if(itemPlayer.pointers != nullptr) RestoreScale(itemPlayer.pointers->kartMovement, playerId);
            }
            ResetCharge(playerId);
            continue;
        }

        Item::Player& itemPlayer = itemManager->players[playerId];
        const Kart::Pointers* pointers = itemPlayer.pointers;
        if(pointers == nullptr || pointers->kartMovement == nullptr || pointers->kartStatus == nullptr) {
            ResetCharge(playerId);
            continue;
        }

        Kart::Movement* kartMovement = pointers->kartMovement;
        Kart::Status* status = pointers->kartStatus;
        float currentSpeed = kartMovement->engineSpeed;

        const bool wasButtonHeld = chargeJumpState.wasHoldingButton[playerId];
        const bool isBButtonHeld = IsChargeButtonHeld(controllerHolder);
        const bool bButtonPressed = isBButtonHeld && !wasButtonHeld;

        if(bButtonPressed && !chargeJumpState.isCharging[playerId] && currentSpeed >= CHARGE_JUMP_MIN_SPEED) {
            chargeJumpState.isCharging[playerId] = true;
            chargeJumpState.chargeTimer[playerId] = 0;
            chargeJumpState.rfhFrameCounter[playerId] = 0;
            chargeJumpState.originalScale[playerId] = kartMovement->scale;
            chargeJumpState.hasOriginalScale[playerId] = true;
            chargeJumpState.cruiseSpeed[playerId] = currentSpeed;
        }

        if(isBButtonHeld && chargeJumpState.isCharging[playerId]) {
            chargeJumpState.rfhFrameCounter[playerId]++;
            if(chargeJumpState.chargeTimer[playerId] < CHARGE_JUMP_MAX_TIME) {
                chargeJumpState.chargeTimer[playerId]++;
            }

            ClearBrake(controllerHolder);
            float& cruise = chargeJumpState.cruiseSpeed[playerId];
            if(currentSpeed > cruise) cruise = currentSpeed;
            cruise *= CHARGE_JUMP_DRAG;
            if(kartMovement->engineSpeed < cruise) kartMovement->engineSpeed = cruise;
            currentSpeed = kartMovement->engineSpeed;

            if(status->airtime == 0) {
                kartMovement->hopFrame = 0;
                kartMovement->hopVelY = 0.0f;
                kartMovement->hopPosY = 0.0f;
            }

            controllerHolder->inputStates[0].stick.x *= CHARGE_JUMP_STICK_REDUCTION;
            controllerHolder->inputStates[0].quantisedStickX = 7;

            if(chargeJumpState.chargeTimer[playerId] >= CHARGE_JUMP_MIN_TIME) {
                if(chargeJumpState.hasOriginalScale[playerId]) {
                    kartMovement->scale.y = chargeJumpState.originalScale[playerId].y * CHARGE_JUMP_SINK_SCALE;
                }

                const s32 heldAfterMin = chargeJumpState.chargeTimer[playerId] - CHARGE_JUMP_MIN_TIME;
                s32 mt = heldAfterMin * CHARGE_JUMP_MT_STEP;
                if(mt > CHARGE_JUMP_MT_MAX) mt = CHARGE_JUMP_MT_MAX;
                s32 extra = heldAfterMin * CHARGE_JUMP_MT_STEP - CHARGE_JUMP_MT_MAX;
                if(extra < 0) extra = 0;

                if(kartMovement->driftState == 0) {
                    kartMovement->driftState = 1;
                    kartMovement->mtCharge = 0;
                    kartMovement->smtCharge = 0;
                }
                kartMovement->mtCharge = static_cast<s16>(mt);
                kartMovement->smtCharge = static_cast<s16>(extra);

                if(mt < CHARGE_JUMP_MT_MAX) kartMovement->driftState = 1;
                else if(extra >= CHARGE_JUMP_PURPLE && System::sInstance != nullptr && System::sInstance->IsContext(PULSAR_UMTS)) kartMovement->driftState = 4;
                else if(extra >= CHARGE_JUMP_ORANGE) kartMovement->driftState = 3;
                else kartMovement->driftState = 2;

                kartMovement->outsideDriftAngle = 0.0f;
                kartMovement->conservedTurn = 0.0f;
                kartMovement->effectiveTurn = 0.0f;
                kartMovement->hopStickX = 0;
            }

            if(currentSpeed < CHARGE_JUMP_MIN_SPEED) {
                RestoreScale(kartMovement, playerId);
                kartMovement->driftState = 0;
                kartMovement->mtCharge = 0;
                kartMovement->smtCharge = 0;
                ResetCharge(playerId);
            }
        }

        if(!isBButtonHeld && wasButtonHeld && chargeJumpState.isCharging[playerId]) {
            RestoreScale(kartMovement, playerId);

            const bool isMTCharged = kartMovement->mtCharge >= CHARGE_JUMP_MT_MAX;
            if(chargeJumpState.chargeTimer[playerId] >= CHARGE_JUMP_MIN_TIME && currentSpeed >= CHARGE_JUMP_MIN_SPEED && isMTCharged) {
                const float stickX = controllerHolder->inputStates[0].stick.x;
                UseChargeJumpFeather(itemPlayer, kartMovement->driftState, stickX);
            }

            kartMovement->driftState = 0;
            kartMovement->mtCharge = 0;
            kartMovement->smtCharge = 0;
            ResetCharge(playerId);
        }

        chargeJumpState.wasHoldingButton[playerId] = isBButtonHeld && chargeJumpState.isCharging[playerId];
    }
}
static RaceFrameHook chargeJumpHook(UpdateChargeJump);

}//namespace Race
}//namespace Pulsar
