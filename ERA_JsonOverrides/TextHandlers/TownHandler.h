#pragma once
#include "HandlersList.h"

class TownHandler
{

  public:
    struct formats
    {
        static constexpr LPCSTR COMMON_BUILDING_NAME = "era.towns.buildings.%d.name";
        static constexpr LPCSTR COMMON_BUILDING_DESCRIPTION = "era.towns.buildings.%d.description";
        static constexpr LPCSTR TOWN_TYPE_NAME = "era.towns.%d.name";
        static constexpr LPCSTR TOWN_RANDOM_NAME = "era.towns.%d.names.%d";
        static constexpr LPCSTR BUILDING_NAME = "era.towns.%d.buildings.%d.name";
        static constexpr LPCSTR BUILDING_DESCRIPTION = "era.towns.%d.buildings.%d.description";
    };
    static constexpr int NEUTRAL_TOWN_ID = -1; // Neutral town is -1 in JSON, others are indexed
    static constexpr UINT TOWN_TYPES_COUNT = 9;
    static constexpr UINT RANDOM_NAMES_PER_TOWN = 16;
    static constexpr UINT DWELLINGS_PER_TOWN = 14;
    static constexpr UINT SPEC_BUILDINGS_PER_TOWN = 11;

  protected:
    static inline LPCSTR *GetTownDwellingNames() noexcept
    {
        return *reinterpret_cast<LPCSTR **>(0x05B9923 + 2);
    }
    static inline LPCSTR *GetTownDwellingDescriptions() noexcept
    {
        return *reinterpret_cast<LPCSTR **>(0x05B9957 + 2);
    }
    static inline LPCSTR *GetTownSpecBuildingNames() noexcept
    {
        return *reinterpret_cast<LPCSTR **>(0x05B98BC + 2);
    }
    static inline LPCSTR *GetTownSpecBuildingDescriptions() noexcept
    {
        return *reinterpret_cast<LPCSTR **>(0x05B98C7 + 2);
    }
    static inline LPCSTR *GetBlackSmithNames() noexcept
    {
        return *reinterpret_cast<LPCSTR **>(0x05D215A + 1);
    }
    static inline LPCSTR *GetBlackSmithDescriptions() noexcept
    {
        return *reinterpret_cast<LPCSTR **>(0x05D2E64 + 3);
    }
    static inline LPCSTR *GetCommonBuildingNames() noexcept
    {
        return *reinterpret_cast<LPCSTR **>(0x05B97FC + 2);
    }
    static inline LPCSTR *GetCommonBuildingDescriptions() noexcept
    {
        return *reinterpret_cast<LPCSTR **>(0x05B9833 + 2);
    }

    static inline LPCSTR *GetTownNames() noexcept
    {
        // Town_GetName loads the table through the absolute operand of
        // "mov eax, TownNamesArr[eax * 4]". Read that operand instead of
        // duplicating the data address here, so the table may be relocated.
        return *reinterpret_cast<LPCSTR **>(0x005C1854 + 3);
    }

    static inline LPCSTR *GetRandomTownNames() noexcept
    {
        // The random-town generator uses the same table in this instruction.
        // Its disp32 operand is the current address of TOWNNAME.TXT.
        return *reinterpret_cast<LPCSTR **>(0x004CA9D0 + 3);
    }

  public:
    static void OverrideCommonBuildingsText()
    {
        auto commonBuildingNames = GetCommonBuildingNames();
        auto commonBuildingDescriptions = GetCommonBuildingDescriptions();
        for (size_t i = 0; i < eBuildings::SPEC17; i++)
        {
            libc::sprintf(h3_TextBuffer, formats::COMMON_BUILDING_NAME, i);
            EraJS::ReadSingleValue<LPCSTR>(commonBuildingNames[i], h3_TextBuffer);
            libc::sprintf(h3_TextBuffer, formats::COMMON_BUILDING_DESCRIPTION, i);
            EraJS::ReadSingleValue<LPCSTR>(commonBuildingDescriptions[i], h3_TextBuffer);
        }
    }
    static void OverrideTownText(const int townTypeId, const int jsonIndex)
    {
        bool readSuccess = false;
        libc::sprintf(h3_TextBuffer, formats::TOWN_TYPE_NAME, jsonIndex);
        EraJS::ReadSingleValue<LPCSTR>(GetTownNames()[jsonIndex], h3_TextBuffer);

        if (jsonIndex >= 0)
        {
            auto *names = GetRandomTownNames();
            const UINT count = EraJS::GameTables::TownRandomNameCount();
            for (UINT index = 0; index < RANDOM_NAMES_PER_TOWN &&
                                 townTypeId * RANDOM_NAMES_PER_TOWN + index < count; ++index)
            {
                libc::sprintf(h3_TextBuffer, formats::TOWN_RANDOM_NAME, jsonIndex, index);
                EraJS::ReadSingleValue(names[townTypeId * RANDOM_NAMES_PER_TOWN + index], h3_TextBuffer);
            }
        }

        auto *specialNames = GetTownSpecBuildingNames();
        auto *specialDescriptions = GetTownSpecBuildingDescriptions();
        const int specialBlocks = EraJS::GameTables::TownSpecialBuildingCapacity() / SPEC_BUILDINGS_PER_TOWN;
        const int specialTown = jsonIndex < 0 ? specialBlocks - 1 : townTypeId;
        const int specialCount = EraJS::GameTables::TownSpecialBuildingTextCount();
        if (specialTown >= 0 && (jsonIndex < 0 || specialTown < specialBlocks - 1))
            for (UINT index = 0; index < SPEC_BUILDINGS_PER_TOWN; ++index)
            {
                const int stringId = specialTown * SPEC_BUILDINGS_PER_TOWN + index;
                if (stringId >= specialCount) break;
                const int building = index == 10 ? eBuildings::RESOURCE_SILO : eBuildings::SPEC17 + index;
                libc::sprintf(h3_TextBuffer, formats::BUILDING_NAME, jsonIndex, building);
                EraJS::ReadSingleValue<LPCSTR>(specialNames[stringId], h3_TextBuffer, readSuccess);
                libc::sprintf(h3_TextBuffer, formats::BUILDING_DESCRIPTION, jsonIndex, building);
                EraJS::ReadSingleValue<LPCSTR>(specialDescriptions[stringId], h3_TextBuffer, readSuccess);
            }

        if (jsonIndex >= 0 && townTypeId < EraJS::GameTables::TownBlacksmithCount())
        {
            libc::sprintf(h3_TextBuffer, formats::BUILDING_DESCRIPTION, jsonIndex, eBuildings::BLACKSMITH);
            EraJS::ReadSingleValue<LPCSTR>(GetBlackSmithDescriptions()[townTypeId], h3_TextBuffer, readSuccess);
        }

        auto *dwellingNames = GetTownDwellingNames();
        auto *dwellingDescriptions = GetTownDwellingDescriptions();
        const int dwellingBlocks = EraJS::GameTables::TownDwellingTextCapacity() / DWELLINGS_PER_TOWN;
        const int dwellingTown = jsonIndex < 0 ? dwellingBlocks - 1 : townTypeId;
        const int dwellingCount = EraJS::GameTables::TownDwellingTextCount();
        if (dwellingTown >= 0 && (jsonIndex < 0 || dwellingTown < dwellingBlocks - 1))
            for (UINT index = 0; index < DWELLINGS_PER_TOWN; ++index)
            {
                const int stringId = dwellingTown * DWELLINGS_PER_TOWN + index;
                if (stringId >= dwellingCount) break;
                EraJS::ReadTownDwelling(dwellingNames[stringId], jsonIndex, index, false);
                EraJS::ReadTownDwelling(dwellingDescriptions[stringId], jsonIndex, index, true);
            }
    }
    static void Init()
    {

        OverrideCommonBuildingsText();
        const size_t townsCount = H3TownCount::Get();
        // original town types;
        for (size_t i = 0; i < townsCount; i++)
        {
            OverrideTownText(i, i);
        }
        OverrideTownText(townsCount, -1); // Neutral town is -1 in JSON, others are indexed
    }
};
