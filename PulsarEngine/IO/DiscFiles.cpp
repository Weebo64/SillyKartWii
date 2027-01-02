#include <IO/DiscFiles.hpp>
#include <IO/LooseArchiveOverrides.hpp>
#include <IO/SDIO.hpp>
#include <SillyKartWiiChannel.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <include/c_stdio.h>
#include <include/c_string.h>

namespace Pulsar {
namespace DiscFiles {

enum { MAX_DEPTH = 8 };

struct FileList {
    Entry* entries;
    char* names;
    u32 entryCount;
    u32 nameSize;
    u32 maxEntryCount;
    u32 maxNameSize;
    u32 discPathStart;
    bool isServed;
};

static const Entry* channelEntries = nullptr;

static void AddEntry(FileList& list, const char* name, bool isFolder) {
    const u32 size = strlen(name) + 1;
    if(list.entries != nullptr) {
        if(list.entryCount == list.maxEntryCount || size > list.maxNameSize - list.nameSize) return;
        Entry& entry = list.entries[list.entryCount];
        entry.typeName = (isFolder ? 0x01000000 : 0) | list.nameSize;
        entry.offset = 0;
        entry.size = 0;
        memcpy(list.names + list.nameSize, name, size);
    }
    ++list.entryCount;
    list.nameSize += size;
}

static void AddFolder(FileList& list, char* path, const char* name, u32 depth) {
    const u32 idx = list.entryCount;
    AddEntry(list, name, true);

    SDIO folder(IOType_SD, nullptr, nullptr);
    if(depth < MAX_DEPTH && folder.OpenFolderStream(path)) {
        const u32 length = strlen(path);
        char child[IOOverrides::OVERRIDE_MAX_NAME * 2];
        bool isFolder;
        while(folder.ReadFolderEntry(child, sizeof(child), isFolder)) {
            if(child[0] == '.' || length + 1 + strlen(child) >= IOOverrides::OVERRIDE_MAX_PATH) continue;
            snprintf(path + length, IOOverrides::OVERRIDE_MAX_PATH - length, "/%s", child);
            if(isFolder) AddFolder(list, path, child, depth + 1);
            else {
                AddEntry(list, child, false);
                if(!list.isServed) list.isServed = DVD::ConvertPathToEntryNum(path + list.discPathStart) >= 0;
            }
            path[length] = '\0';
        }
        folder.CloseFolderStream();
    }
    if(list.entries != nullptr && idx < list.entryCount) list.entries[idx].size = list.entryCount;
}

void ReadFromChannel(const char* modFolder, EGG::Heap* heap) {
    if(!IsNewChannel()) return;
    char path[IOOverrides::OVERRIDE_MAX_PATH];
    snprintf(path, sizeof(path), "%s/My Stuff", modFolder);

    FileList list;
    memset(&list, 0, sizeof(list));
    list.discPathStart = strlen(modFolder);
    AddFolder(list, path, "My Stuff", 0);
    if(!list.isServed) return;

    list.maxEntryCount = list.entryCount;
    list.maxNameSize = list.nameSize;
    list.entries = EGG::Heap::alloc<Entry>(list.entryCount * sizeof(Entry) + list.nameSize, 0x4, heap);
    if(list.entries == nullptr) return;
    list.names = reinterpret_cast<char*>(list.entries + list.maxEntryCount);
    list.entryCount = 0;
    list.nameSize = 0;
    AddFolder(list, path, "My Stuff", 0);
    if(list.entryCount == list.maxEntryCount) channelEntries = list.entries;
}

const Entry* GetEntries() {
    return channelEntries != nullptr ? channelEntries : static_cast<const Entry*>(OS::BootInfo::mInstance.FSTLocation);
}

s32 GetMyStuff() {
    static const s32 onDisc = DVD::ConvertPathToEntryNum("/My Stuff");
    return channelEntries != nullptr ? 0 : onDisc;
}

}
}
