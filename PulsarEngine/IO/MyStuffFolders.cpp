#include <IO/MyStuffFolders.hpp>
#include <IO/DiscFiles.hpp>
#include <Settings/Settings.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <include/c_string.h>

namespace Pulsar {
namespace MyStuff {
using namespace DiscFiles;

const char* const kindNames[KIND_COUNT] = { "Menu", "Music", "Sounds" };

static bool IsKind(const char* folder, u32 kind) {
    return stricmp(folder, kindNames[kind]) == 0;
}

static u32 GetHash(const char* name) {
    u32 hash = 2166136261u;
    for(; *name != '\0'; ++name) {
        const u8 c = *name >= 'A' && *name <= 'Z' ? *name + ('a' - 'A') : *name;
        hash = (hash ^ c) * 16777619u;
    }
    return hash;
}

static u32 GetEntry(Kind kind, u32 wanted) {
    const s32 root = GetMyStuff();
    if(root < 0 || !IsFolder(root) || wanted > MAX_FOLDERS) return 0;
    u32 count = 0;
    for(u32 parent = root + 1; parent < GetEnd(root); parent = GetEnd(parent)) {
        if(!IsKind(GetName(parent), kind)) continue;
        for(u32 idx = parent + 1; idx < GetEnd(parent); idx = GetEnd(idx)) {
            if(IsFolder(idx) && ++count == wanted) return idx;
        }
    }
    return 0;
}

u32 GetFolderCount(Kind kind) {
    u32 count = 0;
    while(GetEntry(kind, count + 1) != 0) ++count;
    return count;
}

const char* GetFolderName(Kind kind, u32 idx) {
    const u32 entry = idx == 0 ? 0 : GetEntry(kind, idx);
    return entry == 0 ? 0 : GetName(entry);
}

u32 GetSorted(Kind kind, u8 (&sorted)[MAX_FOLDERS]) {
    const char* names[MAX_FOLDERS];
    u32 count = 0;
    const char* name;
    while((name = GetFolderName(kind, count + 1)) != 0) {
        u32 pos = count++;
        for(; pos > 0 && stricmp(name, names[pos - 1]) < 0; --pos) {
            names[pos] = names[pos - 1];
            sorted[pos] = sorted[pos - 1];
        }
        names[pos] = name;
        sorted[pos] = count;
    }
    return count;
}

u32 GetChosen(Kind kind) {
    const u32 hash = Settings::Mgr::GetMyStuffFolder(kind);
    if(hash == 0) return 0;
    const char* name;
    for(u32 idx = 1; (name = GetFolderName(kind, idx)) != 0; ++idx) {
        if(GetHash(name) == hash) return idx;
    }
    return 0;
}

void Choose(Kind kind, u32 idx) {
    const char* name = GetFolderName(kind, idx);
    Settings::Mgr::SetMyStuffFolder(kind, name == 0 ? 0 : GetHash(name));
}

bool IsLeftOut(const char* parent, const char* name) {
    for(u32 kind = 0; kind < KIND_COUNT; ++kind) {
        if(IsKind(parent, kind)) return GetHash(name) != Settings::Mgr::GetMyStuffFolder(kind);
    }
    return false;
}

const char* GetPathInPicked(const char* relativePath) {
    char parent[0x10];
    const char* slash = strchr(relativePath, '/');
    const char* second = slash == 0 ? 0 : strchr(slash + 1, '/');
    if(second == 0 || slash - relativePath >= sizeof(parent)) return relativePath;
    memcpy(parent, relativePath, slash - relativePath);
    parent[slash - relativePath] = '\0';
    for(u32 kind = 0; kind < KIND_COUNT; ++kind) {
        if(IsKind(parent, kind)) return second + 1;
    }
    return relativePath;
}

}
}
