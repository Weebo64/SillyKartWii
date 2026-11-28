#include <core/RK/RKSystem.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <MarioKartWii/Scene/RootScene.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <PulsarSystem.hpp>
#include <Extensions/LECODE/LECODEMgr.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <Gamemodes/KO/KOHost.hpp>
#include <Gamemodes/OnlineTT/OnlineTT.hpp>
#include <Gamemodes/FreeRoam/FRMgr.hpp>
//#include <Gamemodes/RealMarioKart/RealMarioKartMgr.hpp>  // TODO: Enable when properly implemented
#include <Settings/Settings.hpp>
#include <Config.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <core/egg/DVD/DvdRipper.hpp>
#include <Dolphin/DolphinIOS.hpp>
#include <SillyKartWii.hpp>
namespace Pulsar {

System* System::sInstance = nullptr;
System::Inherit* System::inherit = nullptr;

void System::CreateSystem() {
    if(sInstance != nullptr) return;
    EGG::Heap* heap = RKSystem::mInstance.EGGSystem;
    const EGG::Heap* prev = heap->BecomeCurrentHeap();
    System* system;
    if(inherit != nullptr) {
        system = inherit->create();
    }
    else system = new System();
    System::sInstance = system;
    ConfigFile& conf = ConfigFile::LoadConfig();
    system->Init(conf);
    prev->BecomeCurrentHeap();
    conf.Destroy();
}
//kmCall(0x80543bb4, System::CreateSystem);
BootHook CreateSystem(System::CreateSystem, 0);

System::System() :
    heap(RKSystem::mInstance.EGGSystem), taskThread(EGG::TaskThread::Create(8, 0, 0x4000, this->heap)),
    koMgr(nullptr), realMarioKartMgr(nullptr), freeRoamMgr(nullptr), ottHideNames(false) {
    // realMarioKartMgr is kept in the initializer list but not used until properly implemented
}

void System::Init(const ConfigFile& conf) {
    IOType type = IOType_ISO;
    bool isDolphin = Dolphin::IsEmulator();
    s32 ret = IO::OpenFix("file", IOS::MODE_NONE);

    if(ret >= 0) {
        type = IOType_RIIVO;
        IOS::Close(ret);
    }
    else {
        ret = IO::OpenFix("/dev/dolphin", IOS::MODE_NONE);
        if(ret >= 0) {
            type = IOType_DOLPHIN;
            IOS::Close(ret);
        }
    }
    strncpy(this->modFolderName, conf.header.modFolderName, IOS::ipcMaxFileName);
    static char* pulMagic = reinterpret_cast<char*>(0x800017CC);
    strcpy(pulMagic, "PUL2");

    //InitInstances
    CupsConfig::sInstance = new CupsConfig(conf.GetSection<CupsHolder>());
    this->info.Init(conf.GetSection<InfoHolder>().info);
    this->InitIO(type);
    this->InitSettings(&conf.GetSection<CupsHolder>().trophyCount[0]);


    //Initialize last selected cup and courses
    const PulsarCupId last = Settings::Mgr::sInstance->GetSavedSelectedCup();
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    cupsConfig->SetLayout();
    if(last != -1 && cupsConfig->IsValidCup(last) && cupsConfig->GetTotalCupCount() > 8) {
        cupsConfig->lastSelectedCup = last;
        cupsConfig->SetSelected(cupsConfig->ConvertTrack_PulsarCupToTrack(last, 0));
        cupsConfig->lastSelectedCupButtonIdx = last & 1;
    }

    //Track blocking 
    u32 trackBlocking = this->info.GetTrackBlocking();
    this->netMgr.lastTracks = new PulsarId[trackBlocking];
    for(int i = 0; i < trackBlocking; ++i) this->netMgr.lastTracks[i] = PULSARID_NONE;
    const BMGHeader* const confBMG = &conf.GetSection<PulBMG>().header;
    this->rawBmg = EGG::Heap::alloc<BMGHeader>(confBMG->fileLength, 0x4, RootScene::sInstance->expHeapGroup.heaps[1]);
    memcpy(this->rawBmg, confBMG, confBMG->fileLength);
    this->customBmgs.Init(*this->rawBmg);
    
    // SillyKartWii: Custom Characters disabled - using Character Layers instead
    // CustomCharacters::Init();
    
    this->AfterInit();
}

//IO
#pragma suppress_warnings on
void System::InitIO(IOType type) const {

    IO* io = IO::CreateInstance(type, this->heap, this->taskThread);
    bool ret;
    if(io->type == IOType_DOLPHIN) ret = ISFS::CreateDir("/shared2/Pulsar", 0, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE, IOS::MODE_READ_WRITE);
    const char* modFolder = this->GetModFolder();
    ret = io->CreateFolder(modFolder);
    if(!ret && io->type == IOType_DOLPHIN) {
        char path[0x100];
        snprintf(path, 0x100, "Unable to automatically create a folder for this CT distribution\nPlease create a Pulsar folder in Dolphin Emulator/Wii/shared2", modFolder);
        Debug::FatalError(path);
    }
    char ghostPath[IOS::ipcMaxPath];
    snprintf(ghostPath, IOS::ipcMaxPath, "%s%s", modFolder, "/Ghosts");
    io->CreateFolder(ghostPath);
}
#pragma suppress_warnings reset

void System::InitSettings(const u16* totalTrophyCount) const {
    Settings::Mgr* settings = new (this->heap) Settings::Mgr;
    char path[IOS::ipcMaxPath];
    snprintf(path, IOS::ipcMaxPath, "%s/%s", this->GetModFolder(), "Settings.pul");
    settings->Init(totalTrophyCount, path); //params
    Settings::Mgr::sInstance = settings;
}

void System::UpdateContext() {
    const RacedataSettings& racedataSettings = Racedata::sInstance->menusScenario.settings;
    this->ottVoteState = OTT::COMBO_NONE;
    const Settings::Mgr& settings = Settings::Mgr::Get();
    bool isCT = true;
    bool isHAW = false;
    bool isKO = false;
    bool isKOFinal = settings.GetSettingValue(Settings::SETTINGSTYPE_KO, SETTINGKO_FINAL) == KOSETTING_FINAL_ALWAYS;
    bool isOTT = false;
    bool isMiiHeads = settings.GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_MII);
    bool isChargeJump = false;
    bool isItemRainActive = false;
    bool isCountdown = false;
    bool isPlayers24 = false; //friend rooms only, from the host (Race/Players24)

    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const GameMode mode = racedataSettings.gamemode;
    Network::Mgr& netMgr = this->netMgr;
    const GameScene* currentScene = GameScene::GetCurrent();
    if(currentScene == nullptr) return;
    const u32 sceneId = currentScene->id;

    bool is200 = racedataSettings.engineClass == CC_100 && this->info.Has200cc();
    bool isLegacy200 = is200 && this->info.HasLegacy200ccMaxSpeed();
    bool isFeather = this->info.HasFeather();
    bool isUMTs = this->info.HasUMTs();
    bool isMegaTC = this->info.HasMegaTC();
    u32 newContext = 0;
    if(sceneId != SCENE_ID_GLOBE && controller->connectionState != RKNet::CONNECTIONSTATE_SHUTDOWN) {
        switch(controller->roomType) {
            case(RKNet::ROOMTYPE_VS_REGIONAL):
            case(RKNet::ROOMTYPE_JOINING_REGIONAL):
                isOTT = netMgr.ownStatusData == true;
                break;
            case(RKNet::ROOMTYPE_FROOM_HOST):
            case(RKNet::ROOMTYPE_FROOM_NONHOST):
                isCT = mode != MODE_BATTLE && mode != MODE_PUBLIC_BATTLE && mode != MODE_PRIVATE_BATTLE;
                newContext = netMgr.hostContext;
                isHAW = newContext & (1 << PULSAR_HAW);
                isKO = newContext & (1 << PULSAR_MODE_KO);
                isOTT = newContext & (1 << PULSAR_MODE_OTT);
                isMiiHeads = newContext & (1 << PULSAR_MIIHEADS);
                isChargeJump = newContext & (1 << PULSAR_CHARGEJUMP);
                isPlayers24 = newContext & (1 << PULSAR_PLAYERS24);
                if(isOTT) {
                    isUMTs &= newContext & (1 << PULSAR_UMTS);
                    isFeather &= newContext & (1 << PULSAR_FEATHER);
                }
                break;
            default: isCT = false;
        }
    }
    else {
        const u8 ottOffline = settings.GetSettingValue(Settings::SETTINGSTYPE_OTT, SETTINGOTT_OFFLINE);
        isOTT = (mode == MODE_GRAND_PRIX || mode == MODE_VS_RACE) ? (ottOffline != OTTSETTING_OFFLINE_DISABLED) : false; //offlineOTT
        if(isOTT) {
            isFeather &= (ottOffline == OTTSETTING_OFFLINE_FEATHER);
            isUMTs &= ~settings.GetSettingValue(Settings::SETTINGSTYPE_OTT, SETTINGOTT_ALLOWUMTS);
        }
        //Charge Jump follows the Misc setting offline. Friend rooms take the host bit instead.
        isChargeJump = settings.GetSettingValue(Settings::SETTINGSTYPE_MISC, SETTINGMISC_RADIO_CHARGE_JUMP) == MISCSETTING_CHARGE_JUMP_ENABLED;
    }
    
    if(mode == MODE_VS_RACE) {
        const u8 raceMode = settings.GetSettingValue(Settings::SETTINGSTYPE_RACE2, SETTINGRACE2_SCROLL_GAMEMODES);
        isItemRainActive = raceMode == RACE2SETTING_GAMEMODE_ITEMRAIN;
        isCountdown = raceMode == RACE2SETTING_GAMEMODE_COUNTDOWN;
        
        // Set U16_RANDOMEVENTS for Random Events mode
        U16_RANDOMEVENTS = (raceMode == RACE2SETTING_GAMEMODE_RANDOMEVENTS) ? 0x0001 : 0x0000;
    }
    
    this->netMgr.hostContext = newContext;

    u32 context = (isCT << PULSAR_CT) | (isHAW << PULSAR_HAW) | (isMiiHeads << PULSAR_MIIHEADS) | (isPlayers24 << PULSAR_PLAYERS24);
    if(isCT) {
        context |= (is200 << PULSAR_200) | (isLegacy200 << PULSAR_LEGACY_200_MAX_SPEED) | (isFeather << PULSAR_FEATHER) | (isUMTs << PULSAR_UMTS) | (isMegaTC << PULSAR_MEGATC) | (isOTT << PULSAR_MODE_OTT) | (isKO << PULSAR_MODE_KO) | (isChargeJump << PULSAR_CHARGEJUMP);
    }
    this->context = context;

    //Create temp instances if needed:
    /*
    if(sceneId == SCENE_ID_RACE) {
        if(this->lecodeMgr == nullptr) this->lecodeMgr = new (this->heap) LECODE::Mgr;
    }
    else if(this->lecodeMgr != nullptr) {
        delete this->lecodeMgr;
        this->lecodeMgr = nullptr;
    }
    */

    if(isKO) {
        if(sceneId == SCENE_ID_MENU && SectionMgr::sInstance->sectionParams->onlineParams.currentRaceNumber == -1) this->koMgr = new (this->heap) KO::Mgr;
    }
    if(!isKO && this->koMgr != nullptr || isKO && sceneId == SCENE_ID_GLOBE) {
        delete this->koMgr;
        this->koMgr = nullptr;
    }
    
    bool isFreeRoam = (mode == MODE_BATTLE || mode == MODE_PUBLIC_BATTLE || mode == MODE_PRIVATE_BATTLE);
    if(isFreeRoam) {
        if(sceneId == SCENE_ID_MENU && this->freeRoamMgr == nullptr) {
            FreeRoam::Mgr::Create();
        }
    }
    if(!isFreeRoam && this->freeRoamMgr != nullptr || isFreeRoam && sceneId == SCENE_ID_GLOBE) {
        delete this->freeRoamMgr;
        this->freeRoamMgr = nullptr;
    }
    
    // TODO: RealMarioKart Manager - disabled until proper implementation
    /*
    // Create RealMarioKart Manager for friend rooms
    bool isInFriendRoom = (mode == MODE_PRIVATE_VS || mode == MODE_PRIVATE_BATTLE);
    if(isInFriendRoom) {
        if(sceneId == SCENE_ID_MENU && this->realMarioKartMgr == nullptr) {
            RealMarioKart::Mgr::Create();
        }
    }
    if(!isInFriendRoom && this->realMarioKartMgr != nullptr || isInFriendRoom && sceneId == SCENE_ID_GLOBE) {
        delete this->realMarioKartMgr;
        this->realMarioKartMgr = nullptr;
    }
    */
    
    context |= (isFreeRoam << PULSAR_MODE_IKW);
}

s32 System::OnSceneEnter(Random& random) {
    System* self = System::sInstance;
    self->UpdateContext();
    if(self->IsContext(PULSAR_MODE_OTT)) OTT::AddGhostToVS();
    if(self->IsContext(PULSAR_HAW) && self->IsContext(PULSAR_MODE_KO) && GameScene::GetCurrent()->id == SCENE_ID_RACE && SectionMgr::sInstance->sectionParams->onlineParams.currentRaceNumber > 0) {
        KO::HAWChangeData();
    }
    return random.NextLimited(8);
}
kmCall(0x8051ac40, System::OnSceneEnter);

asmFunc System::GetRaceCount() {
    ASM(
        nofralloc;
    lis r5, sInstance@ha;
    lwz r5, sInstance@l(r5);
    lbz r0, System.netMgr.racesPerGP(r5);
    blr;
        )
}

asmFunc System::GetNonTTGhostPlayersCount() {
    ASM(
        nofralloc;
    lis r12, sInstance@ha;
    lwz r12, sInstance@l(r12);
    lbz r29, System.nonTTGhostPlayersCount(r12);
    blr;
        )
}

//Unlock Everything Without Save (_tZ)
kmWrite32(0x80549974, 0x38600001);

// Skip ESRB page
void removeESRB() {
    const u8 regionMem = *(u8 *)(0x80000003);

    if (regionMem == 'E')
        *(u32 *)0x80604094 = 0x4800001c;
}

BootHook RemoveESRBHook(removeESRB, 1);

//NTSC-K Files
kmRegionWrite32(0x8087E1F9, 0x2E737A73, 'K');
kmRegionWrite16(0x8087E1FD, 0x00000000, 'K');
kmRegionWrite16(0x8087E8B6, 0x00000000, 'K');
kmRegionWrite32(0x8088247D, 0x6B616E6A, 'K');
kmRegionWrite32(0x80882481, 0x695F666F, 'K');
kmRegionWrite16(0x80882485, 0x00006E74, 'K');
kmRegionWrite32(0x80007e28, 0x4800000c, 'K');


const char System::pulsarString[] = "/Pulsar";
const char System::CommonAssets[] = "/CommonAssets.szs";
const char System::breff[] = "/Effect/Pulsar.breff";
const char System::breft[] = "/Effect/Pulsar.breft";
const char* System::ttModeFolders[] ={ "150", "200", "150F", "200F" };

}//namespace Pulsar


//No Course Caching - CRITICAL FOR HEAP SPACE
// This is essential for preventing DSI crashes in RacedataScenario::InitScreens
// The NOP at 0x80542D9C (and region equivalents) frees up heap during initialization
kmWrite32(0x8053FD70, 0x48000034);
kmWrite32(0x80542D9C, 0x60000000); // PAL: THIS IS THE FIX FOR DSI CRASH - frees up heap space
kmRegionWrite32(0x80542C1C, 0x60000000, 'J'); // NTSC-J: 0x80542D9C - 0x180 (fixes RacedataScenario crash)
kmRegionWrite32(0x80531E1C, 0x60000000, 'K'); // NTSC-K
kmWrite32(0x80531F80, 0x4E800020);
kmWrite32(0x805407B8, 0x4800003C);
kmWrite32(0x805408B4, 0x4800003C);

// Additional safety patches from Insane Kart Wii
kmWrite24(0x8088FE36, 'ikw');
kmWrite32(0x801B1D68, 0x38600001);

// String Anti-Freeze patches - prevents crashes with certain string operations
extern "C" void StringAntiFreezeEnd(void*);
asmFunc StringAntiFreeze() {
    ASM(
    nofralloc;
    rlwinm. r0, r4, 0, 0, 0;
    beq loc_0x10;
    lbzu  r0, 0x1(r4);

    loc_0x10:
    b StringAntiFreezeEnd;
    )
}
kmBranch(0x8002125c, StringAntiFreeze);

extern "C" void StringAntiFreezeEnd2(void*);
asmFunc StringAntiFreeze2() {
    ASM(
    nofralloc;
    rlwinm. r0, r18, 0, 0, 0;
    beq loc_0x10;
    lbz r0, 0x0(r18);
    
    loc_0x10:
    b StringAntiFreezeEnd2;
    )
}
kmBranch(0x80011484, StringAntiFreeze2);
