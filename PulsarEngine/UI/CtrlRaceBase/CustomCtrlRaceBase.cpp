#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>

namespace Pulsar {
namespace UI {

CustomCtrlBuilder* CustomCtrlBuilder::sHooks = nullptr;
void CustomCtrlBuilder::BuildCustomRaceCtrls(Pages::RaceHUD& racePage, u32 baseControlCount) {
    u32 count = 0;
    for (CustomCtrlBuilder* p = sHooks; p; p = p->next) {
        p->ctrlCount = p->countCtrls();
        count += p->ctrlCount;
    }
    racePage.InitControlGroup(baseControlCount + count);
    u32 index = baseControlCount;
    for(CustomCtrlBuilder* p = sHooks; p; p = p->next) {
        if(p->ctrlCount != 0) {
            u32 initialIdx = index;
            index += p->ctrlCount;
            p->createCtrls(racePage, initialIdx, p->ctrlCount);
        }
    }
}
kmCall(0x808562d0, CustomCtrlBuilder::BuildCustomRaceCtrls);

void SetPaneColors(LayoutUIControl* control, const char* paneName, u8 r, u8 g, u8 b) {
    if(control == nullptr || paneName == nullptr) return;
    
    nw4r::lyt::Pane* pane = control->layout.GetPaneByName(paneName);
    if(pane == nullptr) return;
    
    nw4r::lyt::Material* material = pane->GetMaterial();
    if(material == nullptr) return;
    
    material->tevColours[1].r = r;
    material->tevColours[1].g = g;
    material->tevColours[1].b = b;
}

} // namespace UI
} // namespace Pulsar
