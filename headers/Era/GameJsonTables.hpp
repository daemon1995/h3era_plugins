#pragma once
// Game executable operands only. The editor has its own adapter and layout.
namespace EraJS
{
namespace GameTables
{
// Patched CRTRAITS allocation/loader bound, including added towns and neutrals.
inline int CreatureCount() noexcept { return (std::max)(0,h3::IntAt(0x4A1657)); }
inline int ArtifactEventCapacity() noexcept { return h3::DwordAt(0x49DD8E + 2) / sizeof(LPCSTR); }
inline LPCSTR *ArtifactEvents() noexcept { return *reinterpret_cast<LPCSTR **>(0x49F51B + 3); }
// The loader's loop bound is allocation capacity, not the number of TXT rows.
// Emerald can raise it beyond ARTEVENT.TXT and leave invalid pointers in the tail.
inline int ArtifactEventTextCount() noexcept
{
    auto *text = *reinterpret_cast<h3::H3TextFile **>(0x696CC0);
    return text ? (std::min)(ArtifactEventCapacity(), static_cast<int>(text->Size())) : 0;
}
// Town-type count is independent of each text table's loader bound. New towns
// can use their own generators without expanding the native TOWNNAME table.
inline int TownTextCount(unsigned resource, int capacity) noexcept
{
    auto *text = *reinterpret_cast<h3::H3TextTable **>(resource);
    return text ? (std::min)(capacity, static_cast<int>(text->CountRows())) : 0;
}
inline int TownRandomNameCount() noexcept { return TownTextCount(0x6A7DF4, h3::DwordAt(0x5B99D7)); }
inline int TownSpecialBuildingCapacity() noexcept { return h3::ByteAt(0x5B98D4); }
inline int TownSpecialBuildingTextCount() noexcept { return TownTextCount(0x6A60A8, TownSpecialBuildingCapacity()); }
inline int TownDwellingTextCapacity() noexcept { return h3::DwordAt(0x5B9964); }
inline int TownDwellingTextCount() noexcept { return TownTextCount(0x6A62F0, TownDwellingTextCapacity()); }
inline int TownBlacksmithCount() noexcept
{
    const unsigned commonNameBytes = h3::ByteAt(0x5B980F);
    if (h3::DwordAt(0x5D2E67) == h3::DwordAt(0x5B9835) + commonNameBytes)
        return (h3::ByteAt(0x5B9846) - commonNameBytes) / sizeof(LPCSTR);
    // A relocated per-town table (new_towns) supplies one entry per town type,
    // without an additional neutral entry.
    return h3::H3TownCount::Get();
}
inline int Dwelling1Capacity() noexcept { return h3::DwordAt(0x405CCE + 2) / sizeof(LPCSTR); }
inline int Dwelling4Capacity() noexcept { return h3::ByteAt(0x405CFE + 2) / sizeof(LPCSTR); }
// This is the constructor's allocation count, not the count of map prototypes.
// A relocator must publish/patch the count as well before extra slots may be read.
inline int CreatureBankCapacity() noexcept { return h3::ByteAt(0x47A3BA + 1); }
inline LPCSTR *HeroBiographies() noexcept { return *reinterpret_cast<LPCSTR **>(0x5B9A18 + 2) + 1; }
} // namespace GameTables
} // namespace EraJS
