#include "GraphicsEnhancements.h"

namespace graphics
{
GraphicsEnhancements *GraphicsEnhancements::instance = nullptr;

_LHF_(Game_AtTownSettingMapItemDef)
{
    if (const auto town = *reinterpret_cast<H3Town **>(c->ebp - 0x8))
    {
        // if castle is not built
        if (!town->IsBuildingBuilt(eBuildings::CASTLE))
        {
            LPCSTR defName = nullptr;

            bool readSucces = false;
            // citadel is built
            if (town->IsBuildingBuilt(eBuildings::CITADEL))
            {
                defName = EraJS::read(H3String::Format("gem_plugin.map_item_view.98.%d.citadel", town->type).String(),
                                      readSucces);
            }
            else // only fort is built
            {
                defName = EraJS::read(H3String::Format("gem_plugin.map_item_view.98.%d.fort", town->type).String(),
                                      readSucces);
            }
            if (readSucces)
            {
                c->edi = reinterpret_cast<int>(defName);
                c->return_address = 0x04C9827;

                return NO_EXEC_DEFAULT;
            }
        }
    }

    return EXEC_DEFAULT;
}

LPCSTR Hero_GetMapItemDefName(const UINT heroId)
{
    bool readSuccess = false;

    // first check unique hero def name
    LPCSTR defName = EraJS::read(H3String::Format("gem_plugin.map_item_view.54.id.%d", heroId).String(), readSuccess);
    // if name is read and not empty
    if (readSuccess && defName && defName[0])
    {
        return defName;
    }

    return nullptr;
}
LPCSTR HeroClass_GetMapItemDefName(const UINT classId, const bool isFemale)
{
    bool readSuccess = false;

    LPCSTR defName = EraJS::read(
        H3String::Format("gem_plugin.map_item_view.54.class.%d.%d", classId, isFemale).String(), readSuccess);
    // if name is read and not empty
    if (readSuccess && defName && defName[0])
        return defName;

    return nullptr;
}
H3LoadedDef *GraphicsEnhancements::Hero_GetMapItemDef(const H3Hero *hero) noexcept
{

    if (!hero)
        return nullptr;

    H3LoadedDef *result = nullptr;
    // first set hero def by id
    if (hero->id >= 0 && hero->id < MAX_UNIQUE_HEROES && (result = instance->uniqueHeroDefs[hero->id]))
        return result;
    // if empty set hero def by class
    if (hero->isFemale >= 0 && hero->isFemale < 2 && hero->hero_class >= 0 && hero->hero_class < MAX_UNIQUE_CLASSES &&
        (result = instance->heroClassDefs[hero->isFemale][hero->hero_class]))
        return result;
    return result;
}
namespace
{
// Load before releasing the previous reference: the resource manager may return the same DEF.
void ReplaceHeroDef(H3LoadedDef *&stored, LPCSTR name) noexcept
{
    if (stored && name && !libc::strcmpi(stored->GetName(), name))
        return;
    auto *replacement = name ? H3LoadedDef::Load(name) : nullptr;
    if (stored)
        stored->Dereference();
    stored = replacement;
}
} // namespace

H3LoadedDef *GraphicsEnhancements::InitHeroData(const UINT heroId) noexcept
{
    if (heroId >= MAX_UNIQUE_HEROES)
        return nullptr;
    ReplaceHeroDef(uniqueHeroDefs[heroId], Hero_GetMapItemDefName(heroId));
    return uniqueHeroDefs[heroId];
}

void GraphicsEnhancements::InitHeroClassData(const UINT classId) noexcept
{
    if (classId >= MAX_UNIQUE_CLASSES)
        return;
    for (int gender = 0; gender < 2; ++gender)
        ReplaceHeroDef(heroClassDefs[gender][classId], HeroClass_GetMapItemDefName(classId, gender != 0));
}

_LHF_(AdventureManager_DrawHeroDef)
{
    if (const auto *hero = reinterpret_cast<H3Hero *>(c->edi))
    {
        if (auto def = GraphicsEnhancements::Hero_GetMapItemDef(hero))
        {
            c->Ecx(def);
            return NO_EXEC_DEFAULT;
        }
    }

    return EXEC_DEFAULT;
}

_LHF_(AdventureManager_DrawHeroDefTransparent)
{
    if (const auto *hero = reinterpret_cast<H3Hero *>(c->esi))
    {
        if (auto def = GraphicsEnhancements::Hero_GetMapItemDef(hero))
        {
            c->Ecx(def);
        }
    }

    return EXEC_DEFAULT;
}
_LHF_(AdventureManager_DrawHeroDefShadow)
{
    if (const auto *hero = reinterpret_cast<H3Hero *>(c->ebx))
    {
        if (auto def = GraphicsEnhancements::Hero_GetMapItemDef(hero))
        {
            c->Ecx(def);
        }
    }

    return EXEC_DEFAULT;
}
_LHF_(AdventureManager_Show)
{
    if (auto instance = &GraphicsEnhancements::Get())
    {
        for (size_t i = 0; i < GraphicsEnhancements::MAX_UNIQUE_HEROES; i++)
        {
            instance->InitHeroData(i);
        }
        for (size_t i = 0; i < GraphicsEnhancements::MAX_UNIQUE_CLASSES; i++)
        {
            instance->InitHeroClassData(i);
        }
    }
    return EXEC_DEFAULT;
}

_LHF_(AdventureManager_Hide)
{
    //  dereference hero unuique and classes defs
    GraphicsEnhancements::Get().CleanUpData();
    return EXEC_DEFAULT;
}
void GraphicsEnhancements::CleanUpData() noexcept
{
    // clean unique hero defs
    for (auto &i : uniqueHeroDefs)
    {
        if (i)
        {
            i->Dereference();
            i = nullptr;
        }
    }

    // clean hero class arrays (male and female)
    for (auto &vec : heroClassDefs)
    {
        for (auto &i : vec)
        {
            if (i)
            {
                i->Dereference();
                i = nullptr;
            }
        }
    }
}
void GraphicsEnhancements::CreatePatches() noexcept
{
    if (m_isInited)
        return;
    // set different town view for fort/citadel/castle
    _pi->WriteLoHook(0x4C980D, Game_AtTownSettingMapItemDef);

    // set different heroes on map views
    // hook is at "mov ecx" so chnage ecx and return NO_EXEC_DEFAULT;
    _pi->WriteLoHook(0x47F443, AdventureManager_DrawHeroDef); // @Hawaiing
    _pi->WriteLoHook(0x47F876, AdventureManager_DrawHeroDef); // @Hawaiing

    // hook is at "call" so only change ecx;
    _pi->WriteLoHook(0x04106A6, AdventureManager_DrawHeroDefTransparent); // @Hawaiing
    _pi->WriteLoHook(0x0410206, AdventureManager_DrawHeroDefTransparent); // @Hawaiing
    _pi->WriteLoHook(0x047F592, AdventureManager_DrawHeroDefShadow);      // @Hawaiing

    // is needed to load/unload defs
    _pi->WriteLoHook(0x040730F, AdventureManager_Show);
    _pi->WriteLoHook(0x04077B6, AdventureManager_Hide);
    m_isInited = true;
    m_isEnabled = true;
}

GraphicsEnhancements::GraphicsEnhancements()
    : IGamePatch(globalPatcher->CreateInstance("EraPlugin.GraphicsEnhancements.daemon_n"))
{
    CreatePatches();
}
GraphicsEnhancements &GraphicsEnhancements::Get() noexcept
{
    if (!instance)
    {
        instance = new GraphicsEnhancements();
    }
    return *instance;
}

} // namespace graphics
