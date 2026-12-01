#include "TownBuildingStatus.h"
#include "pch.h"
#include <array>

namespace buildingstatus
{
namespace
{
int maxTownsDisplayableBuiltIcons = 5;
int maxTownsBuildings = limits::BUILDINGS;
struct BuiltDefButtons
{
    std::array<H3DlgDef *, 7> advMapDlg{};
    std::array<H3DlgDef *, 4> townDlg{};
} builtDefButtons;

int FreeIndicatorId(H3BaseDlg *dlg)
{
    for (int id = 30000; id < 32767; ++id)
        if (!dlg->GetH3DlgItem(id))
            return id;
    return -1;
}

int PlayerTownId(const H3Player *player, int index) noexcept
{
    return player && index >= 0 && index < player->townsCount && index < static_cast<int>(std::size(player->towns))
               ? player->towns[index]
               : -1;
}

static H3DlgDef *CreateTownBuildingIndicator(const H3DlgItem *portrait, const int itemId, const int frame = 0,
                                             const H3DlgBasePanel *panel = nullptr)
{
    if (!portrait)
        return nullptr;
    H3DefLoader def("tpthchk.def");
    if (!def.Get())
        return nullptr;

    int x = portrait->GetX() + portrait->GetWidth() - def->widthDEF;
    int y = portrait->GetY() + portrait->GetHeight() - def->heightDEF;
    if (panel)
    {
        // AddItem applies the panel offset to the new item.
        x -= panel->GetX();
        y -= panel->GetY();
    }
    return H3DlgDef::Create(x, y, itemId, def->GetName(), frame);
}

void InitAdventureMapTownBuiltDefs() noexcept
{
    builtDefButtons.advMapDlg.fill(nullptr);
    auto *dlg = P_AdventureManager->dlg;
    if (!dlg)
        return;
    constexpr int defaultTowns = 5;
    maxTownsDisplayableBuiltIcons =
        Clamp(defaultTowns, globalPatcher->VarGetValue<int>("HD.AdvMgr.TownList.L", defaultTowns), 7);
    const int firstPortraitId = globalPatcher->VarGetValue<int>("HD.AdvMgr.ID32", 32);
    auto *portrait = dlg->GetH3DlgItem(firstPortraitId);
    if (!portrait)
        return;
    for (int i = 0; i < maxTownsDisplayableBuiltIcons; ++i)
    {
        const int id = FreeIndicatorId(dlg);
        if (id < 0)
            break;
        auto *indicator = CreateTownBuildingIndicator(portrait, id);
        if (!indicator)
            continue;
        indicator->SetX(portrait->GetX() + 32);
        indicator->SetY(portrait->GetY() + (i << 5) + 15);
        dlg->AddItem(indicator);
        indicator->HideDeactivate();
        builtDefButtons.advMapDlg[i] = indicator;
    }
}
enum eBuildingInfoFrames : int
{
    AVAILABLE_TO_BUILD = -1,
    NOTHING_TO_BUILD = 0,
    CANT_BUILD = 1,
    CANT_AFFORD = 2,
};

static eBuildingInfoFrames Town_GetExtendedInfoFrameId(const H3Town *town)
{
    if (town->builtThisTurn)
        return eBuildingInfoFrames::CANT_BUILD;

    eBuildingInfoFrames result = eBuildingInfoFrames::NOTHING_TO_BUILD;

    for (int i = 0; i < maxTownsBuildings; i++)
    {
        if (i == eBuildings::GRAIL)
            continue;
        // check if building is buildable in town
        if (THISCALL_2(bool, 0x05C1120, town, i))
        {
            // skip if building is already built
            if (town->IsBuildingBuilt(i))
                continue;
            // if player may afford that building
            if (FASTCALL_2(bool, 0x0460D10, town, i))
            {
                return eBuildingInfoFrames::AVAILABLE_TO_BUILD;
            }
            result = eBuildingInfoFrames::CANT_AFFORD;
        }
    }
    return result;
}
void AdjustTownBuiltButtonPosition(H3DlgDef *defButton, const int townIndex)
{
    if (!defButton)
        return;
    if (townIndex < 0 || townIndex >= static_cast<int>(P_Game->towns.Size()))
    {
        defButton->HideDeactivate();
        return;
    }

    const H3Town *currentTown = &P_Game->towns[townIndex];

    const auto result = Town_GetExtendedInfoFrameId(currentTown);

    if (result == eBuildingInfoFrames::NOTHING_TO_BUILD || result == eBuildingInfoFrames::CANT_AFFORD)
    {
        defButton->SetFrame(result); // show built
        defButton->Show();
    }
    else
    {
        defButton->HideDeactivate();
    }
}

H3DlgDef *UpdateAdventureMapTownBuiltStatus(H3AdventureMgrDlg *dlg, const int slot) noexcept
{
    if (!dlg || slot < 0 || slot >= maxTownsDisplayableBuiltIcons)
        return nullptr;
    auto *indicator = builtDefButtons.advMapDlg[slot];
    if (!indicator)
        return nullptr;

    const auto *player = P_Game->GetPlayer();
    if (!player || IntAt(0x699588) || player->ownerID != P_CurrentPlayerID)
        indicator->HideDeactivate();
    else
        AdjustTownBuiltButtonPosition(indicator, PlayerTownId(player, dlg->topTownSlotIndex + slot));
    return indicator;
}

void DrawAdventureMapTownBuiltStatus(H3AdventureMgrDlg *dlg, const BOOL draw, const BOOL updateScreen) noexcept
{
    for (int i = 0; i < maxTownsDisplayableBuiltIcons; ++i)
    {
        auto *indicator = UpdateAdventureMapTownBuiltStatus(dlg, i);
        if (!indicator)
            continue;
        if (draw && indicator->IsVisible())
            indicator->Draw();
        if (updateScreen)
            indicator->Refresh();
    }
}

void __stdcall H3AdventureMgrDlg__DrawTownListItem(HiHook *h, H3AdventureMgrDlg *dlg, const int slot,
                                                   const char updateDlg, const char redrawScreen)
{
    // Both the game and HD Mod set the list offset before updating its portraits.
    // Update visibility before the enclosing list redraw can paint an old indicator.
    auto *indicator = UpdateAdventureMapTownBuiltStatus(dlg, slot);
    THISCALL_4(void, h->GetDefaultFunc(), dlg, slot, updateDlg, redrawScreen);
    if (updateDlg && indicator)
    {
        // A single-portrait redraw does not include our item's ID.
        if (indicator->IsVisible())
            indicator->Draw();
        if (redrawScreen)
            indicator->Refresh();
    }
}
void __stdcall AdvMgr__AtSetActiveHero_BeforeScreenRedraw(HiHook *h, H3WindowManager *mgr, const int x, const int y,
                                                          const int width, const int height)
{
    DrawAdventureMapTownBuiltStatus(P_AdventureManager->dlg, true, false);
    THISCALL_5(void, h->GetDefaultFunc(), mgr, x, y, width, height);
}

void __stdcall H3AdventureMgrDlg__RedrawHeroSlots(HiHook *h, H3AdventureMgrDlg *dlg, signed int playrId, char updateDlg,
                                                  char redrawScreen)
{
    THISCALL_4(void, h->GetDefaultFunc(), dlg, playrId, updateDlg, redrawScreen);

    if (P_Game->GetPlayer()->isHuman)
        DrawAdventureMapTownBuiltStatus(dlg, updateDlg, redrawScreen);
}

void __stdcall H3AdventureMgrDlg__RedrawTownSlots(HiHook *h, H3AdventureMgrDlg *dlg, signed int playrId, char updateDlg,
                                                  char redrawScreen)
{
    THISCALL_4(void, h->GetDefaultFunc(), dlg, playrId, updateDlg, redrawScreen);
    DrawAdventureMapTownBuiltStatus(dlg, updateDlg, redrawScreen);
}

void __stdcall AdvMgr_AtFullUpdate(HiHook *h, H3AdventureMgrDlg *dlg, char redraw)
{
    THISCALL_2(void, h->GetDefaultFunc(), dlg, redraw);
    DrawAdventureMapTownBuiltStatus(dlg, true, false);
}

void InitTownDlgDefButtons(H3TownDialog *dlg) noexcept
{
    builtDefButtons.townDlg.fill(nullptr);
    if (!dlg)
        return;
    for (int i = 0; i < 4; ++i)
    {
        auto *portrait = dlg->GetH3DlgItem(i < 3 ? 155 + i : 150);
        const int id = FreeIndicatorId(dlg);
        if (id < 0)
            break;
        auto *indicator = CreateTownBuildingIndicator(portrait, id);
        if (!indicator)
            continue;
        dlg->AddItem(indicator);
        indicator->HideDeactivate();
        builtDefButtons.townDlg[i] = indicator;
    }
}

void DrawTownDlgBuiltStatus(H3TownDialog *dlg) noexcept
{

    if (!dlg)
        return;
    const auto mePlayer = P_Game->GetPlayer();

    for (INT8 i = 0; i < 3; i++)
    {
        auto defButton = builtDefButtons.townDlg[i];

        if (!defButton)
            continue;
        const int index = i + dlg->townIndex;
        const int townId = PlayerTownId(mePlayer, index);
        if (townId < 0 || townId >= static_cast<int>(P_Game->towns.Size()))
        {
            defButton->HideDeactivate();
            continue;
        }

        if (townId != -1)
        {
            const auto originalDef = dlg->GetDef(155 + i);
            if (!originalDef)
            {
                defButton->HideDeactivate();
                continue;
            }

            defButton->SetX(originalDef->GetX() + 31);
            defButton->SetY(originalDef->GetY() + 15);
            AdjustTownBuiltButtonPosition(defButton, townId);
            defButton->DeActivate();
        }
        else
        {
            defButton->HideDeactivate();
        }
    }

    auto defButton = builtDefButtons.townDlg[3];
    if (defButton)
    {
        const auto manager = P_TownManager->Get();
        const int townId = manager && manager->town ? manager->town->number : -1;
        if (townId != -1)
        {
            const auto originalDef = dlg->GetDef(150);
            if (!originalDef)
            {
                defButton->HideDeactivate();
                return;
            }

            defButton->SetX(originalDef->GetX() + 42);
            defButton->SetY(originalDef->GetY() + 48);
            AdjustTownBuiltButtonPosition(defButton, townId);
            defButton->DeActivate();
        }
        else
        {
            defButton->HideDeactivate();
        }
    }
}

void __stdcall H3TownManager__AfterDlgCtor(HiHook *h, H3TownManager *mgr, const int fadeIn)
{
    InitTownDlgDefButtons(mgr->dlg);
    THISCALL_2(void, h->GetDefaultFunc(), mgr, fadeIn);
}

void __stdcall H3TownDlg__SetSmallTownFrame(HiHook *h, H3TownDialog *dlg, signed int townIndex)
{
    THISCALL_2(void, h->GetDefaultFunc(), dlg, townIndex);

    if (townIndex == 2)
    {
        DrawTownDlgBuiltStatus(dlg);
    }
}
void __stdcall KingdomOverviewDlg_CreateAndRedrawItems(HiHook *h, H3Game *game, const BOOL redrawDlg,
                                                       const BOOL createItems)
{

    THISCALL_3(void, h->GetDefaultFunc(), game, redrawDlg, createItems);

    const BOOL isTownsView = IntAt(0x069CCA0) == 1;

    const int firstItemIdDrawn = reinterpret_cast<int *>(0x069CCA4)[1];
    const auto player = game->GetPlayer();
    auto dlg = *reinterpret_cast<H3BaseDlg **>(0x069CC88);
    if (!player || !dlg)
        return;

    for (int i = 0; i < 4; ++i)
    {
        const int itemId = 40 * (i * 5 + 5) + 4;
        const int indicatorButtonId = itemId + 21;
        auto *buildingIndicatorButton = dlg->GetDef(indicatorButtonId);
        const auto originalDlgDef = dlg->GetH3DlgItem(itemId);
        const int index = firstItemIdDrawn + i;
        const int townId = PlayerTownId(player, index);
        if (!isTownsView || !originalDlgDef || !originalDlgDef->IsVisible() || townId < 0 ||
            townId >= static_cast<int>(game->towns.Size()))
        {
            if (buildingIndicatorButton)
                buildingIndicatorButton->HideDeactivate();
            continue;
        }
        const auto town = &game->towns[townId];

        if (buildingIndicatorButton == nullptr)
        {
            buildingIndicatorButton = CreateTownBuildingIndicator(originalDlgDef, indicatorButtonId);
            if (!buildingIndicatorButton)
                continue;
            dlg->AddItem(buildingIndicatorButton);
            buildingIndicatorButton->DeActivate();
        }

        if (buildingIndicatorButton)
        {
            const auto extendedInfoFrameId = Town_GetExtendedInfoFrameId(town);
            if (extendedInfoFrameId == eBuildingInfoFrames::NOTHING_TO_BUILD ||
                extendedInfoFrameId == eBuildingInfoFrames::CANT_AFFORD)
            {
                buildingIndicatorButton->SetFrame(extendedInfoFrameId);
                buildingIndicatorButton->Show();
                buildingIndicatorButton->Draw();
                buildingIndicatorButton->Refresh();
            }
            else
            {
                buildingIndicatorButton->Hide();
            }
        }
    }
}

H3DlgBasePanel *__stdcall DlgPanel_BuildTownStats(HiHook *h, H3DlgBasePanel *panel, H3BaseDlg *dlg)
{
    auto *result = THISCALL_2(H3DlgBasePanel *, h->GetDefaultFunc(), panel, dlg);
    const auto *player = P_ActivePlayer->Get();
    if (!result || !player || IntAt(0x699588) || player->ownerID != P_CurrentPlayerID)
        return result;

    const int townId = player->currentTown;
    if (townId < 0 || townId >= static_cast<int>(P_Game->towns.Size()))
        return result;
    const auto frame = Town_GetExtendedInfoFrameId(&P_Game->towns[townId]);
    if (frame != eBuildingInfoFrames::NOTHING_TO_BUILD && frame != eBuildingInfoFrames::CANT_AFFORD)
        return result;

    for (auto *item : result->GetItems())
    {
        if (!item || item->GetID() != 2001)
            continue;

        if (auto *indicator = CreateTownBuildingIndicator(item, 2023, frame, result))
        {
            result->AddItem(indicator);
            // AddItem hides panel items; the info panel redraw does not show them again.
            indicator->Show();
        }
        break;
    }
    return result;
}

DWORD __stdcall Dlg_RightClick_Town_Create(HiHook *h, H3BaseDlg *dlg, H3Town *town, const int viewAccessLevel)
{

    DWORD result = THISCALL_3(DWORD, h->GetDefaultFunc(), dlg, town, viewAccessLevel);
    if (!dlg || !town || viewAccessLevel < 3) // either town owner or ally or vision power == 3
    {
        return result;
    }

    auto extendedInfoFrameId = Town_GetExtendedInfoFrameId(town);
    if (extendedInfoFrameId == eBuildingInfoFrames::NOTHING_TO_BUILD ||
        extendedInfoFrameId == eBuildingInfoFrames::CANT_AFFORD)
    {
        if (auto *indicator = CreateTownBuildingIndicator(dlg->GetDef(2001), 2002, extendedInfoFrameId))
            dlg->AddItem(indicator);
    }
    return result;
}

_LHF_(AdventureManager_Show)
{
    InitAdventureMapTownBuiltDefs();
    return EXEC_DEFAULT;
}

_LHF_(AdventureManager_Hide)
{
    // Dialogs own the items and release them; only discard our borrowed pointers.
    builtDefButtons.advMapDlg.fill(nullptr);
    builtDefButtons.townDlg.fill(nullptr);
    return EXEC_DEFAULT;
}
} // namespace

void Init()
{
    static bool installed = false;
    if (installed)
        return;
    installed = true;
    auto *pi = globalPatcher->CreateInstance("EraPlugin.TownBuildingStatus.daemon_n");
    maxTownsBuildings = globalPatcher->VarGetValue<int>("ERA.Towns.max_buildings_count", limits::BUILDINGS);
    pi->WriteLoHook(0x040730F, AdventureManager_Show);
    pi->WriteLoHook(0x04077B6, AdventureManager_Hide);
    pi->WriteHiHook(0x05C697C, THISCALL_, H3TownManager__AfterDlgCtor);
    pi->WriteHiHook(0x0417FFB, THISCALL_, AdvMgr__AtSetActiveHero_BeforeScreenRedraw);
    pi->WriteHiHook(0x00403420, THISCALL_, H3AdventureMgrDlg__RedrawTownSlots);
    pi->WriteHiHook(0x004037A0, THISCALL_, H3AdventureMgrDlg__DrawTownListItem);
    pi->WriteHiHook(0x004032E0, THISCALL_, H3AdventureMgrDlg__RedrawHeroSlots);
    pi->WriteHiHook(0x00417446, THISCALL_, AdvMgr_AtFullUpdate);
    pi->WriteHiHook(0x05C5EBC, THISCALL_, H3TownDlg__SetSmallTownFrame);
    pi->WriteHiHook(0x0451EC0, THISCALL_, DlgPanel_BuildTownStats);
    pi->WriteHiHook(0x0530600, THISCALL_, Dlg_RightClick_Town_Create);
    pi->WriteHiHook(0x051C210, THISCALL_, KingdomOverviewDlg_CreateAndRedrawItems);
}
} // namespace buildingstatus
