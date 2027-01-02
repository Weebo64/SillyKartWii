#ifndef _PULSAR_DISC_FILES_
#define _PULSAR_DISC_FILES_

#include <kamek.hpp>
#include <core/rvl/OS/OSBootInfo.hpp>
#include <core/egg/mem/Heap.hpp>

namespace Pulsar {
namespace DiscFiles {

struct Entry {
    u32 typeName;
    u32 offset;
    u32 size;
};

void ReadFromChannel(const char* modFolder, EGG::Heap* heap);
const Entry* GetEntries();
s32 GetMyStuff();
inline bool IsFolder(u32 idx) { return (GetEntries()[idx].typeName >> 24) != 0; }
inline const char* GetName(u32 idx) {
    const Entry* entries = GetEntries();
    return reinterpret_cast<const char*>(entries + entries[0].size) + (entries[idx].typeName & 0xFFFFFF);
}
inline u32 GetEnd(u32 idx) {
    const u32 size = GetEntries()[idx].size;
    return IsFolder(idx) && size > idx ? size : idx + 1;
}

}
}

#endif
