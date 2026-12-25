#include "../pch.h"
#include "../Assets.h"

#include "MenuDialogs.h"
#include "RandomMapOptions.h"
#include "../../headers/EraPluginsAPI/HeroSelectionAPI.hpp"

namespace mapselection
{
constexpr int PLAYER_COUNT = 8;

struct PlayerChoice
{
    int town = -1;
    int hero = -1;
    int bonus = 3;
};

struct LastGame
{
    PlayerChoice players[PLAYER_COUNT];
};

LastGame lastGame;
bool settingsLoaded = false;
bool restorePlayers = false;
// True only while this plugin starts a new standalone scenario on the authority.
bool startingLocalGame = false;
struct StartingReservation { int hero=-1, previousOwner=-1; };
StartingReservation startingReservations[8];
constexpr char settingsPath[] = "Runtime\\PluginSettings\\MapSelection.ini";

// Keep the native 0x7C-byte slot and packet 1039 unchanged. All eligible
// heroes live here; a choice beyond the native window is projected into slot 15.
// Guests receive the actual hero ID in that slot, never a process-local index.
H3SelectScenarioDialog *candidateDialog = nullptr;
HeroCandidates candidateLists[16];
bool collectingHeroes = false;
hero_selection::Tables collectingTables;
hero_selection::BanMask collectingBans;

// In the scenario constructor, the preceding network test already selected
// the text-button path for network games. Force that same path for local games
// before the native allocation, instead of drawing a separate overlay.
_LHF_(CreateHandicapTextButton)
{
    c->return_address = 0x57B40F;
    return NO_EXEC_DEFAULT;
}

int CandidateSlot(H3SelectScenarioDialog *dlg, H3ScenarioPlayer *player)
{
    for (int i = 0; i < PLAYER_COUNT; ++i)
    {
        if (player == &dlg->mapPlayersHuman[i])
            return i;
        if (player == &dlg->mapPlayersComputer[i])
            return PLAYER_COUNT + i;
    }
    return -1;
}

const HeroCandidates &Candidates(H3SelectScenarioDialog *dlg, H3ScenarioPlayer *player)
{
    static const HeroCandidates empty;
    const int slot = CandidateSlot(dlg, player);
    return dlg == candidateDialog && slot >= 0 ? candidateLists[slot] : empty;
}

// Some extenders supply native candidates without setting either version flag.
// Only trust such IDs after the game or its replacement has admitted them.
bool AllowedCandidate(const hero_selection::Tables &tables, const hero_selection::BanMask &bans,
                      H3SelectScenarioDialog *dlg, int id)
{
    if (id >= hero_selection::NativeHeroCount && hero_selection::ValidId(tables, id))
    {
        const auto &hero = tables.heroes[id];
        if (!hero.roeHero && !hero.expansionHero)
            return !hero_selection::Banned(bans, id) && (!dlg->randomMapGeneration || !hero.campaignHero);
    }
    return hero_selection::Allowed(tables, bans, id, dlg->randomMapGeneration != 0, dlg->gameVersion != 0,
        dlg->mapInfo.expansionHeroes, _countof(dlg->mapInfo.expansionHeroes));
}

_LHF_(CollectStartingHero)
{
    if (!collectingHeroes || !candidateDialog)
        return EXEC_DEFAULT;
    auto *player = reinterpret_cast<H3ScenarioPlayer *>(IntAt(c->ebp - 0x18));
    const int slot = CandidateSlot(candidateDialog, player);
    if (slot < 0)
        return EXEC_DEFAULT;
    auto &list = candidateLists[slot];
    const auto tables=hero_selection::ReadTables();
    const auto bans=hero_selection::ReadBans();
    bool allowed = AllowedCandidate(tables, bans, candidateDialog, c->edx);
    const int color=IntAt(c->ebp-0x0C);
    if(allowed)allowed=hero_selection::ProviderAllows(tables,candidateDialog,color,c->edx);
    if (allowed)
    {
        list.push_back(c->edx);
        if (player->heroesCount < 16)
            player->heroes[player->heroesCount++] = c->edx;
    }
    // Resume the original hero loop, bypassing only its sixteen-entry stop.
    // The map's hero-owner, hero-class and per-player availability tests ran above.
    c->return_address = 0x583DAA;
    return NO_EXEC_DEFAULT;
}

bool IsNewGame(const H3SelectScenarioDialog *dlg)
{
    return dlg && !dlg->loadGameMode && !dlg->saveGameMode && !P_IsCampaignGame;
}

bool IsNewLocalGame(const H3SelectScenarioDialog *dlg)
{
    return IsNewGame(dlg) && !IntAt(0x69959C);
}

bool IsSelectionAuthority()
{
    if (!IntAt(0x69959C))
        return true;
    const auto directPlay = DwordAt(0x69D858);
    return directPlay && THISCALL_1(BOOL8, DwordAt(DwordAt(directPlay) + 144), directPlay);
}

bool IsRandomMap(const H3SelectScenarioDialog *dlg)
{
    return IsNewLocalGame(dlg) && dlg->randomMapGeneration;
}

H3ScenarioPlayer *HumanPlayer(H3SelectScenarioDialog *dlg, int color)
{
    for (auto &player : dlg->mapPlayersHuman)
        if (player.player2 == color)
            return &player;
    return nullptr;
}

bool CanControlPlayer(H3SelectScenarioDialog *dlg, int color)
{
    if (!IsNewGame(dlg) || color < 0 || color >= PLAYER_COUNT || P_Game->playersInfo.playerType[color] < 0)
        return false;
    if (!IntAt(0x69959C))
        return true;
    const auto *human = HumanPlayer(dlg, color);
    if (!human)
        return IsSelectionAuthority();
    const int localId = IntAt(0x69D658);
    return localId && human->player == localId;
}

H3ScenarioPlayer *Player(H3SelectScenarioDialog *dlg, int color)
{
    auto *human = HumanPlayer(dlg, color);
    return human ? human : &dlg->mapPlayersComputer[color];
}

int PlayerTown(H3SelectScenarioDialog *dlg, int color)
{
    const auto &attributes = P_Game->mapInfo.playerAttributes[color];
    const unsigned mask = attributes.availableFactionsBitset;
    // For a town fixed by the map, native code derives its type from the mask;
    // the dialog's town field can remain -1. Match that rule without changing it.
    if (!attributes.ownsRandomTown && mask && !(mask & (mask - 1)))
        for (int town = 0; town < P_TownCount && town < sizeof(attributes.availableFactionsBitset) * 8; ++town)
            if (mask == (1u << town))
                return town;
    return Player(dlg, color)->town;
}

bool TownAvailable(H3SelectScenarioDialog *dlg, int color, int town)
{
    const auto &attributes = P_Game->mapInfo.playerAttributes[color];
    return town >= 0 && town < P_TownCount && town < sizeof(attributes.availableFactionsBitset) * 8 &&
           (attributes.availableFactionsBitset & (1u << town)) &&
           (town != NH3Towns::NTownType::CONFLUX || dlg->gameVersion);
}

int SelectedHero(const H3ScenarioPlayer &player)
{
    const int i = player.selectedHeroIndex;
    const int hero = i >= 0 && i < player.heroesCount && i < 16 ? player.heroes[i] : -1;
    return hero >= 0 && hero_selection::ValidId(hero_selection::ReadTables(),hero) ? hero : -1;
}

bool HeroTaken(H3SelectScenarioDialog *dlg, const H3ScenarioPlayer *owner, int hero)
{
    if (hero < 0)
        return false;
    for (int color = 0; color < PLAYER_COUNT; ++color)
    {
        if (P_Game->playersInfo.playerType[color] < 0)
            continue;
        const auto *other = Player(dlg, color);
        if (other != owner && SelectedHero(*other) == hero)
            return true;
    }
    return false;
}

bool ChooseHero(H3SelectScenarioDialog *dlg, int color, int hero)
{
    if (!IsNewGame(dlg) || color < 0 || color >= PLAYER_COUNT)
        return false;
    auto *player = Player(dlg, color);
    if (hero == -1)
    {
        player->selectedHeroIndex = -1;
        return true;
    }
    const auto tables=hero_selection::ReadTables();
    if (!AllowedCandidate(tables, hero_selection::ReadBans(), dlg, hero)) return false;
    if(!hero_selection::ProviderAllows(tables,dlg,color,hero))return false;
    if(hero<tables.stateCount&&tables.owners&&tables.owners[hero]!=-1)return false;
    const auto &list = Candidates(dlg, player);
    if (HeroTaken(dlg, player, hero))
        return false;
    for (int i = 0; i < static_cast<int>(list.size()); ++i)
        if (list[i] == hero)
        {
            for (int j = 0; j < player->heroesCount && j < 16; ++j)
                if (player->heroes[j] == hero)
                {
                    player->selectedHeroIndex = j;
                    return true;
                }
            if (player->heroesCount == 16)
            {
                player->heroes[15] = hero;
                player->selectedHeroIndex = 15;
                return true;
            }
        }
    return false;
}

bool HasComputerHeroChoice(H3SelectScenarioDialog *dlg, int color)
{
    if (!IsNewGame(dlg) || color < 0 || color >= PLAYER_COUNT || HumanPlayer(dlg, color) ||
        P_Game->playersInfo.playerType[color] < 0)
        return false;
    const auto &attributes = P_Game->mapInfo.playerAttributes[color];
    return PlayerTown(dlg, color) >= 0 && (attributes.generateHeroAtMainTown || attributes.hasRandomHero);
}

bool CanChooseComputerHero(H3SelectScenarioDialog *dlg, int color)
{
    return IsSelectionAuthority() && HasComputerHeroChoice(dlg, color);
}

// Native message 1039 is already used by ShowAdvancedOptions/StartNewGame.
// Use raw bytes: H3ScenarioPlayer has a game-side constructor, but its wire
// representation is a fixed 0x7C-byte record without owning pointers.
struct PlayerSelectionMessage
{
    INT32 recipient = -1;
    INT32 sender = 0;
    INT32 type = eNetwork::UPDATE_PLAYER_POS;
    INT32 size = sizeof(PlayerSelectionMessage);
    INT32 reserved = 0;
    BYTE humans[sizeof(H3ScenarioPlayer) * PLAYER_COUNT];
    BYTE computers[sizeof(H3ScenarioPlayer) * PLAYER_COUNT];
};
static_assert(sizeof(PlayerSelectionMessage) == 2004, "Native selection-message ABI");

void CapturePlayerSelection(PlayerSelectionMessage &msg, H3SelectScenarioDialog *dlg)
{
    memcpy(msg.humans, dlg->mapPlayersHuman, sizeof(msg.humans));
    memcpy(msg.computers, dlg->mapPlayersComputer, sizeof(msg.computers));
}

void BroadcastPlayerSelection(H3SelectScenarioDialog *dlg)
{
    if (!IntAt(0x69959C) || !IsSelectionAuthority())
        return;
    PlayerSelectionMessage msg;
    CapturePlayerSelection(msg, dlg);
    // ECX=packet, EDX=all recipients, then native compression/reliable flags.
    FASTCALL_4(int, 0x554950, &msg, 0, 1, 1);
}

int ReadInt(LPCSTR section, LPCSTR key, int fallback)
{
    char text[4096];
    int value = fallback;
    return Era::ReadStrFromIni(key, section, settingsPath, text) && sscanf_s(text, "%d", &value) == 1 ? value
                                                                                                      : fallback;
}

void WriteInt(LPCSTR section, LPCSTR key, int value)
{
    char text[24];
    sprintf_s(text, "%d", value);
    Era::WriteStrToIni(key, text, section, settingsPath);
}

bool RememberSettings()
{
    return settingsPath[0] && ReadInt("XXL", "RememberSettings", 0) != 0;
}

bool SetRememberSettings(bool enabled)
{
    const bool previous = RememberSettings();
    if (!Era::WriteStrToIni("RememberSettings", enabled ? "1" : "0", "XXL", settingsPath))
        return false;
    if (Era::SaveIni(settingsPath))
        return true;
    Era::WriteStrToIni("RememberSettings", previous ? "1" : "0", "XXL", settingsPath);
    return false;
}

void ToggleRememberSettings(H3SelectScenarioDialog *dlg)
{
    if (!IsNewLocalGame(dlg))
        return;
    auto *checkbox = dlg->GetDef(REMEMBER_SETTINGS_ID);
    if (!checkbox || !checkbox->IsVisible() || !checkbox->IsEnabled())
        return;
    const bool enabled = !RememberSettings();
    if (!SetRememberSettings(enabled))
    {
        H3Messagebox(Text("rememberSettingsError"));
        return;
    }
    // Do not apply an old snapshot when enabling the option in an open lobby.
    restorePlayers = false;
    checkbox->SetFrame(enabled ? 1 : 0);
    // Repaint the background/items before the native text and player overlays.
    // Drawing only the new DEF frame leaves pixels from its previous frame.
    dlg->H3BaseDlg::Redraw();
    dlg->Redraw();
}

void CreateRememberSettingsControl(H3SelectScenarioDialog *dlg)
{
    if (!IsNewLocalGame(dlg) || dlg->GetH3DlgItem(REMEMBER_SETTINGS_ID))
        return;
    const bool enabled = RememberSettings();
    auto *checkbox = H3DlgDef::Create(0, 0, REMEMBER_SETTINGS_ID, rmgassets::RMG_CHBX_DEF, enabled ? 1 : 0, 0);
    if (!checkbox)
        return;
    checkbox->SetHint(Text("rememberSettingsHint"));
    checkbox->HideDeactivate();
    dlg->AddItem(checkbox);
}

void SetRememberSettingsVisible(H3SelectScenarioDialog *dlg, bool visible)
{
    auto *flag = dlg->GetH3DlgItem(263);
    auto *button = dlg->GetH3DlgItem(REMEMBER_SETTINGS_ID);
    if (!button)
        return;
    if (visible && flag && IsNewLocalGame(dlg))
    {
        const int x = flag->GetX() + (flag->GetWidth() - button->GetWidth()) / 2;
        const int y = flag->GetY() - button->GetHeight() - 4;
        button->SetX(x);
        button->SetY(y);
        button->ShowActivate();
    }
    else
        button->HideDeactivate();
}

// ShowAdvancedOptions has finished positioning/showing player controls.
// EBX is the dialog; the native instruction sets mapSelectShown at +0x37C.
_LHF_(ShowPlayerSettings)
{
    SetRememberSettingsVisible(reinterpret_cast<H3SelectScenarioDialog *>(c->ebx), true);
    return EXEC_DEFAULT;
}

// HideMapSelection has hidden the player controls. ESI is still the dialog;
// the native instruction clears the same flag before returning to its caller.
_LHF_(HidePlayerSettings)
{
    SetRememberSettingsVisible(reinterpret_cast<H3SelectScenarioDialog *>(c->esi), false);
    return EXEC_DEFAULT;
}

void ReadLastGame()
{
    lastGame = LastGame{};
    if (!RememberSettings() || ReadInt("XXL", "Version", 0) != 1)
        return;
    for (int color = 0; color < PLAYER_COUNT; ++color)
    {
        char section[24];
        sprintf_s(section, "Player%d", color);
        auto &p = lastGame.players[color];
        p.town = ReadInt(section, "Town", -1);
        p.hero = ReadInt(section, "Hero", -1);
        p.bonus = ReadInt(section, "Bonus", 3);
        if (p.town < -1 || p.town >= P_TownCount)
            p.town = -1;
        if (p.hero < -1 || (p.hero >= 0 && !hero_selection::ValidId(hero_selection::ReadTables(),p.hero)))
            p.hero = -1;
        if (p.bonus < 0 || p.bonus > 3)
            p.bonus = 3;
    }
}

LastGame Capture(H3SelectScenarioDialog *dlg)
{
    LastGame s;
    for (int color = 0; color < PLAYER_COUNT; ++color)
    {
        const auto *p = Player(dlg, color);
        s.players[color] = {p->town, SelectedHero(*p), p->bonusType};
    }
    return s;
}

void SaveLastGame(const LastGame &s)
{
    if (!RememberSettings())
        return;
    WriteInt("XXL", "RememberSettings", 1);
    WriteInt("XXL", "Version", 1);
    for (int color = 0; color < PLAYER_COUNT; ++color)
    {
        char section[24];
        sprintf_s(section, "Player%d", color);
        WriteInt(section, "Town", s.players[color].town);
        WriteInt(section, "Hero", s.players[color].hero);
        WriteInt(section, "Bonus", s.players[color].bonus);
    }
    Era::SaveIni(settingsPath);
}

H3SelectScenarioDialog *__stdcall ScenarioCtor(HiHook *h, H3SelectScenarioDialog *dlg, int mode)
{
    InitHdMenu();
    candidateDialog = nullptr;
    settingsLoaded = false;
    restorePlayers = false;
    auto *result = THISCALL_2(H3SelectScenarioDialog *, h->GetDefaultFunc(), dlg, mode);
    // Other constructor hooks may finish installing their menu handlers during the call above.
    InitHdMenu();
    if (IsNewLocalGame(dlg) && ReadInt("XXL", "RememberSettings", -1) == -1)
        SetRememberSettings(false);
    CreateRememberSettingsControl(dlg);
    SetRememberSettingsVisible(dlg, dlg->mapSelectShown != FALSE);
    UpdateMenuControls(dlg);
    return result;
}

void __stdcall ShowRandomSettings(HiHook *h, H3SelectScenarioDialog *dlg)
{
    if (!settingsLoaded && !dlg->loadGameMode && !dlg->saveGameMode && !IntAt(0x69959C))
    {
        settingsLoaded = true;
        ReadLastGame();
        restorePlayers = RememberSettings();
    }
    THISCALL_1(void, h->GetDefaultFunc(), dlg);
    UpdateMenuControls(dlg);
}

// Native FillStartingHeroesList skips colors absent from mapPlayersHuman.
// At this branch EBX=dialog, EDX=color; the second native lookup already falls back to AI.
_LHF_(FillComputerHeroes)
{
    auto *dlg = reinterpret_cast<H3SelectScenarioDialog *>(c->ebx);
    if (IsNewGame(dlg) && c->edx < PLAYER_COUNT)
    {
        c->eax = reinterpret_cast<int>(&dlg->mapPlayersComputer[c->edx]);
        c->return_address = 0x583BDD;
        return NO_EXEC_DEFAULT;
    }
    return EXEC_DEFAULT;
}

int NativeHeroLoopLimit()
{
    // cmp edx, imm32 in the original loop. A replacement/hook owns eligibility
    // itself; never append IDs which that unknown implementation may reject.
    if(ByteAt(0x583DAE)!=0x81||ByteAt(0x583DAF)!=0xFA)return hero_selection::MaxHeroCount;
    const int count=IntAt(0x583DB0);
    return count>=hero_selection::NativeHeroCount&&count<=hero_selection::MaxHeroCount?count:hero_selection::MaxHeroCount;
}
void __stdcall FillHeroes(HiHook *h, H3SelectScenarioDialog *dlg)
{
    const bool random = IsRandomMap(dlg);
    const bool restore = random && restorePlayers;
    if (IsNewGame(dlg))
    {
        for (int color = 0; color < PLAYER_COUNT; ++color)
        {
            auto *p = Player(dlg, color);
            if (!restore || P_Game->playersInfo.playerType[color] < 0)
                continue;
            const auto &saved = lastGame.players[color];
            if (p->town == -1 && TownAvailable(dlg, color, saved.town))
                p->town = saved.town;
            if (p->bonusType == 3)
                p->bonusType = saved.bonus;
        }
    }
    int previousHeroes[PLAYER_COUNT];
    for (int color = 0; color < PLAYER_COUNT; ++color)
        previousHeroes[color] = SelectedHero(*Player(dlg, color));
    if (IsNewGame(dlg))
        for (int color = 0; color < PLAYER_COUNT; ++color)
            Player(dlg, color)->heroesCount = 0;
    candidateDialog = dlg;
    collectingTables=hero_selection::ReadTables();
    for (auto &list : candidateLists)
    {
        list.clear();
        if (IsNewGame(dlg))
            list.reserve(collectingTables.heroCount);
    }
    collectingHeroes = IsNewGame(dlg);
    THISCALL_1(void, h->GetDefaultFunc(), dlg);
    collectingHeroes = false;
    collectingTables=hero_selection::ReadTables();collectingBans=hero_selection::ReadBans();
    // Extra metadata can be present even when the extender has not patched this
    // particular native lobby loop. Preserve native candidates and append only
    // additional IDs for the synthetic random-map header or an explicit provider.
    const int nativeLimit=NativeHeroLoopLimit();
    if(IsNewGame(dlg))for(int color=0;color<PLAYER_COUNT;++color)
    {
        if(P_Game->playersInfo.playerType[color]<0)continue;
        auto *player=Player(dlg,color);
        auto &list=candidateLists[CandidateSlot(dlg,player)];
        // Another hook at 0x583D92 can fill the native slots without calling
        // CollectStartingHero. Keep its map restrictions and reapply our filters.
        if (list.empty() && player->heroesCount > 0)
        {
            const int count = (std::min)(player->heroesCount, 16);
            player->heroesCount = 0;
            for (int i = 0; i < count; ++i)
            {
                const int id = player->heroes[i];
                if (!AllowedCandidate(collectingTables, collectingBans, dlg, id))
                    continue;
                if (!hero_selection::ProviderAllows(collectingTables, dlg, color, id))
                    continue;
                list.push_back(id);
                player->heroes[player->heroesCount++] = id;
            }
        }
        const int town=PlayerTown(dlg,color);
        std::vector<unsigned char> seen(collectingTables.heroCount,0);
        for(int id:list)if(hero_selection::ValidId(collectingTables,id))seen[id]=1;
        for(int id=(std::max)(hero_selection::NativeHeroCount,nativeLimit);id<collectingTables.heroCount&&town>=0;++id)
        {
            if(seen[id])continue;
            if(!dlg->randomMapGeneration&&!collectingTables.canSelect)continue;
            if(hero_selection::Town(collectingTables,id)!=town||
                !hero_selection::Allowed(collectingTables,collectingBans,id,dlg->randomMapGeneration!=0,dlg->gameVersion!=0,
                    dlg->mapInfo.expansionHeroes,_countof(dlg->mapInfo.expansionHeroes)))continue;
            if(id<collectingTables.stateCount&&collectingTables.owners&&collectingTables.owners[id]!=-1)continue;
            if(!hero_selection::ProviderAllows(collectingTables,dlg,color,id))continue;
            list.push_back(id);
            if(player->heroesCount<16)player->heroes[player->heroesCount++]=id;
        }
    }
    if (IsNewGame(dlg))
    {
        for (int color = 0; color < PLAYER_COUNT; ++color)
            Player(dlg, color)->selectedHeroIndex = -1;
        for (int color = 0; color < PLAYER_COUNT; ++color)
        {
            ChooseHero(dlg, color, previousHeroes[color]);
        }
    }
    if (restore)
    {
        restorePlayers = false;
        // The random-map header and player slots are already initialized by 0x580700.
        // Opening Advanced Options must not reset the restored town/hero selection again.
        dlg->newMapSelected = false;
        for (int color = 0; color < PLAYER_COUNT; ++color)
        {
            if (P_Game->playersInfo.playerType[color] < 0)
                continue;
            auto *p = Player(dlg, color);
            const int hero = lastGame.players[color].hero;
            if (p->town < 0 || p->selectedHeroIndex != -1 || hero < 0 || HeroTaken(dlg, p, hero))
                continue;
            ChooseHero(dlg, color, hero);
        }
    }
}

BOOL8 __stdcall CanChooseHero(HiHook *h, H3SelectScenarioDialog *dlg, int color)
{
    if (CanChooseComputerHero(dlg, color))
        return true;
    return THISCALL_2(BOOL8, h->GetDefaultFunc(), dlg, color);
}

void __stdcall ScrollHero(HiHook *h, H3SelectScenarioDialog *dlg, int step, H3ScenarioPlayer *p)
{
    if (!IsNewGame(dlg))
    {
        THISCALL_3(void, h->GetDefaultFunc(), dlg, step, p);
        return;
    }
    const auto &list = Candidates(dlg, p);
    const int count = static_cast<int>(list.size());
    if (count < 1)
    {
        p->selectedHeroIndex = -1;
        return;
    }
    int i = -1;
    const int selected = SelectedHero(*p);
    for (int j = 0; j < count; ++j)
        if (list[j] == selected)
            i = j;
    for (int attempts = 0; attempts <= count; ++attempts)
    {
        i += step < 0 ? -1 : 1;
        if (i < -1)
            i = count - 1;
        if (i >= count)
            i = -1;
        if (i == -1 || !HeroTaken(dlg, p, list[i]))
        {
            int color = 0;
            for (; color < PLAYER_COUNT && Player(dlg, color) != p; ++color)
            {
            }
            if (color < PLAYER_COUNT)
                ChooseHero(dlg, color, i == -1 ? -1 : list[i]);
            BroadcastPlayerSelection(dlg);
            return;
        }
    }
    p->selectedHeroIndex = -1;
}

int __stdcall LeftClick(HiHook *h, H3SelectScenarioDialog *dlg, H3Msg *msg, int *result, BOOL8 remote)
{
    if (msg->itemId >= 231 && msg->itemId <= 246)
    {
        const int color = (msg->itemId - 231) % PLAYER_COUNT;
        // A remote 1043 click must not let a guest select an AI hero through the host.
        if (IntAt(0x69959C) && !HumanPlayer(dlg, color) && (remote || !IsSelectionAuthority()))
            return 0;
        if (CanChooseComputerHero(dlg, color))
        {
            THISCALL_3(void, 0x58B1F0, dlg, msg->itemId < 239 ? -1 : 1, Player(dlg, color));
            THISCALL_4(void, 0x58D7E0, dlg, color, true, -1);
            return 0;
        }
    }
    return THISCALL_4(int, h->GetDefaultFunc(), dlg, msg, result, remote);
}

BOOL8 __stdcall StartGame(HiHook *h, H3SelectScenarioDialog *dlg)
{
    const bool random = IsRandomMap(dlg);
    const bool remember = random && RememberSettings();
    const auto settings = remember ? Capture(dlg) : LastGame{};
    const bool previousStart = startingLocalGame;
    startingLocalGame = IsNewGame(dlg) && IsSelectionAuthority();
    for(auto &reservation:startingReservations)reservation={};
    const auto result = THISCALL_1(BOOL8, h->GetDefaultFunc(), dlg);
    for(auto &reservation:startingReservations)reservation={};
    startingLocalGame = previousStart;
    if (remember && result)
        SaveLastGame(settings);
    return result;
}

// Native StartNewGame builds startingHeroOfPlayer from human slots only.
// This site follows that loop and precedes LoadScenario; EBX still holds the dialog.
_LHF_(StartingComputerHeroes)
{
    auto *dlg = reinterpret_cast<H3SelectScenarioDialog *>(c->ebx);
    if (IsNewGame(dlg) && IsSelectionAuthority())
    {
        const auto tables=hero_selection::ReadTables();const auto bans=hero_selection::ReadBans();
        for (int color = 0; color < PLAYER_COUNT; ++color)
        {
            int &hero=IntAt(0x69FB80+color*sizeof(int));
            if(!HumanPlayer(dlg,color))hero=CanChooseComputerHero(dlg,color)?SelectedHero(*Player(dlg,color)):-1;
            if(hero>=0&&(!AllowedCandidate(tables,bans,dlg,hero)||
                !hero_selection::ProviderAllows(tables,dlg,color,hero)||hero>=tables.stateCount))hero=-1;
        }
    }
    return EXEC_DEFAULT;
}

// GameMgr::StartNewGame (0x4BFB30) reserves selected heroes before loading
// map objects. Native code gates this on player.isHuman. Keep its remaining
// checks and writes (heroOwner + playersInfo.heroMaybe), including for AI.
_LHF_(ReserveComputerStartingHero)
{
    if (startingLocalGame)
    {
        c->return_address = 0x4BFC2C;
        return NO_EXEC_DEFAULT;
    }
    return EXEC_DEFAULT;
}

// The native reservation exists solely until the starting towns/heroes have
// been placed. Preserve the prior owner so an unused choice cannot strand a hero.
_LHF_(TrackStartingReservation)
{
    if(!startingLocalGame)return EXEC_DEFAULT;
    const int color=c->ecx,hero=c->esi;
    const auto tables=hero_selection::ReadTables();
    if(color<0||color>=8||hero<0||hero>=tables.stateCount||!tables.owners||
       (tables.owners[hero]!=-1&&tables.owners[hero]!=color)||hero_selection::Banned(hero_selection::ReadBans(),hero))
    {
        auto *requested=reinterpret_cast<int *>(IntAt(c->ebp+0x0C));
        if(requested&&color>=0&&color<8)requested[color]=-1;
        c->return_address=0x4BFC59;return NO_EXEC_DEFAULT;
    }
    startingReservations[color]={hero,tables.owners[hero]};
    tables.owners[hero]=static_cast<signed char>(color);
    c->return_address=0x4BFC4A;return NO_EXEC_DEFAULT;
}

_LHF_(ReleaseUnusedStartingReservations)
{
    if(!startingLocalGame)return EXEC_DEFAULT;
    const auto tables=hero_selection::ReadTables();
    H3Main *game=P_Game;
    if(!game||!tables.owners||!tables.instances)return EXEC_DEFAULT;
    for(int color=0;color<8;++color)
    {
        auto &reservation=startingReservations[color];
        const int id=reservation.hero;
        if(id>=0&&id<tables.stateCount&&reservation.previousOwner==-1&&tables.owners[id]==color)
        {
            bool placed=false;
            for(const auto &player:game->players)
            {
                for(int i=0;i<player.numberHeroes&&i<8;++i)placed|=player.heroIDs[i]==id;
                placed|=player.tavernHeroL==id||player.tavernHeroR==id;
            }
            const auto &hero=tables.instances[id];
            placed|=hero.x>=0&&hero.y>=0&&hero.z>=0;
            if(!placed)
            {
                tables.owners[id]=-1;
                if(game->playersInfo.heroMaybe[color]==id)game->playersInfo.heroMaybe[color]=-1;
            }
        }
        reservation={};
    }
    return EXEC_DEFAULT;
}

// LoadMap_CreateTownRandHeroes (0x4C9D00) also ignores the requested array
// for AI. The non-null array check at 0x4C9DFF has already succeeded here.
// Resume at the native array read; -1 still takes the native random path.
_LHF_(UseComputerStartingHero)
{
    if (startingLocalGame)
    {
        c->return_address = 0x4C9E0B;
        return NO_EXEC_DEFAULT;
    }
    return EXEC_DEFAULT;
}

} // namespace mapselection

void RandomMapOptions_Init()
{
    using namespace mapselection;
    const BYTE handicapBranch[] = {0x83, 0x3D, 0x40, 0x8A, 0x69, 0x00, 0x03, 0x75, 0x4B};
    if (!std::memcmp(reinterpret_cast<const void *>(0x57B406), handicapBranch, sizeof(handicapBranch)))
        _PI->WriteLoHook(0x57B406, CreateHandicapTextButton);
    _PI->WriteLoHook(0x583D92, CollectStartingHero);
    _PI->WriteHiHook(0x579CE0, SPLICE_, EXTENDED_, THISCALL_, ScenarioCtor);
    _PI->WriteHiHook(0x580180, SPLICE_, EXTENDED_, THISCALL_, ShowRandomSettings);
    _PI->WriteLoHook(0x581C4F, ShowPlayerSettings);
    _PI->WriteLoHook(0x582039, HidePlayerSettings);
    _PI->WriteLoHook(0x583BCA, FillComputerHeroes);
    _PI->WriteHiHook(0x583B60, SPLICE_, EXTENDED_, THISCALL_, FillHeroes);
    _PI->WriteHiHook(0x58D280, SPLICE_, EXTENDED_, THISCALL_, CanChooseHero);
    _PI->WriteHiHook(0x58B1F0, SPLICE_, EXTENDED_, THISCALL_, ScrollHero);
    _PI->WriteHiHook(0x586880, SPLICE_, EXTENDED_, THISCALL_, LeftClick);
    _PI->WriteHiHook(0x58C840, SPLICE_, EXTENDED_, THISCALL_, StartGame);
    _PI->WriteLoHook(0x58C987, StartingComputerHeroes);
    _PI->WriteLoHook(0x4BFC27, ReserveComputerStartingHero);
    _PI->WriteLoHook(0x4BFC43, TrackStartingReservation);
    _PI->WriteLoHook(0x4BFD12, ReleaseUnusedStartingReservations);
    _PI->WriteLoHook(0x4C9E03, UseComputerStartingHero);
    InstallPlayerDialog();
}
