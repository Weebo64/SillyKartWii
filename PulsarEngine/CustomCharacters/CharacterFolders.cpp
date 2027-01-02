#include <CustomCharacters/CharacterFolders.hpp>
#include <CustomCharacters/CustomCharacters.hpp>
#include <IO/DiscFiles.hpp>
#include <core/rvl/tpl.hpp>

namespace Pulsar {
namespace CustomCharacters {
using namespace DiscFiles;

static const char foldersRoot[] = "/My Stuff";

struct Folder {
    u32 entry;
    u8 character;
    u8 table;
    bool hasMenuModel;
};
static Folder folders[MAX_CHARACTER_FOLDERS];
static u32 folderCount = 0;
static u32 rootEntry;

static CharacterId GetCharacterByCode(const char* code) {
    for(u32 id = 0; id < MENU_DRIVER_MODEL_COUNT; ++id) {
        if(strcmp(code, GetDefaultCharacterPostfix(static_cast<CharacterId>(id))) == 0) return static_cast<CharacterId>(id);
    }
    return CHARACTER_NONE;
}

CharacterId GetCharacterByName(const char* name) {
    static const char* const names[MENU_DRIVER_MODEL_COUNT] = {
        "Mario", "Baby Peach", "Waluigi", "Bowser", "Baby Daisy", "Dry Bones", "Baby Mario", "Luigi", "Toad", "Donkey Kong", "Yoshi", "Wario",
        "Baby Luigi", "Toadette", "Koopa Troopa", "Daisy", "Peach", "Birdo", "Diddy Kong", "King Boo", "Bowser Jr", "Dry Bowser", "Funky Kong", "Rosalina"
    };
    for(u32 id = 0; id < MENU_DRIVER_MODEL_COUNT; ++id) {
        if(stricmp(name, names[id]) == 0) return static_cast<CharacterId>(id);
    }
    return stricmp(name, "Bowser Jr.") == 0 ? BOWSER_JR : CHARACTER_NONE;
}

static CharacterId GetCharacterByFile(const char* fileName) {
    char name[0x40];
    char* extension = nullptr;
    u32 length = 0;
    for(; fileName[length] != '\0'; ++length) {
        if(length == sizeof(name) - 1) return CHARACTER_NONE;
        char c = fileName[length];
        if(c >= 'A' && c <= 'Z') c += 'a' - 'A';
        name[length] = c;
        if(c == '.') extension = &name[length];
    }
    name[length] = '\0';
    if(extension == nullptr) return CHARACTER_NONE;
    *extension++ = '\0';

    const char* code = name;
    if(strcmp(extension, "szs") == 0) {
        char* dash = strchr(name, '-');
        if(dash == nullptr || dash == name) return CHARACTER_NONE;
        if(strcmp(dash, "-allkart") == 0 || strcmp(dash, "-allkart_bt") == 0) *dash = '\0';
        else {
            code = dash + 1;
            char* mode = strchr(dash, '_');
            if(mode != nullptr) *mode = '\0';
        }
    }
    else if(strcmp(extension, "brres") == 0) {
        char* suffix = strchr(name, '_');
        if(suffix != nullptr && strcmp(suffix, "_menu") == 0) *suffix = '\0';
    }
    else return CHARACTER_NONE;

    return GetCharacterByCode(code);
}

static bool HasFileOf(u32 folder, CharacterId character) {
    for(u32 idx = folder + 1; idx < GetEnd(folder); ++idx) {
        if(!IsFolder(idx) && GetCharacterByFile(GetName(idx)) == character) return true;
    }
    return false;
}

static u32 FindFile(u32 folder, const char* fileName, bool isAward) {
    u32 awardEnd = 0;
    for(u32 idx = folder + 1; idx < GetEnd(folder); ++idx) {
        const char* name = GetName(idx);
        if(IsFolder(idx)) {
            if(stricmp(name, "Award") == 0) awardEnd = GetEnd(idx);
        }
        else if((idx < awardEnd) == isAward && stricmp(name, fileName) == 0) return idx;
    }
    return 0;
}

static u32 FindMenuModel(u32 folder, const char* code) {
    char fileName[0x10];
    snprintf(fileName, sizeof(fileName), "%s.brres", code);
    const u32 file = FindFile(folder, fileName, false);
    if(file != 0) return file;
    snprintf(fileName, sizeof(fileName), "%s_menu.brres", code);
    return FindFile(folder, fileName, false);
}

static Folder* FindFolder(CharacterId character, u8 table) {
    if(table == TABLE_DEFAULT) return nullptr;
    const CharacterId stateCharacter = StateCharacter(character);
    for(u32 i = 0; i < folderCount; ++i) {
        if(folders[i].character == stateCharacter && folders[i].table == table) return &folders[i];
    }
    return nullptr;
}

static u8 GetFreeTable(CharacterId character) {
    u8 table = TABLE_DEFAULT + 1;
    while(table <= CUSTOM_TABLE_LIMIT && (GetPackCharacter(character, table) != nullptr || FindFolder(character, table) != nullptr
        || CustomDriverFileExists(character, table))) ++table;
    return table;
}

static void ReadFolders() {
    const s32 root = GetMyStuff();
    if(root < 0 || !IsFolder(root)) return;
    rootEntry = root;

    for(u32 parent = rootEntry + 1; parent < GetEnd(rootEntry); parent = GetEnd(parent)) {
        const CharacterId character = GetCharacterByName(GetName(parent));
        if(character == CHARACTER_NONE) continue;
        for(u32 idx = parent + 1; idx < GetEnd(parent) && folderCount < MAX_CHARACTER_FOLDERS; idx = GetEnd(idx)) {
            if(!HasFileOf(idx, character)) continue;
            const u8 table = GetFreeTable(character);
            if(GeneratedCustomPostfix(character, table) == nullptr) break;
            Folder& folder = folders[folderCount++];
            folder.entry = idx;
            folder.character = character;
            folder.table = table;
            folder.hasMenuModel = FindMenuModel(idx, GetDefaultCharacterPostfix(character)) != 0;
        }
    }
}
static BootHook ReadCharacterFolders(ReadFolders, 4);

bool IsFolderSkin(CharacterId character, u8 table) {
    return FindFolder(character, table) != nullptr;
}

const char* GetFolderSkinName(CharacterId character, u8 table) {
    const Folder* folder = FindFolder(character, table);
    return folder == nullptr ? 0 : GetName(folder->entry);
}

bool HasFolderMenuModel(CharacterId character, u8 table) {
    const Folder* folder = FindFolder(character, table);
    return folder != nullptr && folder->hasMenuModel;
}

void DisableFolderMenuModel(CharacterId character, u8 table) {
    Folder* folder = FindFolder(character, table);
    if(folder != nullptr) folder->hasMenuModel = false;
}

static bool PrintPath(u32 file, char* path, u32 size) {
    if(file == 0 || sizeof(foldersRoot) > size) return false;
    strcpy(path, foldersRoot);
    u32 length = sizeof(foldersRoot) - 1;
    for(u32 idx = rootEntry + 1; idx <= file; ++idx) {
        if(GetEnd(idx) <= file) continue;
        const char* name = GetName(idx);
        const u32 nameLength = strlen(name);
        if(length + 1 + nameLength >= size) return false;
        path[length] = '/';
        strcpy(path + length + 1, name);
        length += 1 + nameLength;
    }
    return true;
}

bool GetFolderFile(CharacterId character, u8 table, const char* fileName, bool isAward, char* path, u32 pathSize) {
    const Folder* folder = FindFolder(character, table);
    return folder != nullptr && PrintPath(FindFile(folder->entry, fileName, isAward), path, pathSize);
}

bool ResolvePath(const char* path, char* resolvedPath, u32 resolvedSize) {
    enum Source { SOURCE_RACE_KART, SOURCE_MENU_KART, SOURCE_MENU_DRIVER, SOURCE_MAP, SOURCE_COUNT };
    static const char* const sources[SOURCE_COUNT] = { "Race/Kart/", "Scene/Model/Kart/", "Scene/Model/Driver/", "Race/Map/" };
    if(folderCount == 0) return false;
    if(*path == '/') ++path;
    u32 source = 0;
    while(source < SOURCE_COUNT && strncmp(path, sources[source], strlen(sources[source])) != 0) ++source;
    if(source == SOURCE_COUNT) return false;

    const char* file = path + strlen(sources[source]);
    const char* code = file;
    const char* dash = strchr(file, '-');
    while(dash != nullptr && (dash[1] < '0' || dash[1] > '9')) {
        code = dash + 1;
        dash = strchr(code, '-');
    }
    if(dash == nullptr) return false;
    const char* rest = dash + 1;
    while(*rest >= '0' && *rest <= '9') ++rest;

    for(u32 i = 0; i < folderCount; ++i) {
        const Folder& folder = folders[i];
        const char* postfix = GeneratedCustomPostfix(static_cast<CharacterId>(folder.character), folder.table);
        if(postfix == nullptr || strlen(postfix) != rest - code || strncmp(postfix, code, rest - code) != 0) continue;

        char fileName[0x40];
        u32 entry;
        if(source == SOURCE_MAP) entry = FindFile(folder.entry, "map.tpl", false);
        else if(source == SOURCE_MENU_DRIVER) {
            snprintf(fileName, sizeof(fileName), "%.*s", static_cast<int>(dash - code), code);
            entry = FindMenuModel(folder.entry, fileName);
        }
        else {
            snprintf(fileName, sizeof(fileName), "%.*s%s", static_cast<int>(dash - file), file, rest);
            entry = FindFile(folder.entry, fileName, false);
        }
        return PrintPath(entry, resolvedPath, resolvedSize);
    }
    return false;
}

static bool IsInside(u32 offset, u32 length, u32 size) {
    return offset >= sizeof(TPLPalette) && offset <= size && length <= size - offset;
}

bool IsValidIcon(const void* file, u32 size) {
    static const u8 bitsPerPixel[16] = { 4, 8, 8, 16, 16, 16, 32, 0, 4, 8, 16, 0, 0, 0, 4, 0 };
    const u8* data = static_cast<const u8*>(file);
    const TPLPalette* tpl = static_cast<const TPLPalette*>(file);
    if(size < sizeof(TPLPalette) || tpl->versionNumber != 0x0020AF30 || tpl->numDescriptors != 1) return false;

    const u32 descriptorOffset = reinterpret_cast<u32>(tpl->descriptorArray);
    if(!IsInside(descriptorOffset, sizeof(TPLDescriptor), size)) return false;
    const TPLDescriptor* descriptor = reinterpret_cast<const TPLDescriptor*>(data + descriptorOffset);

    const u32 textureOffset = reinterpret_cast<u32>(descriptor->textureHeader);
    if(!IsInside(textureOffset, sizeof(TPLHeader), size)) return false;
    const TPLHeader* texture = reinterpret_cast<const TPLHeader*>(data + textureOffset);
    if(texture->unpacked || texture->format >= 16 || texture->width == 0 || texture->height == 0 || texture->width > 1024 || texture->height > 1024) return false;
    const u32 bits = bitsPerPixel[texture->format];
    const u32 blockWidth = bits <= 8 ? 8 : 4;
    const u32 blockHeight = bits == 4 ? 8 : 4;
    const u32 pixels = ((texture->width + blockWidth - 1) & ~(blockWidth - 1)) * ((texture->height + blockHeight - 1) & ~(blockHeight - 1));
    if(bits == 0 || !IsInside(reinterpret_cast<u32>(texture->data), pixels * bits / 8, size)) return false;

    const u32 paletteOffset = reinterpret_cast<u32>(descriptor->CLUTHeader);
    if(paletteOffset == 0) return texture->format < 8 || texture->format == 14;
    if(!IsInside(paletteOffset, sizeof(TPLClutHeader), size)) return false;
    const TPLClutHeader* palette = reinterpret_cast<const TPLClutHeader*>(data + paletteOffset);
    return !palette->unpacked && IsInside(reinterpret_cast<u32>(palette->data), palette->numEntries * 2, size);
}

}
}
