#include <unordered_set>
#include <limits>
#include <new>
#include <stdexcept>

#include "pch.h"

#include "../headers/Era/JsonObjectExport.hpp"
#include "../headers/Era/ObjectText.hpp"
#include "../headers/Objects/RmgSettingsExport.h"
#include "DwellingInfo.h"
#include "RMG_SettingsDlg.h"

std::vector<RMGObjectInfo> RMGObjectInfo::currentRMGObjectsInfoByType[h3::limits::OBJECTS];
std::vector<RMGObjectInfo> RMGObjectInfo::defaultRMGObjectsInfoByType[h3::limits::OBJECTS];
char RMGObjectInfo::localBuffer[512];
std::vector<PandoraVariants::Record> PandoraVariants::records;
std::vector<PrisonVariants::Record> PrisonVariants::records;

namespace
{
rmgExport::Overrides globalExportOverrides;
std::array<rmgExport::Overrides, h3::limits::OBJECTS> typeExportOverrides;
std::array<std::vector<rmgExport::Overrides>, h3::limits::OBJECTS> subtypeExportOverrides;

constexpr DWORD RMG_OBJ_GEN_PANDORA_MON_VTABLE = 0x00640B8C;
constexpr DWORD RMG_OBJ_GEN_PANDORA_EXP_VTABLE = 0x00640B98;
constexpr DWORD RMG_OBJ_GEN_PANDORA_GOLD_VTABLE = 0x00640BA4;
constexpr DWORD RMG_OBJ_GEN_PANDORA_MAGIC_VTABLE = 0x00640BB0;
constexpr LPCSTR PRISON_NAME_JSON_KEY = "RMG.text.dlg.prison.display";

H3String GetPandoraMagicSchoolName(const INT32 schoolBit)
{
    struct SchoolEntry
    {
        INT32 bit;
        LPCSTR jsonName;
    };

    // The generator stores a bit mask, not a single school id. Keep the order
    // used by the game (air, fire, water, earth) when several bits are set.
    static constexpr SchoolEntry schools[] = {
        {h3::eSpellchool::AIR, "air"},
        {h3::eSpellchool::FIRE, "fire"},
        {h3::eSpellchool::WATER, "water"},
        {h3::eSpellchool::EARTH, "earth"},
    };

    H3String result;
    BOOL hasName = FALSE;
    for (const auto &school : schools)
    {
        if ((schoolBit & school.bit) == 0)
            continue;

        bool readSuccess = false;
        const H3String key = H3String::Format("RMG.text.dlg.pandora.school.%s", school.jsonName);
        const LPCSTR name = EraJS::read(key.String(), readSuccess);
        if (!readSuccess || !name || !*name)
            continue;

        if (hasName)
        {
            result.Append(EraJS::read("RMG.text.dlg.pandora.school.separator"));
        }
        result.Append(name);
        hasName = TRUE;
    }

    if (hasName)
        return result;

    return H3String(EraJS::read("RMG.text.dlg.pandora.school.unknown"));
}
} // namespace

PandoraVariants::Record *PandoraVariants::FindRecordMutable(const PandoraVariantKey &key) noexcept
{
    for (auto &record : records)
    {
        if (record.key == key)
            return &record;
    }
    return nullptr;
}

const PandoraVariants::Record *PandoraVariants::FindRecord(const PandoraVariantKey &key) noexcept
{
    for (const auto &record : records)
    {
        if (record.key == key)
            return &record;
    }
    return nullptr;
}

BOOL PandoraVariants::GetKey(const H3RmgObjectGenerator *generator, PandoraVariantKey &key) noexcept
{
    if (!generator || generator->type != eObject::PANDORAS_BOX || !generator->vTable)
        return FALSE;

    const DWORD vTable = reinterpret_cast<DWORD>(generator->vTable);
    switch (vTable)
    {
    case RMG_OBJ_GEN_PANDORA_MON_VTABLE: {
        const auto *pandora = reinterpret_cast<const _RMGObjGenPandoraMon_ *>(generator);
        // Creature type is the stable identity. objectValue is derived from
        // creature balance data and may change when another mod rebalances it.
        key = {ePandoraGeneratorKind::MONSTERS, pandora->montype, 0, 0};
        return TRUE;
    }
    case RMG_OBJ_GEN_PANDORA_GOLD_VTABLE: {
        const auto *pandora = reinterpret_cast<const _RMGObjGenPandoraGold_ *>(generator);
        key = {ePandoraGeneratorKind::GOLD, pandora->gold, 0, 0};
        return TRUE;
    }
    case RMG_OBJ_GEN_PANDORA_EXP_VTABLE: {
        const auto *pandora = reinterpret_cast<const _RMGObjGenPandoraExp_ *>(generator);
        key = {ePandoraGeneratorKind::EXPERIENCE, pandora->exp, 0, 0};
        return TRUE;
    }
    case RMG_OBJ_GEN_PANDORA_MAGIC_VTABLE: {
        const auto *pandora = reinterpret_cast<const _RMGObjGenPandoraMagic_ *>(generator);
        key = {ePandoraGeneratorKind::MAGIC, pandora->minLevel, pandora->maxLevel, pandora->schoolBit};
        return TRUE;
    }
    default:
        return FALSE;
    }
}

H3String PandoraVariants::GetPersistentKey(const PandoraVariantKey &key)
{
    switch (key.kind)
    {
    case ePandoraGeneratorKind::MONSTERS:
        return H3String::Format("monsters.%d", key.first);
    case ePandoraGeneratorKind::GOLD:
        return H3String::Format("gold.%d", key.first);
    case ePandoraGeneratorKind::EXPERIENCE:
        return H3String::Format("experience.%d", key.first);
    case ePandoraGeneratorKind::MAGIC:
        return H3String::Format("magic.%d.%d.%d", key.first, key.second, key.third);
    default:
        return "unknown";
    }
}

H3String PandoraVariants::GetIniSectionName(const PandoraVariantKey &key)
{
    return H3String::Format("6_0_%s_0", GetPersistentKey(key).String());
}

void PandoraVariants::RegisterDefault(const H3RmgObjectGenerator *generator)
{
    PandoraVariantKey key;
    if (!GetKey(generator, key))
        return;

    Record *record = FindRecordMutable(key);
    if (!record)
    {
        Record newRecord;
        newRecord.key = key;
        newRecord.virtualSubtype = static_cast<INT32>(records.size());
        newRecord.defaultInfo = RMGObjectInfo::DefaultObjectInfo(generator->type, generator->subtype);

        const H3String persistentKey = GetPersistentKey(key);
        bool readSuccess = false;
        for (size_t i = 0; i < RMGObjectInfo::DATA_SIZE; ++i)
        {
            const H3String jsonKey = H3String::Format("RMG.objectGeneration.6.%s.%s", persistentKey.String(),
                                                      RMGObjectInfo::PROPERTY_NAMES[i]);
            const int value = EraJS::readInt(jsonKey.String(), readSuccess);
            if (readSuccess)
                newRecord.defaultInfo.data[i] = value;
        }

        if (newRecord.defaultInfo.value == RMGObjectInfo::UNDEFINED)
            newRecord.defaultInfo.value = generator->value;
        if (newRecord.defaultInfo.density == RMGObjectInfo::UNDEFINED)
            newRecord.defaultInfo.density = generator->density;

        newRecord.defaultInfo.Clamp();
        newRecord.currentInfo = newRecord.defaultInfo;
        records.emplace_back(newRecord);
    }
}

void PandoraVariants::LoadUserProperties()
{
    for (auto &record : records)
    {
        record.currentInfo = record.defaultInfo;

        const H3String sectionName = GetIniSectionName(record.key);
        for (size_t i = 0; i < RMGObjectInfo::DATA_SIZE; ++i)
        {

            if (Era::ReadStrFromIni(RMGObjectInfo::PROPERTY_NAMES[i], sectionName.String(),
                                    RMGObjectInfo::INI_FILE_PATH, RMGObjectInfo::localBuffer))
            {
                record.currentInfo.data[i] = atoi(RMGObjectInfo::localBuffer);
            }
        }
        record.currentInfo.Clamp();
    }
}

const PandoraVariants::Record *PandoraVariants::Find(const H3RmgObjectGenerator *generator) noexcept
{
    PandoraVariantKey key;
    return GetKey(generator, key) ? FindRecord(key) : nullptr;
}

PandoraVariants::Record *PandoraVariants::FindMutable(const H3RmgObjectGenerator *generator) noexcept
{
    PandoraVariantKey key;
    return GetKey(generator, key) ? FindRecordMutable(key) : nullptr;
}

int PandoraVariants::GetVirtualSubtype(const H3RmgObjectGenerator *generator) noexcept
{
    const Record *record = Find(generator);
    return record ? record->virtualSubtype : (generator ? generator->subtype : eObject::NO_OBJ);
}

BOOL PandoraVariants::WriteToINI(const H3RmgObjectGenerator *generator, const RMGObjectInfo &info,
                                 LPCSTR iniPath) noexcept
{
    const Record *record = Find(generator);
    if (!record)
        return FALSE;

    BOOL success = TRUE;
    const H3String sectionName = GetIniSectionName(record->key);
    for (size_t i = 0; i < RMGObjectInfo::DATA_SIZE; ++i)
    {
        if (info.data[i] != record->defaultInfo.data[i] &&
            !Era::WriteStrToIni(RMGObjectInfo::PROPERTY_NAMES[i], std::to_string(info.data[i]).c_str(),
                                sectionName.String(), iniPath))
        {
            success = FALSE;
        }
    }
    return success;
}

H3String PandoraVariants::GetDisplayName(const H3RmgObjectGenerator *generator)
{
    PandoraVariantKey key;
    if (!GetKey(generator, key))
        return RMGObjectInfo::GetObjectName(eObject::PANDORAS_BOX, 0);

    const H3String persistentKey = GetPersistentKey(key);
    const H3String jsonKey = H3String::Format("RMG.objectGeneration.6.%s.name", persistentKey.String());
    bool readSuccess = false;
    const LPCSTR translatedName = EraJS::read(jsonKey.String(), readSuccess);
    if (readSuccess)
        return translatedName;

    const LPCSTR baseName = RMGObjectInfo::GetObjectName(eObject::PANDORAS_BOX, 0);
    switch (key.kind)
    {
    case ePandoraGeneratorKind::MONSTERS:
        if (key.first >= 0 && key.first < h3::limits::CREATURES)
            return H3String::Format(EraJS::read("RMG.text.dlg.pandora.display.monsters"), baseName,
                                    P_Creatures[key.first].namePlural);
        return H3String::Format(EraJS::read("RMG.text.dlg.pandora.display.monstersUnknown"), baseName, key.first);
    case ePandoraGeneratorKind::GOLD:
        return H3String::Format(EraJS::read("RMG.text.dlg.pandora.display.gold"), baseName, key.first,
                                P_ResourceName[eResource::GOLD]);
    case ePandoraGeneratorKind::EXPERIENCE:
        return H3String::Format(EraJS::read("RMG.text.dlg.pandora.display.experience"), baseName, key.first);
    case ePandoraGeneratorKind::MAGIC: {
        const H3String schoolName = GetPandoraMagicSchoolName(key.third);
        return key.first == key.second ? H3String::Format(EraJS::read("RMG.text.dlg.pandora.display.magicSingle"),
                                                          baseName, key.first, schoolName.String())
                                       : H3String::Format(EraJS::read("RMG.text.dlg.pandora.display.magicRange"),
                                                          baseName, key.first, key.second, schoolName.String());
    }
    default:
        return baseName;
    }
}

const std::vector<PandoraVariants::Record> &PandoraVariants::GetRecords() noexcept
{
    return records;
}

PrisonVariants::Record *PrisonVariants::FindRecordMutable(const PrisonVariantKey &key) noexcept
{
    for (auto &record : records)
    {
        if (record.key == key)
            return &record;
    }
    return nullptr;
}

const PrisonVariants::Record *PrisonVariants::FindRecord(const PrisonVariantKey &key) noexcept
{
    for (const auto &record : records)
    {
        if (record.key == key)
            return &record;
    }
    return nullptr;
}

BOOL PrisonVariants::GetKey(const H3RmgObjectGenerator *generator, PrisonVariantKey &key) noexcept
{
    if (!generator || generator->type != eObject::PRISON)
        return FALSE;

    key.experience = reinterpret_cast<const _RMGObjGenPrison_ *>(generator)->Exp;
    return TRUE;
}

H3String PrisonVariants::GetPersistentKey(const PrisonVariantKey &key)
{
    return H3String::Format("%d", key.experience);
}

H3String PrisonVariants::GetIniSectionName(const PrisonVariantKey &key)
{
    return H3String::Format("62_0_prison.%s_0", GetPersistentKey(key).String());
}

void PrisonVariants::RegisterDefault(const H3RmgObjectGenerator *generator)
{
    PrisonVariantKey key;
    if (!GetKey(generator, key))
        return;

    if (FindRecord(key))
        return;

    Record newRecord;
    newRecord.key = key;
    newRecord.virtualSubtype = static_cast<INT32>(records.size());
    if (generator->subtype >= RMGObjectInfo::defaultRMGObjectsInfoByType[generator->type].size())
    {
        RMGObjectInfo::defaultRMGObjectsInfoByType[generator->type].resize(generator->subtype + 1);
        RMGObjectInfo::defaultRMGObjectsInfoByType[generator->type][generator->subtype] = {generator->type,
                                                                                           generator->subtype};
    }
    newRecord.defaultInfo = RMGObjectInfo::DefaultObjectInfo(generator->type, generator->subtype);
    // Exp identifies the prison variant, while the editable RMG value is the
    // base generator's value field.
    newRecord.defaultInfo.value = generator->value;
    if (newRecord.defaultInfo.density == RMGObjectInfo::UNDEFINED)
        newRecord.defaultInfo.density = generator->density;
    newRecord.defaultInfo.Clamp();
    newRecord.currentInfo = newRecord.defaultInfo;
    records.emplace_back(newRecord);
}

void PrisonVariants::LoadUserProperties()
{

    for (auto &record : records)
    {
        record.currentInfo = record.defaultInfo;
        const H3String sectionName = GetIniSectionName(record.key);
        for (size_t i = 0; i < RMGObjectInfo::DATA_SIZE; ++i)
        {

            if (Era::ReadStrFromIni(RMGObjectInfo::PROPERTY_NAMES[i], sectionName.String(),
                                    RMGObjectInfo::INI_FILE_PATH, RMGObjectInfo::localBuffer))
            {
                record.currentInfo.data[i] = atoi(RMGObjectInfo::localBuffer);
            }
        }
        record.currentInfo.Clamp();
    }
}

const PrisonVariants::Record *PrisonVariants::Find(const H3RmgObjectGenerator *generator) noexcept
{
    PrisonVariantKey key;
    return GetKey(generator, key) ? FindRecord(key) : nullptr;
}

PrisonVariants::Record *PrisonVariants::FindMutable(const H3RmgObjectGenerator *generator) noexcept
{
    PrisonVariantKey key;
    return GetKey(generator, key) ? FindRecordMutable(key) : nullptr;
}

int PrisonVariants::GetVirtualSubtype(const H3RmgObjectGenerator *generator) noexcept
{
    const Record *record = Find(generator);
    return record ? record->virtualSubtype : (generator ? generator->subtype : eObject::NO_OBJ);
}

BOOL PrisonVariants::WriteToINI(const H3RmgObjectGenerator *generator, const RMGObjectInfo &info,
                                LPCSTR iniPath) noexcept
{
    const Record *record = Find(generator);
    if (!record)
        return FALSE;

    BOOL success = TRUE;
    const H3String sectionName = GetIniSectionName(record->key);
    for (size_t i = 0; i < RMGObjectInfo::DATA_SIZE; ++i)
    {
        if (info.data[i] != record->defaultInfo.data[i] &&
            !Era::WriteStrToIni(RMGObjectInfo::PROPERTY_NAMES[i], std::to_string(info.data[i]).c_str(),
                                sectionName.String(), iniPath))
        {
            success = FALSE;
        }
    }
    return success;
}

H3String PrisonVariants::GetDisplayName(const H3RmgObjectGenerator *generator)
{
    PrisonVariantKey key;
    if (!GetKey(generator, key))
        return H3String(RMGObjectInfo::GetObjectName(eObject::PRISON, 0));

    const H3String baseName = RMGObjectInfo::GetObjectName(eObject::PRISON, 0);
    bool readSuccess = false;
    const LPCSTR format = EraJS::read(PRISON_NAME_JSON_KEY, readSuccess);
    return readSuccess && format && *format ? H3String::Format(format, baseName.String(), key.experience) : baseName;
}

const std::vector<PrisonVariants::Record> &PrisonVariants::GetRecords() noexcept
{
    return records;
}

namespace editor
{
RMGObjectsEditor *RMGObjectsEditor::instance = nullptr;
GeneratedInfo RMGObjectsEditor::generatedInfo;

RMGObjectsEditor::RMGObjectsEditor() : IGamePatch(globalPatcher->CreateInstance("EraPlugin.RMG.ObjectEditor.daemon_n"))
{
    CreatePatches();
}

void RMGObjectsEditor::Init(const INT16 *maxSubtypes)
{
    auto &editor = Get();
    editor.InitDefaultProperties(maxSubtypes);

    // Finish loading before the dialog or generation can use/edit this data.
    RMGObjectInfo::LoadUserProperties();
}

bool RMGObjectsEditor::GetTypeLimits(int type, TypeGenerationLimits &out) noexcept
{
    if (!generatedInfo.IsInited() || type < 0 || type >= H3_MAX_OBJECTS || type == eObject::SEER_HUT)
        return false;

    const auto &info = instance->limitsInfo;
    out = {reinterpret_cast<const int *>(info.RMG_ObjectTypeMapLimit)[type],
           reinterpret_cast<const int *>(info.RMG_ObjectTypeZoneLimit)[type]};
    return true;
}

bool RMGObjectsEditor::SetTypeLimits(int type, int mapLimit, int zoneLimit) noexcept
{
    if (!generatedInfo.IsInited() || type < 0 || type >= H3_MAX_OBJECTS || type == eObject::SEER_HUT)
        return false;

    const auto &info = instance->limitsInfo;
    const auto limits = NormalizeTypeLimits(mapLimit, zoneLimit);
    reinterpret_cast<int *>(info.RMG_ObjectTypeMapLimit)[type] = limits.map;
    reinterpret_cast<int *>(info.RMG_ObjectTypeZoneLimit)[type] = limits.zone;
    return true;
}

bool RMGObjectsEditor::GetObjectLimits(int type, int subtype, bool pandoraVariant, TypeGenerationLimits &out) noexcept
{
    return generatedInfo.GetLimits(type, subtype, pandoraVariant, out);
}

bool RMGObjectsEditor::SetObjectLimits(int type, int subtype, bool pandoraVariant, int mapLimit, int zoneLimit) noexcept
{
    TypeGenerationLimits typeLimits;
    if (!GetTypeLimits(type, typeLimits))
        return false;
    return generatedInfo.SetLimits(type, subtype, pandoraVariant,
                                   NormalizeTypeLimits(std::min(mapLimit, typeLimits.map), zoneLimit));
}

void RMGObjectsEditor::InitDefaultProperties(const INT16 *maxSubtypes)
{

    // set globalData array default size

    // get default limit from original code
    const int defaultLimit = IntAt(0x538232 + 1);

    std::fill(std::begin(limitsInfo.mapTypesLimit), std::end(limitsInfo.mapTypesLimit), defaultLimit);
    std::fill(std::begin(limitsInfo.zoneTypeLimits), std::end(limitsInfo.zoneTypeLimits), defaultLimit);
    std::fill(std::begin(limitsInfo.zoneLimitsPerSubtype), std::end(limitsInfo.zoneLimitsPerSubtype), false);

    // repeat original setting default code
    struct Limit
    {
        eObject type;
        INT32 value;
    };

    Limit *limit = reinterpret_cast<Limit *>(0x640728);
    for (size_t i = 0; i < 30; ++i)
    {
        limitsInfo.mapTypesLimit[limit[i].type] = limit[i].value;
    }

    limit = reinterpret_cast<Limit *>(0x640818);
    for (size_t i = 0; i < 24; ++i)
    {
        limitsInfo.zoneTypeLimits[limit[i].type] = limit[i].value;
    }
    // Prison limits are handled by MGF.
    // limitsInfo.mapTypesLimit[eObject::PRISON] = 100;
    // limitsInfo.zoneTypeLimits[eObject::PRISON] = 5;
    globalExportOverrides = {};
    globalExportOverrides.inherited[rmgExport::MAP] = defaultLimit;
    globalExportOverrides.inherited[rmgExport::ZONE] = defaultLimit;
    for (int type = 0; type < H3_MAX_OBJECTS; ++type)
    {
        typeExportOverrides[type] = {};
        typeExportOverrides[type].inherited = {
            {true, limitsInfo.mapTypesLimit[type], limitsInfo.zoneTypeLimits[type], -1, -1}};
    }
    // init global defaults for all objects
    bool readSucces = false;
    const int mapGlobalLimitDefault = EraJS::readInt("RMG.objectGeneration.map", readSucces);
    if (readSucces)
    {
        globalExportOverrides.Set(rmgExport::MAP, mapGlobalLimitDefault);
        for (auto &type : typeExportOverrides)
        {
            if (type.inherited[rmgExport::MAP] != mapGlobalLimitDefault)
                globalExportOverrides.required |= 1U << rmgExport::MAP;
            type.inherited[rmgExport::MAP] = mapGlobalLimitDefault;
        }
        std::fill(std::begin(limitsInfo.mapTypesLimit), std::end(limitsInfo.mapTypesLimit), mapGlobalLimitDefault);
    }

    const int zoneGlobalLimitDefault = EraJS::readInt("RMG.objectGeneration.zone", readSucces);
    if (readSucces)
    {
        globalExportOverrides.Set(rmgExport::ZONE, zoneGlobalLimitDefault);
        for (auto &type : typeExportOverrides)
        {
            if (type.inherited[rmgExport::ZONE] != zoneGlobalLimitDefault)
                globalExportOverrides.required |= 1U << rmgExport::ZONE;
            type.inherited[rmgExport::ZONE] = zoneGlobalLimitDefault;
        }
        std::fill(std::begin(limitsInfo.zoneTypeLimits), std::end(limitsInfo.zoneTypeLimits), zoneGlobalLimitDefault);
        std::fill(std::begin(limitsInfo.zoneLimitsPerSubtype), std::end(limitsInfo.zoneLimitsPerSubtype), true);
    }

    // Map overrides remain aggregate type caps. Zone overrides are defaults
    // for each subtype and must not become shared native zone caps.
    for (int type = 0; type < H3_MAX_OBJECTS; ++type)
    {
        if (type == eObject::SEER_HUT)
            continue;

        const H3String mapKey = H3String::Format(RMGObjectInfo::OBJECT_TYPE_PROPERTY_JSON_KEY_FORMAT, type, "map");
        const int mapLimit = EraJS::readInt(mapKey.String(), readSucces);
        if (readSucces)
            limitsInfo.mapTypesLimit[type] = mapLimit;
        const H3String zoneKey = H3String::Format(RMGObjectInfo::OBJECT_TYPE_PROPERTY_JSON_KEY_FORMAT, type, "zone");
        const int zoneLimit = EraJS::readInt(zoneKey.String(), readSucces);
        if (readSucces)
        {
            limitsInfo.zoneTypeLimits[type] = zoneLimit;
            limitsInfo.zoneLimitsPerSubtype[type] = true;
        }

        const auto normalized = NormalizeTypeLimits(limitsInfo.mapTypesLimit[type], limitsInfo.zoneTypeLimits[type]);
        limitsInfo.mapTypesLimit[type] = normalized.map;
        limitsInfo.zoneTypeLimits[type] = normalized.zone;
    }

    RMGObjectInfo::InitDefaultProperties(limitsInfo, maxSubtypes);

    // init pseudoGenerator

    // pseudoH3RmgRandomMapGenerator.keyMasters.RemoveAll();

    isPseudoGeneration = true;
    // pseudoH3RmgRandomMapGenerator.objectPrototypes[eObject::KEYMASTER] =
    // P_Game->mainSetup.objectLists[eObject::KEYMASTER];
    PseudoH3RmgRandomMapGenerator pseudoH3RmgRandomMapGenerator;

    THISCALL_1(void, 0x539000, &pseudoH3RmgRandomMapGenerator); // RMG__CreateObjectGenerators
    originalRMGObjectGenerators = pseudoH3RmgRandomMapGenerator.objectGenerators;
    // originalRMGObjectGenerators = &originalRMGObjectGeneratorsA;

    isPseudoGeneration = false;
}

const H3Vector<H3RmgObjectGenerator *> *RMGObjectsEditor::GetObjectGeneratorsList() const noexcept
{
    return &originalRMGObjectGenerators; // .objectGenerators;
}

RMGObjectsEditor &RMGObjectsEditor::Get() noexcept
{
    if (instance == nullptr)
        instance = new RMGObjectsEditor();

    return *instance;
    // new RMGObjectsEditor();
}

void __stdcall RMGObjectsEditor::RMG__CreateObjectGenerators(HiHook *h, H3RmgRandomMapGenerator *rmgStruct)
{
    auto &editor = RMGObjectsEditor::Get();

    // call default function to create rmg gen list first
    THISCALL_1(void, h->GetDefaultFunc(), rmgStruct);

    // then get objGen vector
    if (H3Vector<H3RmgObjectGenerator *> *rmgObjectsList = &rmgStruct->objectGenerators)
    {
        // and add objects by properly allocated memory m_size and types (this case is CB)
        auto &manager = extendersManager::ObjectExtenderManager::Get();

        const BOOL isPseudoGeneration = editor.isPseudoGeneration;

        if (isPseudoGeneration)
            for (const auto *generator : *rmgObjectsList)
                RMGObjectInfo::CaptureNativeExportDefaults(generator);

        manager.AddObjectsToObjectGenList(rmgObjectsList, isPseudoGeneration);

        // add scrolls level 6
        if (H3RmgObjectGenerator *objScrollGen = H3ObjectAllocator<_RMGObjGenScroll_>().allocate(1))
        {
            THISCALL_3(H3RmgObjectGenerator *, 0x0535390, objScrollGen, _RMGObjGenScroll_::MAP_CONTROL_SPELL_LEVEL,
                       _RMGObjGenScroll_::MAP_CONTROL_SPELL_VALUE);
            rmgObjectsList->Push(objScrollGen);
        }

        editor.SetMapControlSpellLevels(true);

        // edit current objects by type/subtype
        if (isPseudoGeneration)
        {

            for (auto rmgObjGen : *rmgObjectsList)
            {
                if (rmgObjGen->type == eObject::SEER_HUT)
                    continue;

                RMGObjectInfo::InitFromRmgObjectGenerator(rmgObjGen);
            }
        }
        else
        {
            // if map generation we affect the real array with new data

            // create vector with assumed to create objects;
            editor.editedRMGObjectGenerators.RemoveAll();
            // check if we have full random
            const BOOL randomizeProperties = rmgdlg::RMG_SettingsDlg::completelyRandomIsPressed;

            // affects only data from SettingsDlg
            if (randomizeProperties)
            {
                auto &storedCurrentObjects = editor.storedCurrentObjects;
                // and start to make dirt
                auto &allDlgObjects = rmgdlg::RMG_SettingsDlg::GetObjectAttributes();

                storedCurrentObjects.clear();
                for (const auto &page : allDlgObjects)
                {
                    for (const auto &obj : page)
                    {
                        const H3RmgObjectGenerator *generator = obj.objectGenerator;
                        if (!generator)
                            continue;

                        const RMGObjectInfo &currentObject = RMGObjectInfo::CurrentObjectInfo(generator);
                        storedCurrentObjects.push_back({generator, currentObject});

                        RMGObjectInfo randomizedObject = currentObject;
                        randomizedObject.SetRandom(RMGObjectInfo::DefaultObjectInfo(generator));
                        randomizedObject.Clamp();
                        RMGObjectInfo::SetCurrentObjectInfo(generator, randomizedObject);
                    }
                }
            }

            // init variables;
            for (auto rmgObjGen : *rmgObjectsList)
            {
                // skip changes for some objects to not break native map generation
                switch (rmgObjGen->type)
                {
                case eObject::PRISON: // temporary disable prisons generation;
                    continue;
                case eObject::SEER_HUT:
                    editor.editedRMGObjectGenerators.Add(rmgObjGen);
                    continue;

                default:
                    break;
                }

                const RMGObjectInfo &rmgObjInfo = RMGObjectInfo::CurrentObjectInfo(rmgObjGen);
                // if object is enabled
                if (rmgObjInfo.enabled)
                {
                    if (rmgObjInfo.density > 0)
                        rmgObjGen->density = rmgObjInfo.density;
                    if (rmgObjInfo.value != RMGObjectInfo::UNDEFINED)
                        rmgObjGen->value = rmgObjInfo.value;

                    // add into list generated list
                    editor.editedRMGObjectGenerators.Add(rmgObjGen);
                }
            }

            // after list is created
            // swap vectors between each other to use edited values
            std::swap(rmgStruct->objectGenerators, editor.editedRMGObjectGenerators);
        }
        editor.SetMapControlSpellLevels(false);
    }
}
void RMGObjectsEditor::SetMapControlSpellLevels(const BOOL setNewLevels, const BOOL blockWaterSpells) noexcept
{
    if (setNewLevels)
    {
        savedSpellLevels[eSpell::SUMMON_BOAT] = P_Spell[eSpell::SUMMON_BOAT].level;
        savedSpellLevels[eSpell::SCUTTLE_BOAT] = P_Spell[eSpell::SCUTTLE_BOAT].level;

        savedSpellLevels[eSpell::FLY] = P_Spell[eSpell::FLY].level;
        savedSpellLevels[eSpell::WATER_WALK] = P_Spell[eSpell::WATER_WALK].level;
        savedSpellLevels[eSpell::DIMENSION_DOOR] = P_Spell[eSpell::DIMENSION_DOOR].level;
        savedSpellLevels[eSpell::TOWN_PORTAL] = P_Spell[eSpell::TOWN_PORTAL].level;

        P_Spell[eSpell::FLY].level = _RMGObjGenScroll_::MAP_CONTROL_SPELL_LEVEL;
        P_Spell[eSpell::WATER_WALK].level = _RMGObjGenScroll_::MAP_CONTROL_SPELL_LEVEL;
        P_Spell[eSpell::DIMENSION_DOOR].level = _RMGObjGenScroll_::MAP_CONTROL_SPELL_LEVEL;
        P_Spell[eSpell::TOWN_PORTAL].level = _RMGObjGenScroll_::MAP_CONTROL_SPELL_LEVEL;
        if (blockWaterSpells)
        {
            P_Spell[eSpell::SUMMON_BOAT].level = _RMGObjGenScroll_::BANNED_SPELL_LEVEL;
            P_Spell[eSpell::SCUTTLE_BOAT].level = _RMGObjGenScroll_::BANNED_SPELL_LEVEL;
            P_Spell[eSpell::WATER_WALK].level = _RMGObjGenScroll_::BANNED_SPELL_LEVEL;
        }
    }
    else
    {
        P_Spell[eSpell::SUMMON_BOAT].level = savedSpellLevels[eSpell::SUMMON_BOAT];
        P_Spell[eSpell::SCUTTLE_BOAT].level = savedSpellLevels[eSpell::SCUTTLE_BOAT];

        P_Spell[eSpell::FLY].level = savedSpellLevels[eSpell::FLY];
        P_Spell[eSpell::WATER_WALK].level = savedSpellLevels[eSpell::WATER_WALK];
        P_Spell[eSpell::DIMENSION_DOOR].level = savedSpellLevels[eSpell::DIMENSION_DOOR];
        P_Spell[eSpell::TOWN_PORTAL].level = savedSpellLevels[eSpell::TOWN_PORTAL];
    }
}

_LHF_(RMGObjectsEditor::RMG__ZoneGeneration__AfterObjectTypeZoneLimitCheck)
{

    // check if allowed generate that type by zone/map
    if (generatedInfo.IsInited() && c->flags.SF != c->flags.OF)
    {
        if (auto *objGen = reinterpret_cast<H3RmgObjectGenerator *>(c->ecx))
        {

            // zone id where assumed to generate that object
            const int zoneId = IntAt(c->ebp - 0x34);

            // check if numer of placed this object'type/subtypes on the whole map is more than allowed
            if (generatedInfo.ObjectCantBeGenerated(objGen, zoneId))
            {

                // set flag that limit is exceeded
                c->flags.SF = c->flags.OF;
            }
        }
    }

    return EXEC_DEFAULT;
}

// Placed objects counter
_LHF_(RMGObjectsEditor::RMG__RMGObject_AtPlacement)
{
    if (generatedInfo.IsInited())
    {
        // Get generated and placed RMG object from stack
        const H3RmgObject *rmgObject = *reinterpret_cast<H3RmgObject **>(c->ebp + 0x8);
        // increase counter
        auto &prototype = rmgObject->properties->prototype;
        switch (prototype->type)
        {
        case eObject::PRISON: // Prison counting is handled by MGF.
        case eObject::SEER_HUT:
            break;
        case eObject::PANDORAS_BOX: {
            const int virtualSubtype = generatedInfo.TakeGeneratedObjectVirtualSubtype(rmgObject);
            generatedInfo.IncreaseObjectsCounters(prototype, c->ecx, virtualSubtype);
            break;
        }
        case eObject::SPELL_SCROLL: {
            const int spellLevel = generatedInfo.TakeGeneratedObjectVirtualSubtype(rmgObject);
            if (spellLevel >= 0)
                generatedInfo.IncreaseObjectsCounters(prototype, c->ecx, spellLevel);
            break;
        }
        case eObject::TRADING_POST_SNOW:
            // fix generated snow trade posts counnter
            prototype->type = eObject::TRADING_POST;
            generatedInfo.IncreaseObjectsCounters(prototype, c->ecx);
            prototype->type = eObject::TRADING_POST_SNOW;
            break;
        default:
            generatedInfo.IncreaseObjectsCounters(prototype, c->ecx);

            break;
        }
    }

    return EXEC_DEFAULT;
}

void __stdcall RMGObjectsEditor::RMG__InitGenZones(HiHook *h, const H3RmgRandomMapGenerator *rmg,
                                                   const H3RmgTemplate *RmgTemplate)
{

#ifdef _DEBUG
    constexpr int TEST_SEED = 23432434;
    // srand(GetTime());
    // const unsigned char objectGenAttemps = rand() % 100 + 3;
    // ByteAt(0x0546A6F + 2) = objectGenAttemps;
    // H3Messagebox(Era::IntToStr(objectGenAttemps).c_str());

    const_cast<H3RmgRandomMapGenerator *>(rmg)->randomSeed = TEST_SEED;
    H3Random::SetRandomSeed(rmg->randomSeed);
    CDECL_1(void, 0x61841F, TEST_SEED);
#endif // _DEBUG

    THISCALL_2(void, h->GetDefaultFunc(), rmg, RmgTemplate);

    auto &editor = Get();
    if (!editor.isPseudoGeneration)
        editor.BeforeMapGeneration(rmg);
}

void RMGObjectsEditor::BeforeMapGeneration(const H3RmgRandomMapGenerator *rmgStruct)
{
    // create limits counters
    generatedInfo.Assign(rmgStruct, RMGObjectInfo::CurrentObjectInfos());
    if (generatedInfo.IsFor(rmgStruct))
    {
        // MGF manages the native prison limits based on the available heroes.
        nativeTypeLimits.Apply(reinterpret_cast<int *>(limitsInfo.RMG_ObjectTypeMapLimit),
                               reinterpret_cast<int *>(limitsInfo.RMG_ObjectTypeZoneLimit), limitsInfo.mapTypesLimit,
                               limitsInfo.zoneTypeLimits, limitsInfo.zoneLimitsPerSubtype, eObject::SEER_HUT,
                               eObject::PRISON);
    }

    // store spell levels
    SetMapControlSpellLevels(true, !(rmgStruct->waterAmount));

    // change guard ai values
    auto &monstersInfo = RMGObjectInfo::currentRMGObjectsInfoByType[eObject::MONSTER];
    for (auto &info : monstersInfo)
    {
        if (info.value != RMGObjectInfo::UNDEFINED)
        {
            std::swap(info.value, P_CreatureInformation[info.subtype].aiValue);
        }
    }
}

void __stdcall RMGObjectsEditor::RMG__AfterMapGenerated(HiHook *h, H3RmgRandomMapGenerator *rmgStruct)
{
    //  clear filled data;
    Get().AfterMapGeneration(rmgStruct);

    THISCALL_1(void, h->GetDefaultFunc(), rmgStruct);
}
void RMGObjectsEditor::AfterMapGeneration(H3RmgRandomMapGenerator *rmgStruct) noexcept
{
    if (generatedInfo.IsFor(rmgStruct))
    {
        generatedInfo.Clear();
        nativeTypeLimits.Restore();
    }

    auto &monstersInfo = RMGObjectInfo::currentRMGObjectsInfoByType[eObject::MONSTER];
    for (auto &info : monstersInfo)
    {
        if (info.value != RMGObjectInfo::UNDEFINED)
        {
            std::swap(info.value, P_CreatureInformation[info.subtype].aiValue);
        }
    }
    auto &storedCurrentObjects = Get().storedCurrentObjects;

    if (storedCurrentObjects.size())
    {
        for (const auto &storedObject : storedCurrentObjects)
        {
            if (storedObject.generator)
                RMGObjectInfo::SetCurrentObjectInfo(storedObject.generator, storedObject.info);
        }
        storedCurrentObjects.clear();
    }
    // swap rmgGenerators list back
    std::swap(rmgStruct->objectGenerators, editedRMGObjectGenerators);

    editedRMGObjectGenerators.RemoveAll();

    // restore changed spell levels
    SetMapControlSpellLevels(false);
}

// Keep the generator level with the scroll until placement.
H3RmgObject *__stdcall RMGObjectsEditor::RMG__RMGObjGenScroll__CreateObject(HiHook *h, _RMGObjGenScroll_ *scrollGen,
                                                                            H3RmgObjectPropsRef *ref,
                                                                            H3RmgRandomMapGenerator *rmg,
                                                                            H3RmgZoneGenerator *zoneGen) noexcept

{

    H3RmgObject *rmgObject = THISCALL_4(H3RmgObject *, h->GetDefaultFunc(), scrollGen, ref, rmg, zoneGen);
    if (generatedInfo.IsFor(rmg))
        generatedInfo.RememberGeneratedObjectVariant(rmgObject, scrollGen);
    return rmgObject;
}

H3RmgObject *__stdcall RMGObjectsEditor::RMG__RMGObjGenPandora__CreateObject(HiHook *h, H3RmgObjectGenerator *generator,
                                                                             H3RmgObjectPropsRef *ref,
                                                                             H3RmgRandomMapGenerator *rmg,
                                                                             H3RmgZoneGenerator *zoneGen) noexcept
{
    H3RmgObject *rmgObject = THISCALL_4(H3RmgObject *, h->GetDefaultFunc(), generator, ref, rmg, zoneGen);
    if (rmgObject)
        generatedInfo.RememberGeneratedObjectVariant(rmgObject, generator);
    return rmgObject;
}

// fixes for different RMG bugs/stuff
namespace fixes
{
_LHF_(RMGObjGenScroll__AtRandomSelection)
{
    const _RMGObjGenScroll_ *scrollGen = reinterpret_cast<const _RMGObjGenScroll_ *>(c->edi);
    if (!c->esi && scrollGen && scrollGen->spellLevel == _RMGObjGenScroll_::MAP_CONTROL_SPELL_LEVEL)
    {
        // No filtered spell is available for this plugin's synthetic level-6 scroll generator.
        c->return_address = 0x53547A;
        return NO_EXEC_DEFAULT;
    }

    return EXEC_DEFAULT;
}

_LHF_(RMG__WaterWheelRiver_AtGeneration)
{
    const H3RmgRandomMapGenerator *rmg = c->Ecx<H3RmgRandomMapGenerator *>();
    const H3Point *riverStart = reinterpret_cast<const H3Point *>(c->esp);
    if (rmg && riverStart)
    {
        const H3RmgMap &map = rmg->map;
        if (riverStart->x < 0 || riverStart->x >= map.mapWidth || riverStart->y < 0 || riverStart->y >= map.mapHeight ||
            riverStart->z < 0 || riverStart->z >= map.numberLevels)
        {
            // Stock RMG can place a Water Wheel too close to the map edge and derive an invalid river origin.
            c->esp += sizeof(H3Point);
            c->return_address = 0x549DED;
            return NO_EXEC_DEFAULT;
        }
    }

    return EXEC_DEFAULT;
}

//
_LHF_(RMG__AtSubterranianGatesPrototypeGet)
{

    if (const auto genZone = *reinterpret_cast<H3RmgZoneGenerator **>(c->ebp + 0x8))
    {
        // _RMGObjectPrototypeRef_ *__thiscall RMG_FindObjectPrototype(_RMGStruct_ *this, int ground, eObject type,
        // int subtype)
        const DWORD correctObjectPrototypeRef =
            THISCALL_4(DWORD, 0x546530, c->edi, genZone->ground, eObject::SUBTERRANEAN_GATE, 0);
        if (correctObjectPrototypeRef)
        {
            c->eax = correctObjectPrototypeRef;
            // skip random gate property selection
            c->return_address = 0x005426BE;
            return NO_EXEC_DEFAULT;
        }
    }

    return EXEC_DEFAULT;
}

DWORD correctObjectPrototypeRef = 0;
_LHF_(RMG__AtSecondSubterranianGatesPositioning)

{
    correctObjectPrototypeRef = 0;
    if (const auto genZone = *reinterpret_cast<H3RmgZoneGenerator **>(c->ebp - 0x10))
    {
        // _RMGObjectPrototypeRef_ *__thiscall RMG_FindObjectPrototype(_RMGStruct_ *this, int ground, eObject type,
        // int subtype)
        correctObjectPrototypeRef =
            THISCALL_4(DWORD, 0x546530, IntAt(c->ebp - 0x14), genZone->ground, eObject::SUBTERRANEAN_GATE, 0);

        if (correctObjectPrototypeRef)
        {
            // remove original property
            c->Pop();
            c->Push(correctObjectPrototypeRef);
        }
    }

    return EXEC_DEFAULT;
}

_LHF_(RMG__AtSecondSubterranianGatesPlacement)
{
    if (correctObjectPrototypeRef)
    {
        c->ecx = correctObjectPrototypeRef;
        correctObjectPrototypeRef = 0;
    }
    return EXEC_DEFAULT;
}

_LHF_(RMG__AtQuestArtifactListCounter)
{
    const int artId = c->eax;
    if (artId >= 0 && P_ArtifactSetup[artId].IsPartOfCombo())
    {
        // jump to next art in the loop
        c->return_address = 0x54B9D1;
        return NO_EXEC_DEFAULT;
    }

    return EXEC_DEFAULT;
}
_LHF_(RMG__AtQuestArtifactListSelectRandom)
{
    const int artId = c->eax;
    if (artId >= 0 && P_ArtifactSetup[artId].IsPartOfCombo())
    {
        // jump to next art in the loop
        c->return_address = 0x54BA32;
        return NO_EXEC_DEFAULT;
    }

    return EXEC_DEFAULT;
}

} // namespace fixes

void RMGObjectsEditor::CreatePatches()
{

    // m_isInited = true;
    // Restrain Armour damage reduction at 96% before level 868
    if (!m_isInited)
    {
        // hook used to edit generate objects list data
        _pi->WriteHiHook(0x539000, THISCALL_, RMG__CreateObjectGenerators);
        _pi->WriteHiHook(0x549FCE, THISCALL_, RMG__InitGenZones);

        // hook is used to block object generation
        _pi->WriteLoHook(0x54676B, RMG__ZoneGeneration__AfterObjectTypeZoneLimitCheck);

        _pi->WriteHiHook(0x05353C0, THISCALL_, RMG__RMGObjGenScroll__CreateObject);
        _pi->WriteHiHook(0x0534870, THISCALL_, RMG__RMGObjGenPandora__CreateObject); // monster
        _pi->WriteHiHook(0x0534900, THISCALL_, RMG__RMGObjGenPandora__CreateObject); // experience
        _pi->WriteHiHook(0x0534980, THISCALL_, RMG__RMGObjGenPandora__CreateObject); // gold
        _pi->WriteHiHook(0x0534A10, THISCALL_, RMG__RMGObjGenPandora__CreateObject); // magic

        _pi->WriteLoHook(0x05353F6, fixes::RMGObjGenScroll__AtRandomSelection);
        _pi->WriteLoHook(0x0549DE8, fixes::RMG__WaterWheelRiver_AtGeneration);
        _pi->WriteLoHook(0x540881, RMG__RMGObject_AtPlacement);

        _pi->WriteHiHook(0x5382E0, THISCALL_, RMG__AfterMapGenerated);

        // fixes for subterranian gates
        using namespace fixes;
        // skips random selsection of the gates subtype
        _pi->WriteLoHook(0x05426B5, RMG__AtSubterranianGatesPrototypeGet);

        // creates correct gates prototype corresponding to the ground of the 2nd subterranian gate
        _pi->WriteLoHook(0x05427DA, RMG__AtSecondSubterranianGatesPositioning);
        _pi->WriteLoHook(0x0542937, RMG__AtSecondSubterranianGatesPlacement);
        // Prevent combo art pieces becoming the artifacts for Seer Huts
        _pi->WriteLoHook(0x54B9C0, RMG__AtQuestArtifactListCounter);
        _pi->WriteLoHook(0x54BA1B, RMG__AtQuestArtifactListSelectRandom);

        m_isInited = true;
    }
}

} // namespace editor

void GeneratedInfo::IncreaseObjectsCounters(const H3RmgObjectProperties *prop, const int zoneId,
                                            const int settingsSubtype)
{
    const int subtype = settingsSubtype >= 0 ? settingsSubtype : prop->subtype;
    // Placement also visits objects without a tracked generator (for example, zone connections).
    if (prop->type < 0 || prop->type >= H3_MAX_OBJECTS || subtype < 0 || subtype >= subtypeCounts[prop->type] ||
        zoneId < 0 || UINT(zoneId) >= zoneCount)
        return;
    // increment number of zone generated subtypes of that obj type
    const size_t index3 = static_cast<size_t>(zoneId) * static_cast<size_t>(totalSubtypeCount) +
                          static_cast<size_t>(typeOffsets[prop->type] + subtype);
    eachZoneGeneratedBySubtype[index3]++;

    // increment number of map generated subtypes of that obj type
    const int index2 = typeOffsets[prop->type] + subtype;
    mapGeneratedBySubtype[index2]++;
}

void GeneratedInfo::RememberGeneratedObjectVariant(const H3RmgObject *object, const H3RmgObjectGenerator *generator)
{
    if (!object)
        return;

    if (generator->type == eObject::SPELL_SCROLL)
    {
        const int level = RMGObjectInfo::GetSettingsSubtype(generator);
        if (level >= 0 && level < _RMGObjGenScroll_::BANNED_SPELL_LEVEL)
            generatedObjectVirtualSubtypes[object] = level;
    }
    else if (const auto *record = PandoraVariants::Find(generator))
        generatedObjectVirtualSubtypes[object] = record->virtualSubtype;
}

int GeneratedInfo::TakeGeneratedObjectVirtualSubtype(const H3RmgObject *object) noexcept
{
    const auto it = generatedObjectVirtualSubtypes.find(object);
    if (it == generatedObjectVirtualSubtypes.end())
        return -1;

    const int subtype = it->second;
    generatedObjectVirtualSubtypes.erase(it);
    return subtype;
}

BOOL RMGObjectInfo::Clamp() noexcept
{
    BOOL dataChanged = false;
    // return dataChanged;
    if (type < 0 || subtype < 0)
        return false;

    const int globalMapLimit = editor::RMGObjectsEditor::Get().MaxMapTypeLimit(type);

    if (mapLimit < 0 || mapLimit > globalMapLimit)
    {
        mapLimit = std::max(0, std::min(mapLimit, globalMapLimit));
        dataChanged = true;
    }

    if (zoneLimit < 0 || zoneLimit > mapLimit)
    {
        zoneLimit = std::max(0, std::min(zoneLimit, mapLimit));
        dataChanged = true;
    }
    if (!zoneLimit || !mapLimit)
    {
        // zoneLimit = mapLimit = 0;
        if (enabled)
        {
            enabled = false;
            dataChanged = true;
        }
    }
    if (density < -1)
    {
        density = -1;
        // sot we disable object that case

        enabled = false;
        dataChanged = true;
    }
    else if (density == 0) // it will crash the game otherwise
    {
        if (enabled)
        {
            enabled = false;
            dataChanged = true;
        }
    }
    else if (density > 99999)
    {
        density = 99999;
        enabled = true;
    }

    if (value < -1)
    {
        value = -1;
        dataChanged = true;
    }

    // enabled= value > 0 && density > 0 && mapLimit > 0 && zoneLimit > 0;
    return dataChanged;
}

void RMGObjectInfo::RestoreDefault() noexcept
{
    if (type != eObject::NO_OBJ && subtype != eObject::NO_OBJ)
    {
        *this = defaultRMGObjectsInfoByType[type][subtype];
    }
}

void RMGObjectInfo::SetRandom() noexcept
{
    SetRandom(defaultRMGObjectsInfoByType[type][subtype]);
}

void RMGObjectInfo::SetRandom(const RMGObjectInfo &defaultInfo) noexcept
{
    RMGObjectInfo tempObjInfo = defaultInfo;

    for (size_t i = 0; i < 5; i++)
    {
        if (tempObjInfo.data[i] < 2)
        {
            tempObjInfo.data[i] = 2;
        }
        //	temp.data[i] = rand() % temp.data[i];
    }
    tempObjInfo.enabled = rand() & 1;

    for (size_t i = 1; i < 3; i++)
    {
        if (tempObjInfo.data[i] > 1)
        {
            tempObjInfo.data[i] = tempObjInfo.data[i] > 100 ? rand() % 100 / i : rand() % tempObjInfo.data[i];
        }
        else
        {
            tempObjInfo.data[i] = rand() & 1;
        }
        // tempObjInfo.data[i] <<= i;
    }

    if (tempObjInfo.value > 0)
    {
        if (int t = rand() % 15)
        {
            tempObjInfo.value *= t;
            tempObjInfo.value >>= rand() % 5;
        }
    }
    if (tempObjInfo.density > 0)
    {
        if (int t = rand() % 15)
        {
            tempObjInfo.density *= t;
            tempObjInfo.density >>= rand() % 5;
        }
    }

    tempObjInfo.Clamp();

    *this = tempObjInfo;
}
void RMGObjectInfo::SetRandom(const RMGTemplateLimits &templateInfo) noexcept
{
    SetRandom();
}
void RMGObjectInfo::MakeReal() const noexcept
{
    if (type != eObject::NO_OBJ && subtype != eObject::NO_OBJ)
        currentRMGObjectsInfoByType[type][subtype] = *this;
}

LPCSTR RMGObjectInfo::GetRmgTypeDescription() const noexcept
{
    return EraJS::read(H3String::Format("RMG.objectGeneration.%d.text.rmg", type).String());
}
LPCSTR RMGObjectInfo::GetRmgSubtypeDescription() const noexcept
{
    return EraJS::read(H3String::Format("RMG.objectGeneration.%d.%d.text.rmg", type, subtype).String());
}
RMGObjectInfo::RMGObjectInfo(const INT32 type, const INT32 subtype) : RMGObjectProperties(type, subtype)
{
    enabled = true;
}

RMGObjectInfo::RMGObjectInfo() : RMGObjectInfo(eObject::NO_OBJ, eObject::NO_OBJ)
{
}
LPCSTR RMGObjectInfo::GetName() const noexcept
{
    return GetObjectName(type, subtype);
}
LPCSTR RMGObjectInfo::GetDescription() const noexcept
{
    return GetObjectDescription(type, subtype);
}
BOOL RMGObjectInfo::WriteToINI(LPCSTR iniPath) const noexcept
{
    BOOL success = true;
    constexpr int zoneType = 0;
    H3String &sectionName = H3String::Format(OBJECT_INFO_INI_FORMAT, type, subtype, zoneType);
    // save changed settings only
    for (size_t i = 0; i < DATA_SIZE; i++)
    {
        // if current data isn't same as default
        if (data[i] != defaultRMGObjectsInfoByType[type][subtype].data[i])
        {
            if (!Era::WriteStrToIni(PROPERTY_NAMES[i], std::to_string(data[i]).c_str(), sectionName.String(), iniPath))
                success = false;
        }
    }

    return success;
}

BOOL RMGObjectInfo::WriteToINI(const H3RmgObjectGenerator *generator, LPCSTR iniPath) const noexcept
{
    if (PandoraVariants::Find(generator))
        return PandoraVariants::WriteToINI(generator, *this, iniPath);
    if (PrisonVariants::Find(generator))
        return PrisonVariants::WriteToINI(generator, *this, iniPath);
    return WriteToINI(iniPath);
}

inline void RMGObjectInfo::ReadFromINI() noexcept
{

    constexpr int zoneType = 0;

    H3String &sectionName = H3String::Format(OBJECT_INFO_INI_FORMAT, type, subtype, zoneType);

    for (size_t i = 0; i < DATA_SIZE; i++)
    {
        if (Era::ReadStrFromIni(PROPERTY_NAMES[i], sectionName.String(), INI_FILE_PATH,
                                localBuffer)) // used for thread safety in when read from ini/json
        {
            const int iniValue = atoi(localBuffer);
            if (data[i] != iniValue)
            {
                data[i] = iniValue;
            }
        }
    }
}
inline const RMGObjectInfo &RMGObjectInfo::DefaultObjectInfo(const int objType, const int subtype) noexcept
{
    return defaultRMGObjectsInfoByType[objType][subtype];
}
const RMGObjectInfo &RMGObjectInfo::DefaultObjectInfo(const H3RmgObjectGenerator *generator) noexcept
{
    if (const auto *record = PandoraVariants::Find(generator))
        return record->defaultInfo;
    if (const auto *record = PrisonVariants::Find(generator))
        return record->defaultInfo;
    return DefaultObjectInfo(generator->type, GetSettingsSubtype(generator));
}
inline const RMGObjectInfo &RMGObjectInfo::CurrentObjectInfo(const int objType, const int subtype) noexcept
{
    return currentRMGObjectsInfoByType[objType][subtype];
}
const RMGObjectInfo &RMGObjectInfo::CurrentObjectInfo(const H3RmgObjectGenerator *generator) noexcept
{
    if (const auto *record = PandoraVariants::Find(generator))
        return record->currentInfo;
    if (const auto *record = PrisonVariants::Find(generator))
        return record->currentInfo;
    return CurrentObjectInfo(generator->type, GetSettingsSubtype(generator));
}

void RMGObjectInfo::SetCurrentObjectInfo(const H3RmgObjectGenerator *generator, const RMGObjectInfo &info) noexcept
{
    if (auto *record = PandoraVariants::FindMutable(generator))
        record->currentInfo = info;
    else if (auto *record = PrisonVariants::FindMutable(generator))
        record->currentInfo = info;
    else
        currentRMGObjectsInfoByType[generator->type][GetSettingsSubtype(generator)] = info;
}

int RMGObjectInfo::GetSettingsSubtype(const H3RmgObjectGenerator *generator) noexcept
{
    if (PandoraVariants::Find(generator))
        return PandoraVariants::GetVirtualSubtype(generator);
    if (PrisonVariants::Find(generator))
        return PrisonVariants::GetVirtualSubtype(generator);
    if (generator && generator->type == eObject::SPELL_SCROLL)
        return reinterpret_cast<const _RMGObjGenScroll_ *>(generator)->spellLevel;
    return generator ? generator->subtype : eObject::NO_OBJ;
}

inline std::vector<RMGObjectInfo> (&RMGObjectInfo::CurrentObjectInfos())
    [limits::OBJECTS] { return RMGObjectInfo::currentRMGObjectsInfoByType; }

void RMGObjectInfo::InitFromRmgObjectGenerator(const H3RmgObjectGenerator *generator)
{

    PandoraVariantKey pandoraKey;
    if (PandoraVariants::GetKey(generator, pandoraKey))
    {
        PandoraVariants::RegisterDefault(generator);
        return;
    }

    PrisonVariantKey prisonKey;
    if (PrisonVariants::GetKey(generator, prisonKey))
    {
        PrisonVariants::RegisterDefault(generator);
        return;
    }

    const int objType = generator->type;
    const int objSubtype = GetSettingsSubtype(generator);
    auto &objectInfos = defaultRMGObjectsInfoByType[objType];
    const size_t oldSize = objectInfos.size();
    if (objSubtype >= oldSize)
    {
        objectInfos.resize(objSubtype + 1);
        // Generators can arrive in descending subtype order, so initialize the entire new range.
        for (size_t subtype = oldSize; subtype < objectInfos.size(); ++subtype)
            objectInfos[subtype] = {objType, static_cast<int>(subtype)};
    }
    auto &rmgObjInfo = objectInfos[objSubtype];
    // if this is first fucntion call with pseudo generator
    // we collect data

    // only if data isn't taken from json before
    if (rmgObjInfo.density == UNDEFINED)
    {
        rmgObjInfo.density = generator->density;
    }

    if (rmgObjInfo.value == UNDEFINED)
    {
        rmgObjInfo.value = generator->value;
    }

    rmgObjInfo.Clamp();
}

void RMGObjectInfo::CaptureNativeExportDefaults(const H3RmgObjectGenerator *generator)
{
    if (!generator || generator->type < 0 || generator->type >= h3::limits::OBJECTS)
        return;
    const int type = generator->type;
    const int subtype = type == eObject::SPELL_SCROLL ? GetSettingsSubtype(generator) : generator->subtype;
    auto &records = subtypeExportOverrides[type];
    if (subtype < 0 || size_t(subtype) >= records.size())
        return;
    // Dwellings keep automatic valuation as -1; their computed creature AI
    // value is a display/runtime value, not a fixed JSON override.
    const bool dwelling = type == eObject::CREATURE_GENERATOR1 || type == eObject::CREATURE_GENERATOR4;
    records[subtype].CaptureNativeGenerator(dwelling ? -1 : generator->value, generator->density);
}

BOOL RMGObjectInfo::GetExportOverrides(int type, int subtype, EraJS::RmgExportOverridesInfo *info)
{
    if (!info || info->structSize < sizeof(*info) || type == eObject::SEER_HUT)
        return FALSE;
    const rmgExport::Overrides *record = nullptr;
    if (type == -1 && subtype == -1)
        record = &globalExportOverrides;
    else if (type >= 0 && type < h3::limits::OBJECTS)
    {
        if (subtype == -1)
            record = &typeExportOverrides[type];
        else if (subtype >= 0 && size_t(subtype) < subtypeExportOverrides[type].size())
            record = &subtypeExportOverrides[type][subtype];
    }
    if (!record)
        return FALSE;
    *info = EraJS::RmgExportOverridesInfo{};
    info->fieldMask = record->DifferenceMask();
    std::copy(record->configured.begin(), record->configured.end(), info->fields);
    return TRUE;
}

void RMGObjectInfo::InitDefaultProperties(const ObjectLimitsInfo &limitsInfo, const INT16 *maxSubtypes)
{
    RMGObjectInfo *objInfo = nullptr;
    bool readSucces = false;

    for (INT objType = 0; objType < h3::limits::OBJECTS; objType++)
    {
        if (objType == eObject::SEER_HUT)
            continue;

        const int subtypesAmount = maxSubtypes[objType] + 1;
        defaultRMGObjectsInfoByType[objType].resize(subtypesAmount);
        subtypeExportOverrides[objType].assign(subtypesAmount, {});

        int typeData[DATA_SIZE] = {true, limitsInfo.mapTypesLimit[objType], limitsInfo.zoneTypeLimits[objType],
                                   UNDEFINED, UNDEFINED};

        for (size_t keyIndex = 0; keyIndex < DATA_SIZE; keyIndex++)
        {

            // read default data from json for objTypes only
            libc::sprintf(h3_TextBuffer, OBJECT_TYPE_PROPERTY_JSON_KEY_FORMAT, objType, PROPERTY_NAMES[keyIndex]);
            const int data = EraJS::readInt(h3_TextBuffer, readSucces);

            // and if succes
            if (readSucces)
            {
                typeExportOverrides[objType].Set(static_cast<int>(keyIndex), data);
                // put into temp types data array
                typeData[keyIndex] = data;
            }
        }

        // now iterate all the subtpyes of that type
        for (INT objSubtype = 0; objSubtype < subtypesAmount; objSubtype++)
        {
            // get RmgObjectInfo ptr
            objInfo = &defaultRMGObjectsInfoByType[objType][objSubtype];

            // assign IDs to the type and subtype
            objInfo->type = objType;
            objInfo->subtype = objSubtype;
            auto &exportOverrides = subtypeExportOverrides[objType][objSubtype];
            std::copy_n(typeData, DATA_SIZE, exportOverrides.inherited.begin());

            for (size_t keyIndex = 0; keyIndex < DATA_SIZE; keyIndex++)
            {
                libc::sprintf(h3_TextBuffer, OBJECT_SUBTYPE_PROPERTY_JSON_KEY_FORMAT, objType, objSubtype,
                              PROPERTY_NAMES[keyIndex]);

                // read default data from json for the exact subtype
                const int subtypeData = EraJS::readInt(h3_TextBuffer, readSucces);
                if (readSucces)
                    exportOverrides.Set(static_cast<int>(keyIndex), subtypeData);

                // set data according to struct offset
                objInfo->data[keyIndex] = readSucces ? subtypeData : typeData[keyIndex];
            }
        }
    }

    rmgDwellings::InitDefaultValues();
}

void RMGObjectInfo::LoadUserProperties()
{
    // copy default objects to the current one
    for (auto i = 0; i < h3::limits::OBJECTS; i++)
    {
        currentRMGObjectsInfoByType[i] = defaultRMGObjectsInfoByType[i]; // curentSettings;
    }

    for (auto &objInfoVec : currentRMGObjectsInfoByType)
    {
        for (auto &objectInfo : objInfoVec)
        {

            objectInfo.ReadFromINI();
            objectInfo.Clamp();
        }
    }

    PandoraVariants::LoadUserProperties();
    PrisonVariants::LoadUserProperties();
}

LPCSTR RMGObjectInfo::GetObjectName(const H3MapItem *mapItem)
{
    if (mapItem)
    {
        return GetObjectName(mapItem->objectType, mapItem->objectSubtype);
    }
    return h3_NullString;
}
LPCSTR RMGObjectInfo::GetObjectName(const INT32 type, const INT32 subtype)
{
    LPCSTR result = h3_NullString;

    const int creatureBankId = GetCreatureBankIndex(type, subtype);
    if (creatureBankId >= 0)
    {
        return H3CreatureBankSetup::Get()[creatureBankId].name.String();
    }
    LPCSTR jsonString = EraJS::ReadObjectName(type, subtype);
    if (jsonString)
    {
        result = jsonString;
    }
    else if (type >= 0 && type < h3::limits::OBJECTS)
    {
        switch (type)
        {
        case eObject::ARTIFACT:
            result = P_Artifacts[subtype].name;
            break;
        case eObject::BORDERGUARD:
        case eObject::KEYMASTER:
            result = P_TentColors[subtype];
            break;
        case eObject::CREATURE_GENERATOR1:
        case eObject::CREATURE_GENERATOR4:
            result = rmgDwellings::GetName(type, subtype);
            break;
        case eObject::HERO:
            result = P_HeroInfo[subtype].name;
            break;
        case eObject::MINE:
            result = P_MineNames[subtype];
            break;
        case eObject::MONSTER:
        case eObject::RANDOM_MONSTER:
            result = P_Creatures[subtype].namePlural;
            break;
        // case eObject::PYRAMID:
        //     break;
        case eObject::RESOURCE:
            result = P_ResourceName[subtype];
            break;
        case eObject::TOWN:
            result = P_TownNames[subtype];
            break;
        default:
            result = P_ObjectName[type];
            break;
        }
    }

    return result;
}

H3String RMGObjectInfo::GetObjectName(const H3RmgObjectGenerator *generator)
{
    if (PandoraVariants::Find(generator))
        return PandoraVariants::GetDisplayName(generator);
    if (PrisonVariants::Find(generator))
        return PrisonVariants::GetDisplayName(generator);
    return H3String(GetObjectName(generator->type, GetSettingsSubtype(generator)));
}

LPCSTR RMGObjectInfo::GetObjectDescription(const H3MapItem *mapItem)
{
    if (mapItem)
    {
        return GetObjectDescription(mapItem->objectType, mapItem->objectSubtype);
    }
    return h3_NullString;
}
LPCSTR RMGObjectInfo::GetObjectDescription(const INT32 type, const INT32 subtype)
{
    if (LPCSTR description = EraJS::ReadObjectDescription(type, subtype))
        return description;
    return h3_NullString;
}
void GeneratedInfo::Assign(const H3RmgRandomMapGenerator *rmg,
                           std::vector<RMGObjectInfo> (&userRmgInfoSet)[h3::limits::OBJECTS])
{

    Clear();
    const UINT templateBaseZoneAmount = rmg->zoneGenerators.Size();
    if (!templateBaseZoneAmount)
        return;

    UINT totalZoneConnectionsAmount = 0;
    const BOOL hasWater = rmg->waterAmount;
    if (hasWater)
    {
        // adding zone + totalZoneConnectionsAmount cause of water connections for the land zones creation
        std::unordered_set<UINT> connectionZonesIdPairs;

        for (const auto &zoneGen : rmg->zoneGenerators)
        {
            for (const auto &zoneConnection : zoneGen->zoneInfo->connections)
            {
                const H3Position position(zoneConnection.zone->id, zoneGen->zoneInfo->id, 0);
                if (connectionZonesIdPairs.insert(position.Mixed()).second)
                {
                    totalZoneConnectionsAmount++;
                }
            }
        }
    }

    if (totalZoneConnectionsAmount > std::numeric_limits<UINT>::max() - templateBaseZoneAmount)
        throw std::length_error("RMG zone count overflow");
    const UINT zonesAmount = templateBaseZoneAmount + totalZoneConnectionsAmount;
    zoneCount = zonesAmount;

    totalSubtypeCount = 0;
    // Each type needs only its own highest tracked subtype plus one.
    int maxSubtypes[H3_MAX_OBJECTS] = {};

    for (auto *p_ObjGen : rmg->objectGenerators)
    {
        if (!p_ObjGen || p_ObjGen->type < 0 || p_ObjGen->type >= H3_MAX_OBJECTS)
            continue;
        // Prison limits and counters are handled by MGF.
        if (p_ObjGen->type == eObject::SEER_HUT || p_ObjGen->type == eObject::PRISON)
            continue;

        const int objSubtype = RMGObjectInfo::GetSettingsSubtype(p_ObjGen);
        if (objSubtype < 0)
            continue;
        if (objSubtype == std::numeric_limits<int>::max())
        {
            Clear();
            throw std::length_error("RMG subtype range overflow");
        }
        const int objType = p_ObjGen->type;
        // each object gen of that type has higher subtype
        maxSubtypes[objType] = std::max(maxSubtypes[objType], objSubtype + 1);
    }

    for (const auto &record : PandoraVariants::GetRecords())
    {
        if (record.virtualSubtype < 0 || record.virtualSubtype == std::numeric_limits<int>::max())
        {
            Clear();
            throw std::length_error("RMG Pandora subtype range overflow");
        }
        maxSubtypes[eObject::PANDORAS_BOX] = std::max(maxSubtypes[eObject::PANDORAS_BOX], record.virtualSubtype + 1);
    }

    typeOffsets.fill(0);
    for (int type = 0; type < H3_MAX_OBJECTS; ++type)
    {
        subtypeCounts[type] = std::max<int>(0, maxSubtypes[type]);
        if (subtypeCounts[type] > std::numeric_limits<int>::max() - typeOffsets[type])
        {
            Clear();
            throw std::length_error("RMG subtype slot overflow");
        }
        typeOffsets[type + 1] = typeOffsets[type] + subtypeCounts[type];
    }
    totalSubtypeCount = typeOffsets[H3_MAX_OBJECTS];

    const size_t slotCount = static_cast<size_t>(totalSubtypeCount);
    const size_t maxSize = std::numeric_limits<size_t>::max();
    if (slotCount && static_cast<size_t>(zonesAmount) > maxSize / slotCount)
    {
        Clear();
        throw std::length_error("RMG zone slot overflow");
    }
    const size_t zoneCellCount = static_cast<size_t>(zonesAmount) * slotCount;
    if (slotCount > maxSize / sizeof(int) || zoneCellCount > maxSize / sizeof(int))
    {
        Clear();
        throw std::length_error("RMG counter byte size overflow");
    }

    try
    {
        eachZoneGeneratedBySubtype = new int[zoneCellCount];
        mapGeneratedBySubtype = new int[slotCount];
        zoneLimitsBySubtype = new int[slotCount];
        mapLimitsBySubtype = new int[slotCount];
    }
    catch (const std::bad_alloc &)
    {
        Clear();
        throw;
    }

    libc::memset(eachZoneGeneratedBySubtype, 0, zoneCellCount * sizeof(int));
    libc::memset(mapGeneratedBySubtype, 0, slotCount * sizeof(int));
    libc::memset(zoneLimitsBySubtype, 0, slotCount * sizeof(int));
    libc::memset(mapLimitsBySubtype, 0, slotCount * sizeof(int));

    for (const auto &vec : userRmgInfoSet)
    {
        for (const auto &info : vec)
        {
            if (info.type == eObject::PRISON)
                continue;
            const int objSubtype = info.subtype;
            if (info.type < 0 || info.type >= H3_MAX_OBJECTS || objSubtype < 0 ||
                objSubtype >= subtypeCounts[info.type])
                continue;

            const int index2 = typeOffsets[info.type] + objSubtype;
            zoneLimitsBySubtype[index2] = info.zoneLimit;
            mapLimitsBySubtype[index2] = info.mapLimit;
        }
    }

    for (const auto &record : PandoraVariants::GetRecords())
    {
        const int index2 = typeOffsets[eObject::PANDORAS_BOX] + record.virtualSubtype;
        zoneLimitsBySubtype[index2] = record.currentInfo.zoneLimit;
        mapLimitsBySubtype[index2] = record.currentInfo.mapLimit;
    }

    activeRmg = rmg;

}

int GeneratedInfo::FindLimitIndex(int type, int subtype, bool pandoraVariant) const noexcept
{
    if (!activeRmg || type < 0 || type >= H3_MAX_OBJECTS || type == eObject::SEER_HUT || type == eObject::PRISON ||
        subtype < 0 || subtype >= subtypeCounts[type])
        return -1;

    // Variant records take precedence over the base Pandora slots in Assign.
    if (type == eObject::PANDORAS_BOX && !pandoraVariant && size_t(subtype) < PandoraVariants::GetRecords().size())
        return -1;

    for (const auto *generator : activeRmg->objectGenerators)
    {
        if (!generator || generator->type != type)
            continue;
        if ((PandoraVariants::Find(generator) != nullptr) == pandoraVariant &&
            RMGObjectInfo::GetSettingsSubtype(generator) == subtype)
            return typeOffsets[type] + subtype;
    }
    return -1;
}

bool GeneratedInfo::GetLimits(int type, int subtype, bool pandoraVariant,
                              editor::TypeGenerationLimits &out) const noexcept
{
    const int index = FindLimitIndex(type, subtype, pandoraVariant);
    if (index < 0)
        return false;
    out = {mapLimitsBySubtype[index], zoneLimitsBySubtype[index]};
    return true;
}

bool GeneratedInfo::SetLimits(int type, int subtype, bool pandoraVariant, editor::TypeGenerationLimits limits) noexcept
{
    const int index = FindLimitIndex(type, subtype, pandoraVariant);
    if (index < 0)
        return false;
    mapLimitsBySubtype[index] = limits.map;
    zoneLimitsBySubtype[index] = limits.zone;
    return true;
}

BOOL GeneratedInfo::ObjectCantBeGenerated(const H3RmgObjectGenerator *objGen, const int zoneId) const
{
    if (!activeRmg)
        return FALSE;
    // Prison limits are handled by MGF.
    if (objGen->type == eObject::SEER_HUT || objGen->type == eObject::PRISON)
        return FALSE;

    const int subtype = RMGObjectInfo::GetSettingsSubtype(objGen);
    if (objGen->type == eObject::SPELL_SCROLL && (subtype < 0 || subtype >= _RMGObjGenScroll_::BANNED_SPELL_LEVEL))
        return FALSE;

    // increment number of map generated subtypes of that obj type
    if (objGen->type < 0 || objGen->type >= H3_MAX_OBJECTS || subtype < 0 || subtype >= subtypeCounts[objGen->type] ||
        zoneId < 0 || UINT(zoneId) >= zoneCount)
        return TRUE;
    const int index2 = typeOffsets[objGen->type] + subtype;
    // increment number of zone generated subtypes of that obj type
    const size_t index3 = static_cast<size_t>(zoneId) * static_cast<size_t>(totalSubtypeCount) +
                          static_cast<size_t>(index2);
    // return with that simple comparison function
    return mapGeneratedBySubtype[index2] >= mapLimitsBySubtype[index2]
               ? true
               : eachZoneGeneratedBySubtype[index3] >= zoneLimitsBySubtype[index2];
}

void GeneratedInfo::Clear() noexcept
{
    activeRmg = nullptr;
    generatedObjectVirtualSubtypes.clear();
    // MSVC's empty unordered_map can allocate. Clear must also work during
    // bad_alloc recovery, so dropping bucket capacity is best-effort only.
    try
    {
        std::unordered_map<const H3RmgObject *, int>().swap(generatedObjectVirtualSubtypes);
    }
    catch (const std::bad_alloc &)
    {
    }
    delete[] mapGeneratedBySubtype;
    delete[] eachZoneGeneratedBySubtype;
    delete[] zoneLimitsBySubtype;
    delete[] mapLimitsBySubtype;
    mapGeneratedBySubtype = eachZoneGeneratedBySubtype = zoneLimitsBySubtype = mapLimitsBySubtype = nullptr;
    totalSubtypeCount = 0;
    zoneCount = 0;
    typeOffsets.fill(0);
    subtypeCounts.fill(0);
}
