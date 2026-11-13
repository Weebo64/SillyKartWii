#ifndef _PULCTRLRACEBASE_
#define _PULCTRLRACEBASE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <UI/UI.hpp>

// A builder to create any kind of ctrlracebase by registering a count and a create function
namespace Pulsar {
namespace UI {

class CustomCtrlBuilder {
    typedef u32(CountFunc)();
    typedef void (CreateFunc)(Page& page, u32 initialIdx, u32);
public:
    static void BuildCustomRaceCtrls(Pages::RaceHUD& racePage, u32 count);
    CustomCtrlBuilder(CountFunc& count, CreateFunc& create)
        : countCtrls(count), createCtrls(create), next(sHooks) {
        sHooks = this;
    }
private:
    CountFunc& countCtrls;
    u32 ctrlCount;
    CreateFunc& createCtrls;
    CustomCtrlBuilder* next;
    static CustomCtrlBuilder* sHooks;
};

/**
 * @brief Apply RGB colors to a named pane while preserving alpha channel
 * 
 * Helper function for rainbow color integration. Safely applies RGB values to a UI pane's
 * TEV color registers without modifying the alpha channel. Used by race UI controls
 * (speedometer, input viewer, race timer) to apply rainbow color cycling.
 * 
 * @param control The LayoutUIControl containing the target pane (must not be null)
 * @param paneName The name of the pane to colorize (must not be null)
 * @param r Red component (0-255)
 * @param g Green component (0-255)
 * @param b Blue component (0-255)
 * 
 * Error handling:
 * - Validates control and paneName pointers before access
 * - Silently returns if pane is not found (graceful degradation)
 * - Silently returns if pane has no material (e.g., text pane, null pane)
 * 
 * Rainbow integration:
 * Call this from OnUpdate() methods with colors from RainbowHUD::GetColors()
 * when SETTINGMISC_RADIO_RAINBOW_HUD is set to MISCSETTING_RAINBOW_HUD_ENABLED
 */
void SetPaneColors(LayoutUIControl* control, const char* paneName, u8 r, u8 g, u8 b);

} // namespace UI
} // namespace Pulsar

#endif