#include "WoGObjectChoiceDialogs.h"
#include "WoGObjectIds.h"
#include "WoGObjectUtils.h"
#include <algorithm>
#include <vector>

namespace wog
{
namespace handlers
{
namespace
{
H3RGB565 SelectionColor()
{
    // ShowParsedDlg8Items (0x4F798B): palette at 0x6AAD18, entry 45.
    const auto *palette = H3GamePalette::Get();
    return palette ? palette->color[45] : H3RGB565(248, 252, 0);
}
std::string Text(const char *key, const std::vector<std::string> &args = {})
{
    const std::string name = key;
    const char *script = name.find("junk") == 0                                            ? "108"
                         : name.find("palace") == 0                                        ? "11"
                         : name.find("arcane") == 0 || name == "give" || name == "receive" ? "104"
                         : name.find("altar") == 0 || name == "neutral" || name == "before" || name == "after" ||
                                 name == "unchanged" || name == "randomTown"
                             ? "14"
                             : "12";
    return Era::tr((std::string("wog.") + script + ".native.ui." + name).c_str(), args);
}
void Visible(H3DlgItem *item, bool show)
{
    if (item)
    {
        if (show)
            item->ShowActivate();
        else
            item->HideDeactivate();
    }
}
void Enabled(H3DlgItem *item, bool enable)
{
    if (item)
    {
        if (enable)
        {
            item->UnShade();
            item->Activate();
        }
        else
        {
            item->Shade();
            item->DeActivate();
        }
    }
}
class ObjectDialog : public H3Dlg
{
    bool accepted = false;
    int lastSelection = -1;
    DWORD lastPress = 0;

  protected:
    void ResetDoubleClick()
    {
        lastSelection = -1;
    }
    bool DoubleClick(int selection)
    {
        const DWORD now = GetTime();
        const bool twice = lastSelection == selection && now - lastPress < 300;
        lastSelection = twice ? -1 : selection;
        lastPress = now;
        if (twice && P_SoundMgr)
            P_SoundMgr->ClickSound();
        return twice;
    }
    H3DlgDefButton *okay = nullptr;
    H3DlgText *Label(int x, int y, int w, int h, const std::string &text, int id = -1,
                     eTextColor color = eTextColor::REGULAR)
    {
        return CreateText(x, y, w, h, text.c_str(), NH3Dlg::Text::SMALL, color, id, eTextAlignment::MIDDLE_CENTER);
    }
    H3DlgDefButton *Button(int x, int y, int id, const std::string &text)
    {
        auto *button = H3DlgCaptionButton::Create(x, y, id, NH3Dlg::Assets::OVBUTN3, text.c_str(), NH3Dlg::Text::SMALL,
                                                  0, 0, FALSE, 0, eTextColor::REGULAR);
        if (button)
        {
            button->SetClickFrame(1);
            AddItem(button);
            // Native DEF buttons consume the press and report only LBUTTON_CLICK on release.
            // Let a text control deliver LBUTTON_DOWN while the button supplies its appearance.
            button->DeActivate();
            Label(x, y, button->GetWidth(), button->GetHeight(), h3_NullString, id);
        }
        return button;
    }
    H3DlgFrame *Border(int x, int y, int width, int height)
    {
        auto *frame = CreateFrame(x, y, width, height, -1, H3RGB565(116, 100, 70));
        if (frame)
        {
            frame->Disable();
            frame->DeActivate();
        }
        return frame;
    }
    virtual bool CanAccept() const
    {
        return true;
    }
    void UpdateOkay()
    {
        Enabled(okay, CanAccept());
    }
    void SetSlider(H3DlgScrollbar *slider, int maximum, int value)
    {
        if (!slider)
            return;
        // The native slider needs at least two ticks (its thumb calculation divides by ticks - 1).
        const int ticks = (std::max)(2, maximum + 1);
        if (slider->GetTicksCount() != ticks)
            THISCALL_2(void, 0x5973B0, slider, ticks);
        THISCALL_2(void, 0x5964D0, slider, (std::max)(0, (std::min)(maximum, value)));
        slider->SetButtonPosition();
        Enabled(slider, maximum > 0);
    }

  public:
    ObjectDialog(int width, int height, const std::string &title, bool customLayout = false, bool statusBar = false)
        : H3Dlg(width, height, -1, -1, statusBar, statusBar)
    {
        if (customLayout)
            return;
        util::AddDialogBackground(*this, width, height);
        CreateText(20, 12, width - 40, 30, title.c_str(), NH3Dlg::Text::BIG, eTextColor::GOLD, -1,
                   eTextAlignment::MIDDLE_CENTER);
        okay = CreateOKButton(width / 2 - 82, height - 62, 1, FALSE);
        CreateCancelButton(width / 2 + 18, height - 62, 2, FALSE);
    }
    virtual BOOL Select(INT, H3Msg &)
    {
        return TRUE;
    }
    BOOL DialogProc(H3Msg &msg) override
    {
        if (msg.IsLeftDown())
            return Select(msg.itemId, msg);
        // Handle a press before a native button enters its modal release loop too.
        if (msg.command == eMsgCommand::LCLICK_OUTSIDE)
        {
            auto *item = ItemAtPosition(msg);
            if (item)
                return Select(item->GetID(), msg);
        }
        return TRUE;
    }
    BOOL OnLeftClick(INT id, H3Msg &) override
    {
        if (id == 1 && CanAccept())
        {
            accepted = true;
            Stop();
            return FALSE;
        }
        if (id == 2)
        {
            Stop();
            return FALSE;
        }
        return TRUE;
    }
    BOOL OnKeyPress(eVKey key, eMsgFlag) override
    {
        if (key == eVKey::H3VK_ESCAPE || (key == eVKey::H3VK_ENTER && CanAccept()))
        {
            accepted = key == eVKey::H3VK_ENTER;
            Stop();
            return FALSE;
        }
        return TRUE;
    }
    bool Run()
    {
        const int previous = P_WindowManager->resultItemID;
        Start();
        P_WindowManager->resultItemID = previous;
        return accepted;
    }
};

class SkullDialog final : public ObjectDialog
{
    std::function<void(const SkullTarget &)> searchTarget;
    int tab = 0, row = 0, selected = -1;
    std::vector<int> artifacts, filtered;
    H3DlgEdit *search = nullptr;
    std::string query;
    H3DlgDef *icons[2][64]{};
    H3DlgFrame *frames[64]{};
    H3DlgText *detail = nullptr;
    H3DlgScrollbar *scroll = nullptr;
    H3DlgDefButton *tabs[2]{};
    int Count() const
    {
        return int(filtered.size());
    }
    int MaximumRow() const
    {
        return (std::max)(0, (Count() + 7) / 8 - 8);
    }
    int Value(int cell) const
    {
        const int index = row * 8 + cell;
        return index >= 0 && index < Count() ? filtered[index] : -1;
    }
    bool CanAccept() const override
    {
        return selected >= 0;
    }
    void Filter()
    {
        ResetDoubleClick();
        query = search ? search->GetText() : h3_NullString;
        filtered.clear();
        const int count = tab == 0 ? int(artifacts.size()) : 70;
        for (int i = 0; i < count; ++i)
        {
            const int id = tab == 0 ? artifacts[i] : i;
            const char *name = tab == 0 ? H3Artifact(id, -1).GetName() : H3Spell::Get()[id].name;
            // Game strings use the current ANSI code page; CompareString handles Cyrillic case too.
            const int length = int(query.size());
            bool match = length == 0;
            if (name)
                for (int pos = 0, end = int(libc::strlen(name)) - length; !match && pos <= end; ++pos)
                    match = CompareStringA(LOCALE_USER_DEFAULT, NORM_IGNORECASE, name + pos, length, query.c_str(),
                                           length) == CSTR_EQUAL;
            if (match)
                filtered.push_back(id);
        }
        row = 0;
        selected = -1;
        SetSlider(scroll, MaximumRow(), 0);
        Refresh();
    }
    static void __fastcall Scrolled(int tick, H3BaseDlg *dialog)
    {
        auto *self = static_cast<SkullDialog *>(dialog);
        self->ResetDoubleClick();
        self->row = (std::min)(tick, self->MaximumRow());
        self->Refresh();
        self->Redraw();
    }
    void Refresh()
    {
        for (int cell = 0; cell < 64; ++cell)
        {
            const int value = Value(cell);
            for (int sheet = 0; sheet < 2; ++sheet)
            {
                if (icons[sheet][cell])
                {
                    if (value >= 0 && sheet == tab)
                    {
                        const auto *def = icons[sheet][cell]->GetDef();
                        const int frame = tab == 1 ? value + 1 : value;
                        icons[sheet][cell]->SetFrame(
                            def && def->groupsCount && def->groups[0] && frame < def->groups[0]->count ? frame : 0);
                    }
                    Visible(icons[sheet][cell], value >= 0 && sheet == tab);
                }
            }
            Visible(frames[cell], value >= 0 && value == selected);
        }
        if (detail)
        {
            const std::string description = filtered.empty() ? Text("noMatches")
                                            : selected < 0   ? Text("skullSelect")
                                            : tab == 0       ? H3Artifact(selected, -1).GetName()
                                                             : H3Spell::Get()[selected].name;
            detail->SetText(description.c_str());
        }
        UpdateOkay();
        for (int i = 0; i < 2; ++i)
            if (tabs[i])
                tabs[i]->SetFrame(i == tab ? 1 : 0);
    }
    void SwitchTab(int next)
    {
        tab = next;
        if (search)
        {
            search->SetText(h3_NullString);
            search->SetFocus(FALSE);
        }
        Filter();
    }

  public:
    explicit SkullDialog(const std::function<void(const SkullTarget &)> &searchTarget = {})
        : ObjectDialog(504, 590, util::ObjectName(objects::LIVING_SKULL)), searchTarget(searchTarget)
    {
        for (int id = 0; id < H3ArtifactCount::Get(); ++id)
            if (id != eArtifact::SPELL_SCROLL && id != 144 && id != 145 && util::ArtifactEnabled(id))
                artifacts.push_back(id);
        tabs[0] = Button(36, 54, 10, Text("artifacts"));
        tabs[1] = Button(192, 54, 11, Text("scrolls"));
        Label(314, 48, 56, 28, Text("search"));
        search = CreateEdit(370, 48, 108, 28, 80, h3_NullString, NH3Dlg::Text::SMALL, eTextColor::REGULAR,
                            eTextAlignment::MIDDLE_LEFT, nullptr, 30, TRUE);
        if (search)
            search->SetAutoredraw(TRUE);
        for (int cell = 0; cell < 64; ++cell)
        {
            const int x = 24 + (cell % 8) * 54, y = 86 + (cell / 8) * 50;
            icons[0][cell] = CreateDef(x + 3, y + 3, 100 + cell, NH3Dlg::Assets::ARTIFACT_DEF, 0);
            icons[1][cell] = CreateDef(x + 1, y + 6, 200 + cell, NH3Dlg::Assets::SPELL_SMALL, 0);
            Border(x, y, 50, 48);
            frames[cell] = CreateFrame(x, y, 50, 48, 300 + cell, SelectionColor());
        }
        scroll = CreateScrollbar(464, 86, 16, 398, 20, (std::max)(2, MaximumRow() + 1), Scrolled, FALSE, 8);
        detail = Label(24, 490, 456, 30, Text("skullSelect"));
        Filter();
    }
    BOOL Select(INT id, H3Msg &msg) override
    {
        if (id >= 10 && id <= 11)
            SwitchTab(id - 10);
        else if (id >= 100 && id < 364 && id % 100 < 64 && Value(id % 100) >= 0)
        {
            selected = Value(id % 100);
            Refresh();
            if (DoubleClick(tab * 1000 + selected))
                return OnLeftClick(1, msg);
        }
        else
            return TRUE;
        Redraw();
        return FALSE;
    }
    BOOL DialogProc(H3Msg &msg) override
    {
        // DefaultProc delivers editing first; the next UI message observes the updated buffer.
        if (search && query != search->GetText())
        {
            Filter();
            Redraw();
        }
        return ObjectDialog::DialogProc(msg);
    }
    BOOL OnRightClick(H3DlgItem *item) override
    {
        const int id = item ? item->GetID() : -1;
        const int cell = id >= 100 && id < 364 ? id % 100 : -1;
        if (cell >= 0 && cell < 64 && Value(cell) >= 0)
        {
            const int value = Value(cell);
            H3Messagebox::RMC(tab == 0 ? H3Artifact(value, -1).GetDescription() : H3Spell::Get()[value].description[0]);
        }
        return TRUE;
    }
    BOOL OnMouseWheel(INT direction) override
    {
        ResetDoubleClick();
        row = (std::max)(0, (std::min)(MaximumRow(), row + (direction > 0 ? -1 : 1)));
        SetSlider(scroll, MaximumRow(), row);
        Refresh();
        Redraw();
        return TRUE;
    }
    BOOL OnLeftClick(INT id, H3Msg &msg) override
    {
        if (id == 1 && searchTarget && CanAccept())
        {
            searchTarget({tab == 0 ? eObject::ARTIFACT : eObject::SPELL_SCROLL, selected});
            Redraw();
            return FALSE;
        }
        return ObjectDialog::OnLeftClick(id, msg);
    }
    BOOL OnKeyPress(eVKey key, eMsgFlag flag) override
    {
        if (key == eVKey::H3VK_ENTER && searchTarget)
        {
            H3Msg msg{};
            return OnLeftClick(1, msg);
        }
        return ObjectDialog::OnKeyPress(key, flag);
    }
    SkullTarget Choose()
    {
        if (!Run())
            return {};
        return {tab == 0 ? eObject::ARTIFACT : eObject::SPELL_SCROLL, selected};
    }
};

class SkullServiceDialog final : public ObjectDialog
{
    SkullService service;
    std::function<void(int, SkullService &)> action;
    H3DlgText *message = nullptr, *choices[3]{};
    H3DlgFrame *frames[3]{};
    int selected = 0, revision = 0;
    void Refresh()
    {
        message->SetText(service.text.c_str());
        for (int i = 0; i < 3; ++i)
        {
            const bool show = i < int(service.actions.size());
            Visible(choices[i], show);
            Visible(frames[i], show && i == selected);
            if (show)
                choices[i]->SetText(service.actions[i].c_str());
        }
    }
    BOOL Execute(H3Msg &msg)
    {
        if (service.actions.empty())
            return ObjectDialog::OnLeftClick(1, msg);
        action(selected, service);
        selected = 0;
        ++revision;
        Refresh();
        Redraw();
        return FALSE;
    }

  public:
    SkullServiceDialog(SkullService service, const std::function<void(int, SkullService &)> &action)
        : ObjectDialog(504, 440, util::ObjectName(objects::LIVING_SKULL)), service(std::move(service)), action(action)
    {
        if (this->service.artifact >= 0)
            CreateDef(230, 52, -1,
                      this->service.spell >= 0 ? NH3Dlg::Assets::SPELL_SMALL : NH3Dlg::Assets::ARTIFACT_DEF,
                      this->service.spell >= 0 ? this->service.spell + 1 : this->service.artifact);
        message = Label(32, 104, 440, 118, this->service.text);
        for (int i = 0; i < 3; ++i)
        {
            choices[i] = Label(32, 230 + i * 44, 440, 40, h3_NullString, 100 + i);
            frames[i] = CreateFrame(32, 230 + i * 44, 440, 40, 100 + i, SelectionColor());
        }
        Refresh();
    }
    BOOL Select(INT id, H3Msg &msg) override
    {
        if (id < 100 || id >= 100 + int(service.actions.size()))
            return TRUE;
        selected = id - 100;
        Refresh();
        Redraw();
        return DoubleClick(revision * 4 + selected) ? Execute(msg) : FALSE;
    }
    BOOL OnLeftClick(INT id, H3Msg &msg) override
    {
        return id == 1 ? Execute(msg) : ObjectDialog::OnLeftClick(id, msg);
    }
    BOOL OnKeyPress(eVKey key, eMsgFlag flag) override
    {
        if (key == eVKey::H3VK_ENTER)
        {
            H3Msg msg{};
            return Execute(msg);
        }
        return ObjectDialog::OnKeyPress(key, flag);
    }
};

class DwellingDialog final : public ObjectDialog
{
    H3Hero *hero;
    const std::vector<std::pair<int, int>> &stacks;
    int gold;
    H3DlgHintBar *hintBar = nullptr;

    bool CanAccept() const override
    {
        return P_Main->players[hero->owner].playerResources.gold >= gold && util::CanAddArmy(hero->army, stacks);
    }
    void Hint(H3DlgItem *item, const std::string &text)
    {
        if (item)
            item->SetHints(text.c_str(), h3_NullString, TRUE);
    }
    void Panel(int x, int y, int width, int height)
    {
        if (background)
        {
            background->DarkenArea(x, y, width, height, 25);
            background->DrawThickFrame(x - 1, y - 1, width + 2, height + 2, 1, H3RGB888(0x7A, 0x65, 0x48));
        }
    }

  public:
    DwellingDialog(H3Hero *hero, const std::vector<std::pair<int, int>> &stacks, int gold)
        : ObjectDialog(660, 590, h3_NullString, true, true), hero(hero), stacks(stacks), gold(gold)
    {
        CreateText(20, 12, 620, 30, util::ObjectName(objects::MYSTERIOUS_DWELLING).c_str(), NH3Dlg::Text::BIG,
                   eTextColor::HIGHLIGHT, -1, eTextAlignment::MIDDLE_CENTER);
        Label(28, 48, 604, 54, util::Tr("dwelling.offer"));
        for (int i = 0; i < int(stacks.size()) && i < 7; ++i)
        {
            const int columns = (std::min)(4, int(stacks.size()) - (i / 4) * 4);
            const int x = (660 - columns * 146) / 2 + (i % 4) * 146, y = 110 + (i / 4) * 118;
            const auto &stack = stacks[i];
            const int id = 100 + i;
            const auto hint = util::Tr("dwelling.creatureHint", {"count", std::to_string(stack.second),
                "creature", P_CreatureInformation[stack.first].namePlural,
                "gold", std::to_string(int64_t(util::CreatureGoldCost(stack.first)) * stack.second)});
            Panel(x + 42, y, 58, 64);
            Hint(CreateDef(x + 42, y, id, NH3Dlg::Assets::CREATURE_LARGE, stack.first + 2), hint);
            Panel(x + 3, y + 66, 136, 44);
            Hint(Label(x + 3, y + 66, 136, 44,
                       std::to_string(stack.second) + " " + P_CreatureInformation[stack.first].namePlural, id), hint);
        }
        Label(24, 350, 612, 28, util::Tr("dwelling.army", {"hero", hero->name}), -1, eTextColor::HIGHLIGHT);
        for (int slot = 0; slot < 7; ++slot)
        {
            const int x = 85 + slot * 72, y = 384, id = 200 + slot;
            const int creature = hero->army.type[slot], count = hero->army.count[slot];
            const bool occupied = util::ValidCreature(creature) && count > 0;
            const auto hint = occupied ? std::to_string(count) + " " + P_CreatureInformation[creature].namePlural
                                      : util::Tr("dwelling.emptySlot");
            Panel(x, y, 58, 64);
            Hint(CreateDef(x, y, id, NH3Dlg::Assets::CREATURE_LARGE, occupied ? creature + 2 : 0), hint);
            Panel(x, y + 66, 58, 18);
            Hint(Label(x, y + 66, 58, 18, occupied ? std::to_string(count) : h3_NullString, id), hint);
        }
        const int available = P_Main->players[hero->owner].playerResources.gold;
        CreateDef(30, 486, -1, NH3Dlg::Assets::RESOURCE_DEF, 6);
        Label(66, 476, 328, 36, util::Tr("dwelling.price", {"gold", std::to_string(gold),
              "available", std::to_string(available)}), -1, eTextColor::GOLD);
        const auto reason = available < gold ? util::Tr("dwelling.noGold", {"gold", std::to_string(gold - available)})
                          : !util::CanAddArmy(hero->army, stacks) ? util::Tr("dwelling.noRoom")
                          : util::Tr("dwelling.ready");
        Label(24, 514, 370, 44, reason);
        CreatePcx(419, 519, -1, NH3Dlg::Assets::BOX_64_32_PCX);
        okay = CreateButton(420, 520, 1, "IBY6432.DEF", 0, 1, FALSE, eVKey::H3VK_B);
        Hint(okay, util::Tr("dwelling.buy", {"gold", std::to_string(gold)}));
        Label(410, 552, 84, 12, util::Tr("dwelling.hire"));
        CreatePcx(575, 519, -1, NH3Dlg::Assets::BOX_64_32_PCX);
        auto *exit = CreateButton(576, 520, 2, "IOK6432.DEF", 0, 1, FALSE, eVKey::H3VK_ENTER);
        if (exit)
            exit->AddHotkey(eVKey::H3VK_ESCAPE);
        Hint(exit, util::Tr("dwelling.close"));
        UpdateOkay();
        hintBar = CreateHint(8, 568, 644, 18);
    }
    BOOL OnKeyPress(eVKey, eMsgFlag) override
    {
        // Native button hotkeys: B hires, Enter/Escape close without purchasing.
        return TRUE;
    }
    BOOL OnRightClick(H3DlgItem *item) override
    {
        const int id = item ? item->GetID() : -1;
        if (id >= 200 && id < 207)
        {
            const int slot = id - 200;
            if (util::ValidCreature(hero->army.type[slot]) && hero->army.count[slot] > 0)
                hero->ShowCreatureDialog(slot, TRUE);
        }
        else if (id >= 100 && id < 100 + int(stacks.size()))
        {
            const int previous = P_WindowManager->resultItemID;
            alignas(4) unsigned char storage[sizeof(H3CreatureInfoDlg)];
            auto *info = reinterpret_cast<H3CreatureInfoDlg *>(storage);
            THISCALL_5(void, 0x5F45B0, info, stacks[id - 100].first, 119, 32, FALSE);
            THISCALL_1(void, 0x5F4B90, info);
            THISCALL_1(void, 0x5F4980, info);
            P_WindowManager->resultItemID = previous;
        }
        return TRUE;
    }
    BOOL DialogProc(H3Msg &msg) override
    {
        if (hintBar)
            hintBar->ShowHint(&msg);
        return ObjectDialog::DialogProc(msg);
    }
};
class PalaceGameDialog final : public ObjectDialog
{
    int selected = 0;
    bool artifacts;
    H3DlgFrame *frames[2]{};

  public:
    explicit PalaceGameDialog(bool available)
        : ObjectDialog(520, 290, util::ObjectName(objects::PALACE_OF_DREAMS)), artifacts(available)
    {
        CreateDef(124, 82, 100, NH3Dlg::Assets::RESOURCE_DEF, 6);
        CreateDef(350, 76, 101, NH3Dlg::Assets::ARTIFACT_DEF, 7);
        Label(48, 132, 180, 46, Text("palaceResources"), 100);
        Label(292, 132, 180, 46, Text("palaceArtifacts"), 101);
        for (int i = 0; i < 2; ++i)
        {
            Label(48 + i * 244, 66, 180, 118, h3_NullString, 100 + i);
            frames[i] = CreateFrame(48 + i * 244, 66, 180, 118, 100 + i, SelectionColor());
        }
        Visible(frames[1], false);
        Label(28, 190, 464, 28, Text("palaceCost"));
    }
    BOOL Select(INT id, H3Msg &msg) override
    {
        if (id != 100 && id != 101)
            return TRUE;
        if (id == 101 && !artifacts)
            return FALSE;
        selected = id - 100;
        for (int i = 0; i < 2; ++i)
            Visible(frames[i], i == selected);
        if (DoubleClick(selected))
            return ObjectDialog::OnLeftClick(1, msg);
        Redraw();
        return FALSE;
    }
    int Choose()
    {
        return Run() ? selected : -1;
    }
};

class PalaceSpinDialog final : public ObjectDialog
{
    bool artifacts, repeat;
    std::array<int, 3> reels;

  public:
    PalaceSpinDialog(bool artifacts, const std::array<int, 3> &reels, const std::string &message, bool repeat)
        : ObjectDialog(520, 330, util::ObjectName(objects::PALACE_OF_DREAMS)), artifacts(artifacts), repeat(repeat),
          reels(reels)
    {
        for (int i = 0; i < 3; ++i)
        {
            auto *icon = CreateDef(112 + i * 120, 68, 100 + i,
                                   artifacts ? NH3Dlg::Assets::ARTIFACT_DEF : NH3Dlg::Assets::RESOURCE_DEF, 0);
            if (icon)
            {
                auto *def = icon->GetDef();
                if (def && def->groupsCount && def->groups[0] && reels[i] < def->groups[0]->count)
                    icon->SetFrame(reels[i]);
            }
        }
        Label(28, 124, 464, 102, message);
        Label(28, 230, 464, 28, Text(repeat ? "palaceAgain" : "palaceClose"));
    }
    BOOL OnRightClick(H3DlgItem *item) override
    {
        const int index = item ? item->GetID() - 100 : -1;
        if (artifacts && index >= 0 && index < 3 && util::ValidArtifact(reels[index]))
            H3Messagebox::RMC(H3Artifact(reels[index], -1).GetDescription());
        return TRUE;
    }
    bool Again()
    {
        return Run() && repeat;
    }
};

class JunkDialog final : public ObjectDialog
{
    std::vector<JunkOffer> offers;
    std::function<void(std::vector<JunkOffer> &)> update;
    std::function<bool(const JunkOffer &)> trade;
    int first = 0, selected = -1, traded = 0;
    H3DlgDef *icons[8]{}, *rewards[8]{};
    H3DlgText *names[8]{}, *counts[8]{}, *title = nullptr, *reward = nullptr, *stock = nullptr, *status = nullptr;
    H3DlgFrame *frames[8]{};
    H3DlgScrollbar *scroll = nullptr;
    bool CanAccept() const override
    {
        return selected >= 0 && selected < int(offers.size()) && offers[selected].available;
    }
    static void __fastcall Scrolled(int tick, H3BaseDlg *dialog)
    {
        auto *self = static_cast<JunkDialog *>(dialog);
        self->first = (std::max)(0, (std::min)(int(self->offers.size()) - 8, tick));
        self->Refresh();
        self->Redraw();
    }
    std::string Name(const JunkOffer &offer) const
    {
        return offer.artifact == eArtifact::SPELL_SCROLL && offer.subtype >= 0
                   ? std::string(H3Artifact(offer.artifact, -1).GetName()) + ": " + H3Spell::Get()[offer.subtype].name
                   : H3Artifact(offer.artifact, -1).GetName();
    }
    void Refresh()
    {
        update(offers);
        for (int row = 0; row < 8; ++row)
        {
            const int index = first + row;
            const bool shown = index < int(offers.size());
            Visible(icons[row], shown);
            Visible(names[row], shown);
            Visible(counts[row], shown);
            Visible(frames[row], shown && selected == index);
            if (!shown)
                continue;
            const auto &offer = offers[index];
            if (icons[row])
                icons[row]->SetFrame(offer.artifact);
            if (names[row])
                names[row]->SetText(Name(offer).c_str());
            if (counts[row])
                counts[row]->SetText(Text("junkCount", {"count", std::to_string(offer.count)}).c_str());
        }
        const auto *offer = selected >= 0 && selected < int(offers.size()) ? &offers[selected] : nullptr;
        if (title)
            title->SetText(offer ? Name(*offer).c_str() : Text("junkSelect").c_str());
        if (reward)
            reward->SetText(offer ? offer->reward.c_str() : h3_NullString);
        if (stock)
            stock->SetText(offer ? Text(offer->available ? "junkReady" : "junkBlocked").c_str() : h3_NullString);
        for (int kind = 1; kind < 8; ++kind)
        {
            Visible(rewards[kind], offer && offer->rewardIcon == kind);
            if (offer && offer->rewardIcon == kind && rewards[kind])
            {
                auto *def = rewards[kind]->GetDef();
                if (def && def->groupsCount && def->groups[0] && offer->rewardFrame >= 0 &&
                    offer->rewardFrame < def->groups[0]->count)
                    rewards[kind]->SetFrame(offer->rewardFrame);
            }
        }
        UpdateOkay();
    }
    BOOL Exchange()
    {
        ResetDoubleClick();
        Refresh();
        if (!CanAccept())
            return FALSE;
        const auto quote = offers[selected];
        const bool done = trade(quote);
        if (done)
            ++traded;
        if (status)
            status->SetText(Text(done ? "junkDone" : "junkChanged", {"count", std::to_string(traded)}).c_str());
        Refresh();
        Redraw();
        return FALSE;
    }

  public:
    JunkDialog(std::vector<JunkOffer> offers, const std::function<void(std::vector<JunkOffer> &)> &update,
               const std::function<bool(const JunkOffer &)> &trade)
        : ObjectDialog(760, 570, util::ObjectName(objects::JUNK_MERCHANT)), offers(std::move(offers)), update(update),
          trade(trade)
    {
        for (int row = 0; row < 8; ++row)
        {
            const int y = 70 + row * 50;
            icons[row] = CreateDef(28, y + 2, 100 + row, NH3Dlg::Assets::ARTIFACT_DEF, 0);
            names[row] = Label(80, y, 316, 28, h3_NullString, 100 + row);
            counts[row] = Label(80, y + 28, 316, 18, h3_NullString, 100 + row);
            frames[row] = CreateFrame(22, y, 382, 46, 100 + row, SelectionColor());
        }
        scroll = CreateScrollbar(412, 70, 16, 396, 20, (std::max)(2, int(this->offers.size()) - 7), Scrolled, FALSE, 1);
        title = Label(448, 70, 286, 46, Text("junkSelect"));
        const char *defs[] = {nullptr,
                              NH3Dlg::Assets::ARTIFACT_DEF,
                              "resour82.def",
                              NH3Dlg::Assets::CREATURE_LARGE,
                              NH3Dlg::Assets::PSKILL_42,
                              NH3Dlg::Assets::SPELLS_DEF,
                              "PSKILL.def",
                              "SECSK82.DEF"};
        for (int kind = 1; kind < 8; ++kind)
        {
            H3DefLoader def(defs[kind]);
            rewards[kind] = CreateDef(590 - (def.Get() ? def->widthDEF : 44) / 2, 124, 400 + kind, defs[kind], 0);
        }
        Border(440, 62, 302, 398);
        Border(20, 62, 412, 406);
        reward = Label(448, 198, 286, 104, h3_NullString);
        stock = Label(448, 312, 286, 82, h3_NullString);
        status = Label(28, 474, 704, 28, Text("junkInstruction"));
        SetSlider(scroll, (std::max)(0, int(this->offers.size()) - 8), 0);
        Refresh();
    }
    BOOL Select(INT id, H3Msg &) override
    {
        if (id < 100 || id >= 108 || first + id - 100 >= int(offers.size()))
            return TRUE;
        selected = first + id - 100;
        Refresh();
        Redraw();
        return DoubleClick(selected) ? Exchange() : FALSE;
    }
    BOOL OnLeftClick(INT id, H3Msg &msg) override
    {
        return id == 1 ? Exchange() : ObjectDialog::OnLeftClick(id, msg);
    }
    BOOL OnKeyPress(eVKey key, eMsgFlag flag) override
    {
        return key == eVKey::H3VK_ENTER ? Exchange() : ObjectDialog::OnKeyPress(key, flag);
    }
    BOOL OnMouseWheel(INT direction) override
    {
        first = (std::max)(0, (std::min)((std::max)(0, int(offers.size()) - 8), first + (direction > 0 ? -1 : 1)));
        SetSlider(scroll, (std::max)(0, int(offers.size()) - 8), first);
        Refresh();
        Redraw();
        return TRUE;
    }
    BOOL OnRightClick(H3DlgItem *item) override
    {
        const int row = item ? item->GetID() - 100 : -1;
        if (row >= 0 && row < 8 && first + row < int(offers.size()))
            H3Messagebox::RMC(H3Artifact(offers[first + row].artifact, offers[first + row].subtype).GetDescription());
        return TRUE;
    }
};

class SummoningDialog final : public ObjectDialog
{
    std::vector<SummoningOffer> offers;
    std::vector<H3Town *> towns[2];
    std::vector<H3Town *> swappedPortraits[2];
    std::function<bool(int)> recruit;
    int first = 0, mode = 0, positions[2]{};
    bool processingStopped = false;
    H3DlgDef *portraits[5]{}, *creatures[5][7]{};
    H3DlgText *names[5]{}, *counts[5][7]{};
    H3DlgPcx16 *namePanels[5]{}, *portraitPanels[5]{}, *countPanels[5][7]{}, *creaturePanels[5][7]{};
    H3DlgPcx16 *dividers[4]{};
    H3DlgScrollbar *scroll = nullptr;
    H3DlgDefButton *modeButtons[2]{};
    H3DlgPcx *garrisonPortraits[5]{};
    H3DlgText *ranks[5][7]{}, *instruction = nullptr, *emptyPage = nullptr;
    int MaximumRow() const
    {
        return (std::max)(0, int(towns[mode].size()) - 5);
    }
    bool ShowsHero(H3Town *town) const
    {
        const auto &swapped = swappedPortraits[mode];
        return town->GetGarrisonHero() &&
               ((mode == 1) != (std::find(swapped.begin(), swapped.end(), town) != swapped.end()));
    }
    BOOL SwitchMode(int requested)
    {
        if (requested == mode)
            return FALSE;
        positions[mode] = first;
        mode = requested;
        first = positions[mode];
        SetSlider(scroll, MaximumRow(), first);
        if (scroll)
            scroll->SetBigStep(1);
        Refresh();
        Redraw();
        return FALSE;
    }
    int Offer(int cell) const
    {
        const int town = first + cell / 7, slot = cell % 7;
        if (town < 0 || town >= int(towns[mode].size()))
            return -1;
        for (int i = 0; i < int(offers.size()); ++i)
            if (offers[i].town == towns[mode][town] && (offers[i].sourceSlot >= 0) == (mode == 1) &&
                (mode ? offers[i].sourceSlot : offers[i].level) == slot)
                return i;
        return -1;
    }
    void Hint(H3DlgItem *item, const std::string &text)
    {
        if (item)
            item->SetHints(text.c_str(), h3_NullString, TRUE);
    }
    void Refresh()
    {
        if (instruction)
            instruction->SetText(util::Tr(mode ? "summon.chooseGarrison" : "summon.choose").c_str());
        if (emptyPage)
            emptyPage->SetText(util::Tr(mode ? "summon.noGarrison" : "summon.noRecruits").c_str());
        Visible(emptyPage, towns[mode].empty());
        for (int button = 0; button < 2; ++button)
            if (modeButtons[button])
            {
                modeButtons[button]->SetFrame(button == mode ? 1 : 0);
                // SettingsPage::SetVisible blocks the active native tab's press with state 4096.
                modeButtons[button]->SendCommand(button == mode ? 5 : 6, 4096);
                Hint(modeButtons[button], util::Tr(button ? "summon.summonModeHint" : "summon.purchaseModeHint"));
            }
        for (int row = 0; row < 5; ++row)
        {
            const int index = first + row;
            const bool shown = index < int(towns[mode].size());
            if (row < 4)
                Visible(dividers[row], index + 1 < int(towns[mode].size()));
            const bool showHero = shown && ShowsHero(towns[mode][index]);
            Visible(portraitPanels[row], shown);
            Visible(portraits[row], shown && !showHero);
            Visible(namePanels[row], shown);
            Visible(names[row], shown);
            Visible(garrisonPortraits[row], showHero);
            if (shown)
            {
                auto *town = towns[mode][index];
                auto *garrison = town->GetGarrisonHero();
                // Same large portrait and fortification frame as the native town screen.
                portraits[row]->SetFrame(THISCALL_2(int, 0x5BDB00, town, FALSE));
                names[row]->SetText(showHero ? garrison->name : town->name.String());
                if (showHero && garrisonPortraits[row])
                    garrisonPortraits[row]->SetPcx(P_HeroInfo[garrison->picture].largePortrait);
                auto hint = showHero ? util::Tr("summon.heroHint", {"hero", garrison->name, "town", town->name.String()})
                                     : util::Tr("summon.townHint", {"town", town->name.String()});
                if (garrison)
                    hint += " " + util::Tr("summon.swapPortrait");
                Hint(portraits[row], hint);
                Hint(portraitPanels[row], hint);
                Hint(garrisonPortraits[row], hint);
                Hint(namePanels[row], hint);
                Hint(names[row], hint);
            }
            for (int slot = 0; slot < 7; ++slot)
            {
                const int offerIndex = Offer(row * 7 + slot);
                Visible(creaturePanels[row][slot], shown);
                Visible(creatures[row][slot], shown);
                Visible(countPanels[row][slot], shown);
                Visible(counts[row][slot], shown);
                const bool experienced = offerIndex >= 0 && !offers[offerIndex].experienceMarks.empty();
                Visible(ranks[row][slot], experienced);
                if (offerIndex < 0)
                {
                    creatures[row][slot]->SetFrame(0);
                    counts[row][slot]->SetText(h3_NullString);
                    Hint(creaturePanels[row][slot], h3_NullString);
                    Hint(creatures[row][slot], h3_NullString);
                    Hint(countPanels[row][slot], h3_NullString);
                    Hint(counts[row][slot], h3_NullString);
                    continue;
                }
                const auto &offer = offers[offerIndex];
                creatures[row][slot]->SetFrame(offer.creature + 2);
                if (offer.count > 10000)
                {
                    char text[32];
                    Era::FormatQuantity(offer.count, text, sizeof(text), 5, 3);
                    counts[row][slot]->SetText(text);
                }
                else
                    counts[row][slot]->SetText(std::to_string(offer.count).c_str());
                auto hint = std::to_string(offer.count) + " " + P_CreatureInformation[offer.creature].namePlural +
                            ". " + offer.price;
                hint += ". " + util::Tr(mode ? "summon.summonCreatureHint" : "summon.purchaseCreatureHint");
                if (experienced)
                {
                    ranks[row][slot]->SetText(offer.experienceMarks.c_str());
                    hint += ". " + util::Tr("summon.experience", {"experience", std::to_string(offer.experience),
                                                                "rank", std::to_string(offer.rank)});
                }
                Hint(ranks[row][slot], hint);
                Hint(creaturePanels[row][slot], hint);
                Hint(creatures[row][slot], hint);
                Hint(countPanels[row][slot], hint);
                Hint(counts[row][slot], hint);
            }
        }
    }
    BOOL Open(int slot)
    {
        const int index = Offer(slot);
        if (index < 0 || processingStopped)
            return FALSE;
        // Recruitment runs another manager without blocking the parent's message loop.
        processingStopped = true;
        Deactivate(TRUE);
        const bool hired = recruit(index);
        Deactivate(FALSE);
        processingStopped = false;
        if (hired)
            Stop();
        Refresh();
        Redraw();
        return FALSE;
    }
    static void __fastcall Scrolled(int tick, H3BaseDlg *dialog)
    {
        auto *self = static_cast<SummoningDialog *>(dialog);
        self->first = (std::max)(0, (std::min)(tick, self->MaximumRow()));
        self->Refresh();
        self->Redraw();
    }
    INT vDialogProc(H3Msg &msg) override
    {
        return processingStopped ? 0 : H3Dlg::vDialogProc(msg);
    }

  public:
    SummoningDialog(const std::vector<SummoningOffer> &offers, const std::function<bool(int)> &recruit)
        : ObjectDialog(660, 590, util::ObjectName(objects::SUMMONING_STONES), true, true), offers(offers), recruit(recruit)
    {
        CreateText(20, 12, 620, 30, util::ObjectName(objects::SUMMONING_STONES).c_str(), NH3Dlg::Text::BIG,
                   eTextColor::HIGHLIGHT, -1, eTextAlignment::MIDDLE_CENTER);
        for (const auto &offer : offers)
        {
            auto &list = towns[offer.sourceSlot >= 0 ? 1 : 0];
            if (offer.town && std::find(list.begin(), list.end(), offer.town) == list.end())
                list.push_back(offer.town);
        }
        mode = towns[0].empty() ? 1 : 0;
        if (background)
            util::DrawLabelBackground(*background, 24, 46, 612, 26);
        instruction = CreateText(24, 46, 612, 26, util::Tr("summon.choose").c_str(), NH3Dlg::Text::MEDIUM,
                   eTextColor::HIGHLIGHT, -1, eTextAlignment::MIDDLE_CENTER);
        emptyPage = Label(40, 250, 560, 72, h3_NullString, -1, eTextColor::HIGHLIGHT);
        for (int row = 0; row < 5; ++row)
        {
            const int y = 80 + row * 88, id = 100 + row;
            portraitPanels[row] = util::CreateLabelBackground(*this, 52, y, 58, 64, id);
            portraits[row] = CreateDef(52, y, id, "itpt.def", 0);
            garrisonPortraits[row] = CreatePcx(52, y, 58, 64, id, P_HeroInfo[0].largePortrait);
            namePanels[row] = util::CreateLabelBackground(*this, 24, y + 64, 114, 18, id);
            names[row] = Label(24, y + 64, 114, 18, h3_NullString, id, eTextColor::HIGHLIGHT);
            for (int slot = 0; slot < 7; ++slot)
            {
                const int x = 172 + slot * 64, creatureId = 200 + row * 7 + slot;
                creaturePanels[row][slot] = util::CreateLabelBackground(*this, x, y, 58, 64, creatureId);
                creatures[row][slot] = CreateDef(x, y, creatureId, NH3Dlg::Assets::CREATURE_LARGE, 0);
                // WoG's chevron/artifact glyphs 0x14..0x1C exist in Verd10B, not smalfont.
                ranks[row][slot] = CreateText(x, y + 44, 58, 18, h3_NullString, NH3Dlg::Text::VERDANA,
                                              eTextColor::REGULAR, creatureId, eTextAlignment::MIDDLE_CENTER);
                countPanels[row][slot] = util::CreateLabelBackground(*this, x, y + 64, 58, 18, creatureId);
                counts[row][slot] = Label(x, y + 64, 58, 18, h3_NullString, creatureId);
            }
            if (row < 4)
            {
                // Center the settings-style divider in the six-pixel gap between row labels.
                if (auto *canvas = H3LoadedPcx16::Create(586, 2))
                {
                    canvas->FillRectangle(0, 0, 586, 1, 0x7A, 0x65, 0x48);
                    canvas->FillRectangle(0, 1, 586, 1, 0x31, 0x21, 0x10);
                    dividers[row] = CreatePcx16(24, y + 84, 586, 2, -1, nullptr);
                    if (dividers[row])
                        dividers[row]->SetPcx(canvas);
                    else
                        canvas->Destroy();
                }
            }
        }
        scroll = CreateScrollbar(624, 80, 16, 434, 20, (std::max)(2, int(towns[mode].size()) - 4), Scrolled, FALSE, 1);
        Hint(scroll, util::Tr("summon.scrollHint"));
        const char *modeDefs[] = {"IBY6432.DEF", "iDv6432.def"};
        for (int button = 0; button < 2; ++button)
        {
            const int x = 24 + button * 80, id = 500 + button;
            CreatePcx(x - 1, 519, -1, NH3Dlg::Assets::BOX_64_32_PCX);
            modeButtons[button] = H3DlgDefButton::Create(x, 520, id, modeDefs[button], 0, 1, FALSE,
                                                       button ? eVKey::H3VK_S : eVKey::H3VK_B);
            if (modeButtons[button])
                AddItem(modeButtons[button]);
            const auto caption = util::Tr(button ? "summon.summonMode" : "summon.purchaseMode");
            Hint(modeButtons[button], caption);
            Label(x - 6, 552, 76, 12, caption);
        }
        CreatePcx(575, 519, -1, NH3Dlg::Assets::BOX_64_32_PCX);
        okay = CreateButton(576, 520, 1, "IOK6432.DEF", 0, 1, FALSE, eVKey::H3VK_ENTER);
        if (okay)
            okay->AddHotkey(eVKey::H3VK_ESCAPE);
        Hint(okay, util::Tr("summon.closeHint"));
        SetSlider(scroll, MaximumRow(), 0);
        if (scroll)
            scroll->SetBigStep(1);
        Refresh();
    }
    BOOL Select(INT id, H3Msg &) override
    {
        if (id >= 100 && id < 105 && first + id - 100 < int(towns[mode].size()))
        {
            auto *town = towns[mode][first + id - 100];
            if (!town->GetGarrisonHero())
                return FALSE;
            auto &swapped = swappedPortraits[mode];
            const auto found = std::find(swapped.begin(), swapped.end(), town);
            if (found == swapped.end())
                swapped.push_back(town);
            else
                swapped.erase(found);
            Refresh();
            Redraw();
            return FALSE;
        }
        return id >= 200 && id < 235 ? Open(id - 200) : TRUE;
    }
    BOOL OnLeftClick(INT id, H3Msg &msg) override
    {
        return id == 500 || id == 501 ? SwitchMode(id - 500) : ObjectDialog::OnLeftClick(id, msg);
    }
    BOOL OnKeyPress(eVKey, eMsgFlag) override
    {
        // Native button hotkeys own Enter/Escape; do not close directly from ObjectDialog.
        return TRUE;
    }
    BOOL OnRightClick(H3DlgItem *item) override
    {
        const int id = item ? item->GetID() : -1;
        if (id >= 100 && id < 105 && first + id - 100 < int(towns[mode].size()))
        {
            const int previous = P_WindowManager->resultItemID;
            auto *town = towns[mode][first + id - 100];
            if (ShowsHero(town))
                town->GetGarrisonHero()->ShowDialog(FALSE, TRUE, TRUE);
            else
                THISCALL_5(void, 0x416700, H3AdventureManager::Get(), town->number,
                           GetX() + item->GetX(), GetY() + item->GetY(), TRUE);
            P_WindowManager->resultItemID = previous;
        }
        else if (id >= 200 && id < 235)
        {
            const int index = Offer(id - 200);
            if (index >= 0)
            {
                const auto &offer = offers[index];
                if (mode)
                {
                    // Real army/hero/town pointers let WoG display this stack's experience and artifacts.
                    const int previous = P_WindowManager->resultItemID;
                    THISCALL_9(void, 0x4C6910, H3Main::Get(), offer.army, offer.sourceSlot, offer.garrisonHero,
                               offer.garrisonHero ? nullptr : offer.town, 119, 20, 0, TRUE);
                    P_WindowManager->resultItemID = previous;
                    return TRUE;
                }
                // Match Dlg_Recruit_Proc: Buy constructor, RMB display, native destructor.
                const int previous = P_WindowManager->resultItemID;
                alignas(4) unsigned char storage[sizeof(H3CreatureInfoDlg)];
                auto *info = reinterpret_cast<H3CreatureInfoDlg *>(storage);
                THISCALL_5(void, 0x5F45B0, info, offers[index].creature, 119, 32, FALSE);
                THISCALL_1(void, 0x5F4B90, info);
                THISCALL_1(void, 0x5F4980, info);
                P_WindowManager->resultItemID = previous;
            }
        }
        return TRUE;
    }
    BOOL DialogProc(H3Msg &msg) override
    {
        if (hintBar)
            hintBar->ShowHint(&msg);
        return ObjectDialog::DialogProc(msg);
    }
};

class ArcaneDialog final : public ObjectDialog
{
    H3Hero *hero;
    enum
    {
        TRADE = 5,
        QUANTITY = 6,
        MAXIMUM = 7,
        EXIT = 30722
    };
    int paid = -1, wanted = -1, amount = 0;
    std::array<int, 4> clean{};
    H3DlgText *values[8]{}, *summary = nullptr;
    H3DlgText *quantities[2]{};
    H3DlgDef *selected[2]{};
    H3DlgFrame *frames[8]{};
    H3DlgDefButton *maximum = nullptr;
    H3DlgScrollbar *slider = nullptr;
    void Hint(H3DlgItem *item, const std::string &text)
    {
        if (item)
            item->SetHints(text.c_str(), h3_NullString, TRUE);
    }
    int SkillFrame(int skill) const
    {
        return skill == 3 ? 5 : skill;
    }
    int Available(int skill) const
    {
        const int minimum = skill > 1 ? 1 : 0;
        return (std::max)(0, (std::min)(clean[skill], int(static_cast<unsigned char>(hero->primarySkill[skill]))) -
                                 minimum);
    }
    void Background()
    {
        H3PcxLoader source("TPMrkReS.pcx");
        auto *canvas = H3LoadedPcx16::Create(600, 593);
        if (!source.Get() || !canvas)
        {
            if (canvas)
                canvas->Destroy();
            util::AddDialogBackground(*this, 600, 593, true);
            return;
        }
        source->palette565.ColorToPlayer(P_Main->GetPlayerID());
        source->DrawToPcx16(0, 0, 600, 593, canvas, 0, 0, FALSE);
        // Reuse the market's untouched leather above its resource slots. Keep the
        // outer frame, center divider, heading strips and lower trading panel.
        for (int side = 0; side < 2; ++side)
        {
            const int left = side ? 312 : 15, width = side ? 274 : 284;
            for (int y = 44; y < 436; y += 90)
                for (int x = 0; x < width; x += 280)
                    source->DrawToPcx16(15, 44, (std::min)(280, width - x), (std::min)(90, 436 - y), canvas, left + x,
                                        y, FALSE);
            util::DrawLabelBackground(*canvas, left + 12, 139, width - 24, 20);
            for (int skill = 0; skill < 4; ++skill)
            {
                const int x = 45 + side * 290 + skill % 2 * 130, y = 181 + skill / 2 * 122;
                canvas->DarkenArea(x, y, 110, 112, 12);
                canvas->SinkArea(x, y, 110, 112);
                canvas->DarkenArea(x + 29, y + 4, 52, 52, 35);
                canvas->SinkArea(x + 29, y + 4, 52, 52);
                util::DrawLabelBackground(*canvas, x + 4, y + 62, 102, 20);
                util::DrawLabelBackground(*canvas, x + 4, y + 84, 102, 22);
            }
        }
        AddBackground(canvas);
        canvas->Destroy();
    }
    int Maximum() const
    {
        if (paid < 0 || wanted < 0 || paid == wanted)
            return 0;
        return (std::max)(0, (std::min)(Available(paid),
                                        125 - int(static_cast<unsigned char>(hero->primarySkill[wanted]))));
    }
    bool CanAccept() const override
    {
        return amount > 0 && amount <= Maximum();
    }
    static void __fastcall Scrolled(int tick, H3BaseDlg *dialog)
    {
        auto *self = static_cast<ArcaneDialog *>(dialog);
        self->amount = (std::max)(0, (std::min)(tick, self->Maximum()));
        self->Refresh();
        self->Redraw();
    }
    void SetAmount(int value)
    {
        amount = (std::max)(0, (std::min)(value, Maximum()));
        SetSlider(slider, Maximum(), amount);
        Refresh();
        Redraw();
    }
    void Refresh()
    {
        for (int skill = 0; skill < 4; ++skill)
        {
            const auto left = std::to_string(Available(skill));
            // Dlg_Market refresh (0x5EAAE0) uses GENRLTXT[165] for trading into itself.
            const char *right = paid < 0 ? h3_NullString : skill == paid ? P_GeneralText->GetText(166) : "1";
            if (values[skill])
                values[skill]->SetText(left.c_str());
            if (values[4 + skill])
                values[4 + skill]->SetText(right);
            if (frames[skill])
            {
                if (skill == paid)
                    frames[skill]->Show();
                else
                    frames[skill]->Hide();
            }
            if (frames[4 + skill])
            {
                if (skill == wanted)
                    frames[4 + skill]->Show();
                else
                    frames[4 + skill]->Hide();
            }
        }
        if (summary)
            summary->SetText(
                Text("arcaneAmount", {"amount", std::to_string(amount), "max", std::to_string(Maximum())}).c_str());
        for (int side = 0; side < 2; ++side)
        {
            const int skill = side ? wanted : paid;
            Visible(selected[side], skill >= 0);
            if (skill >= 0)
            {
                if (selected[side])
                    selected[side]->SetFrame(SkillFrame(skill));
                Hint(selected[side], P_PrimarySkillName[skill]);
            }
            if (quantities[side])
                quantities[side]->SetText(std::to_string(amount).c_str());
        }
        Enabled(maximum, Maximum() > 0);
        UpdateOkay();
    }

  public:
    explicit ArcaneDialog(H3Hero *hero) : ObjectDialog(600, 593, h3_NullString, true), hero(hero)
    {
        Background();
        for (int skill = 0; skill < 4; ++skill)
            clean[skill] = util::CleanPrimary(hero, skill);
        // Dlg_Market1 (0x5DF9F0): bigfont.fnt, color 7, centered at y = 15.
        CreateText(0, 15, 600, 30, util::ObjectName(objects::ARCANE_TOWER).c_str(), NH3Dlg::Text::BIG,
                   eTextColor::HIGHLIGHT, -1, eTextAlignment::MIDDLE_CENTER);
        Label(27, 50, 260, 78, Text("arcaneRate"));
        summary = Label(315, 50, 260, 78, h3_NullString);
        Label(27, 139, 260, 20, Text("give"));
        Label(324, 139, 250, 20, Text("receive"));
        for (int side = 0; side < 2; ++side)
            for (int skill = 0; skill < 4; ++skill)
            {
                const int x = 45 + side * 290 + skill % 2 * 130, y = 181 + skill / 2 * 122;
                const int index = side * 4 + skill, id = 100 + index;
                Hint(Label(x, y, 110, 112, h3_NullString, id), P_PrimarySkillName[skill]);
                Hint(CreateDef(x + 34, y + 9, id, NH3Dlg::Assets::PSKILL_42, SkillFrame(skill)),
                     P_PrimarySkillName[skill]);
                Label(x + 4, y + 62, 102, 20, P_PrimarySkillName[skill], id);
                values[index] = Label(x + 4, y + 84, 102, 22, h3_NullString, id);
                frames[index] = CreateFrame(x - 1, y - 1, 112, 114, -1, SelectionColor());
                if (frames[index])
                {
                    frames[index]->Disable();
                    frames[index]->DeActivate();
                }
            }
        selected[0] = CreateDef(136, 450, 10, NH3Dlg::Assets::PSKILL_42, 0);
        selected[1] = CreateDef(424, 450, 11, NH3Dlg::Assets::PSKILL_42, 0);
        quantities[0] = Label(122, 495, 69, 19, h3_NullString, 10);
        quantities[1] = Label(410, 495, 69, 19, h3_NullString, 11);
        slider = CreateScrollbar(231, 490, 137, 16, QUANTITY, 2, Scrolled, FALSE, 0, FALSE);
        // Market hover texts (0x5ED7A0), with no right-click hints.
        maximum = CreateButton(228, 520, 64, 32, MAXIMUM, "ircbtns.def", 0, 1, FALSE);
        Hint(maximum, StrAt(0x6A58D8));
        okay = CreateButton(306, 520, 64, 32, TRADE, "TPMrkB.def", 0, 1, FALSE);
        Hint(okay, StrAt(0x6A58D0));
        auto *exit = CreateButton(515, 520, 64, 32, EXIT, "IOK6432.def", 0, 1, FALSE, eVKey::H3VK_ENTER);
        if (exit)
            exit->AddHotkey(eVKey::H3VK_ESCAPE);
        Hint(exit, StrAt(0x6A58F8));
        hintBar = CreateHint(8, 568, 585, 18);
        SetSlider(slider, Maximum(), 0);
        Refresh();
    }
    BOOL Select(INT id, H3Msg &) override
    {
        if (id >= 100 && id < 108)
        {
            if (id < 104)
                paid = id - 100;
            else
                wanted = id - 104;
            SetAmount(0);
            return FALSE;
        }
        return TRUE;
    }
    ArcaneTrade Choose()
    {
        return Run() ? ArcaneTrade{paid, wanted, amount} : ArcaneTrade{};
    }
    BOOL OnLeftClick(INT id, H3Msg &msg) override
    {
        if (id == TRADE)
            return ObjectDialog::OnLeftClick(1, msg);
        if (id == EXIT)
            return ObjectDialog::OnLeftClick(2, msg);
        if (id == MAXIMUM)
            SetAmount(Maximum());
        return TRUE;
    }
    BOOL OnKeyPress(eVKey key, eMsgFlag flag) override
    {
        if (key == eVKey::H3VK_ENTER)
            key = eVKey::H3VK_ESCAPE;
        return ObjectDialog::OnKeyPress(key, flag);
    }
    BOOL OnRightClick(H3DlgItem *item) override
    {
        const int id = item ? item->GetID() : -1;
        const int skill = id >= 100 && id < 108 ? (id - 100) % 4 : id == 10 ? paid : id == 11 ? wanted : -1;
        if (skill >= 0)
        {
            // Hero window, primary skill slots (0x4DD540): same description,
            // picture category and unsigned skill value without a leading '+'.
            const int value = (std::max)(skill > 1 ? 1 : 0,
                                         (std::min)(99, int(static_cast<unsigned char>(hero->primarySkill[skill]))));
            H3Messagebox::RMB(StrAt(0x6A75A8 + 4 * skill),
                              H3PictureCategories(
                                  static_cast<ePictureCategories>(static_cast<int>(ePictureCategories::ATTACK) + skill),
                                  value | 0x10000));
            return FALSE;
        }
        return TRUE;
    }
    BOOL DialogProc(H3Msg &msg) override
    {
        if (hintBar)
            hintBar->ShowHint(&msg);
        return ObjectDialog::DialogProc(msg);
    }
    BOOL OnMouseWheel(INT direction) override
    {
        SetAmount(amount + (direction > 0 ? 1 : -1));
        return TRUE;
    }
};

class AltarDialog final : public ObjectDialog
{
    H3Hero *hero;
    const std::array<AltarRow, 7> &rows;
    int available, mana = 0, town;
    enum
    {
        TRANSFORM = 5,
        MANA_SLIDER = 6,
        MAXIMUM = 7,
        EXIT = 30722
    };
    H3DlgDefButton *maximum = nullptr;
    H3DlgScrollbar *slider = nullptr;
    H3DlgText *summary = nullptr, *manaAvailable = nullptr, *manaInvested = nullptr, *counts[7]{};
    H3DlgDef *manaIcons[2]{};
    H3DlgDef *portraits[7]{};
    H3DlgFrame *frames[10]{};
    void Hint(H3DlgItem *item, const std::string &text, bool rightClick = true)
    {
        // An empty RMB string prevents the native fallback to the hover hint.
        if (item)
            item->SetHints(text.substr(0, text.find('\n')).c_str(), rightClick ? text.c_str() : h3_NullString, TRUE);
    }
    void Background()
    {
        // 0x565770: SkTrnBk.pcx, TwCrPort.def, 3x2 slots plus a seventh centered slot.
        // Insert 34 px above the army; the bottom controls use the 0x5E8080 market coordinates.
        H3PcxLoader source("SkTrnBk.pcx");
        auto *canvas = H3LoadedPcx16::Create(600, 593);
        if (!source.Get() || !canvas)
        {
            if (canvas)
                canvas->Destroy();
            util::AddDialogBackground(*this, 600, 593, true);
            return;
        }
        source->palette565.ColorToPlayer(P_Main->GetPlayerID());
        source->DrawToPcx16(0, 0, 600, 100, canvas, 0, 0, FALSE);
        H3PcxLoader texture(NH3Dlg::Assets::DIBOXBACK);
        const auto fill = [&](int x, int y, int width, int height) {
            if (!texture.Get() || texture->width <= 0 || texture->height <= 0)
            {
                canvas->FillRectangle(x, y, width, height, 45, 35, 25);
                return;
            }
            for (int dy = 0; dy < height; dy += texture->height)
                for (int dx = 0; dx < width; dx += texture->width)
                    texture->DrawToPcx16(0, 0, (std::min)(texture->width, width - dx),
                                         (std::min)(texture->height, height - dy), canvas, x + dx, y + dy, FALSE);
        };
        // Preserve the vertical borders; fill the inserted interiors with complete texture tiles.
        source->DrawToPcx16(0, 100, 20, 34, canvas, 0, 100, FALSE);
        source->DrawToPcx16(294, 100, 18, 34, canvas, 294, 100, FALSE);
        source->DrawToPcx16(580, 100, 20, 34, canvas, 580, 100, FALSE);
        fill(20, 100, 274, 34);
        fill(312, 100, 268, 34);
        fill(320, 54, 257, 74);
        source->DrawToPcx16(0, 100, 600, 308, canvas, 0, 134, FALSE);
        // Extend the plain player-colored panel to the market's bottom border.
        for (int y = 442; y < 564; y += 40)
        {
            const int height = (std::min)(40, 564 - y);
            source->DrawToPcx16(0, 408, 20, height, canvas, 0, y, FALSE);
            source->DrawToPcx16(580, 408, 20, height, canvas, 580, y, FALSE);
            for (int x = 20; x < 580; x += 110)
                source->DrawToPcx16(20, 410, (std::min)(110, 580 - x), height, canvas, x, y, FALSE);
        }
        source->DrawToPcx16(0, 456, 600, 29, canvas, 0, 564, FALSE);
        AddBackground(canvas);
        canvas->Destroy();
    }
    int MaximumMana() const
    {
        return (std::min)(100, available);
    }
    void SetMana(int value)
    {
        mana = (std::max)(0, (std::min)(value, MaximumMana()));
        SetSlider(slider, MaximumMana(), mana);
        Refresh();
        Redraw();
    }
    static void __fastcall Scrolled(int tick, H3BaseDlg *dialog)
    {
        auto *self = static_cast<AltarDialog *>(dialog);
        // 0x5EA060: the slider callback updates the amount and refreshes the offer.
        self->mana = (std::max)(0, (std::min)(tick, self->MaximumMana()));
        self->Refresh();
        self->Redraw();
    }
    void Refresh()
    {
        const auto cost = Text("altarCost", {"mana", std::to_string(mana), "left", std::to_string(available - mana),
                                             "chance", std::to_string(mana)});
        if (summary)
        {
            summary->SetText(cost.c_str());
            Hint(summary, cost, false);
        }
        const auto availableText = Text("altarAvailableMana", {"mana", std::to_string(available - mana)});
        const auto investedText = Text("altarInvestedMana", {"mana", std::to_string(mana)});
        if (manaAvailable)
        {
            manaAvailable->SetText(availableText.c_str());
            Hint(manaAvailable, availableText, false);
        }
        if (manaInvested)
        {
            manaInvested->SetText(investedText.c_str());
            Hint(manaInvested, investedText, false);
        }
        Hint(manaIcons[0], availableText, false);
        Hint(manaIcons[1], investedText, false);
        Hint(slider, util::Tr("altar.chooseMana") + "\n" + cost, false);
        Enabled(maximum, MaximumMana() > 0);
        for (int i = 0; i < 10; ++i)
            if (frames[i])
            {
                if (i == (town < 0 ? 9 : town))
                    frames[i]->Show();
                else
                    frames[i]->Hide();
            }
        for (int slot = 0; slot < 7; ++slot)
        {
            const auto &row = rows[slot];
            if (!util::ValidCreature(row.source) || row.count <= 0)
                continue;
            const bool neutral = town < 0 && P_CreatureInformation[row.source].town != town;
            int creature = !row.eligible                      ? row.source
                           : town >= 0                        ? row.targets[town]
                           : !neutral || row.neutrals.empty() ? row.source
                                                              : row.neutrals.front();
            const bool alternatives = row.eligible && neutral && row.neutrals.size() > 1;
            if (portraits[slot])
                portraits[slot]->SetFrame(creature + 2);
            if (counts[slot])
                counts[slot]->SetText((std::to_string(row.count) + (alternatives ? " ?" : "")).c_str());
            std::string hint = std::to_string(row.count) + " " + P_CreatureInformation[row.source].namePlural + " -> ";
            if (!row.eligible || creature == row.source)
                hint += Text("unchanged");
            else if (alternatives)
            {
                hint += Text("altarAlternatives") + " ";
                for (int id : row.neutrals)
                {
                    if (id != row.neutrals.front())
                        hint += ", ";
                    hint += P_CreatureInformation[id].namePlural;
                }
            }
            else
                hint += P_CreatureInformation[creature].namePlural;
            hint += "\n" + Text("altarPreview");
            Hint(portraits[slot], hint, false);
            Hint(counts[slot], hint, false);
        }
    }

  public:
    AltarDialog(H3Hero *hero, const std::array<AltarRow, 7> &rows)
        : ObjectDialog(600, 593, h3_NullString, true), hero(hero), rows(rows),
          available((std::max)(0, int(hero->spellPoints))), town((std::max)(0, (std::min)(8, hero->hero_class / 2)))
    {
        Background();
        Label(25, 21, 257, 18, util::ObjectName(objects::ALTAR_OF_TRANSFORMATION));
        Label(320, 21, 257, 18, Text("altarDestination"));
        if (auto *text = Label(25, 55, 257, 42, Text("altarArmy")))
            text->SetHints(nullptr, Text("altarHelp").c_str(), TRUE);
        for (int i = 0; i < 10; ++i)
        {
            const int x = 320 + i % 5 * 52, y = 55 + i / 5 * 36;
            const auto name = i == 9 ? Text("neutral") : std::string(P_TownNames[i]);
            // itpa.def uses frame 0 for random/neutral and two frames per town.
            auto *icon = CreateDef(x, y, 100 + i, NH3Dlg::Assets::TOWN_SMALL, i == 9 ? 0 : 2 * i + 2);
            Hint(icon, name + "\n" + util::Tr("altar.chooseTown"));
            frames[i] = CreateFrame(x - 1, y - 1, 50, 34, -1, SelectionColor());
            if (frames[i])
            {
                frames[i]->Disable();
                frames[i]->DeActivate();
            }
        }
        for (int slot = 0; slot < 7; ++slot)
        {
            const int x = slot == 6 ? 128 : 45 + slot % 3 * 83;
            const int y = slot == 6 ? 339 : 143 + slot / 3 * 98;
            const auto &row = rows[slot];
            if (!util::ValidCreature(row.source) || row.count <= 0)
                continue;
            auto *source = CreateDef(x, y, 200 + slot, NH3Dlg::Assets::CREATURE_LARGE, row.source + 2);
            Hint(source,
                 std::to_string(row.count) + " " + P_CreatureInformation[row.source].namePlural + "\n" +
                     Text(row.eligible ? "altarArmy" : "unchanged"),
                 false);
            Hint(Label(x - 5, y + 68, 66, 16, std::to_string(row.count), 200 + slot), source ? source->GetHint() : "",
                 false);
            portraits[slot] = CreateDef(x + 289, y, 300 + slot, NH3Dlg::Assets::CREATURE_LARGE, row.source + 2);
            counts[slot] = Label(x + 284, y + 68, 66, 16, h3_NullString, 300 + slot);
        }
        // 0x5E8080: slider and lower interaction buttons retain the market's coordinates.
        manaIcons[0] = CreateDef(136, 450, 10, "PSKIL42.def", 3);
        manaIcons[1] = CreateDef(424, 450, 11, "PSKIL42.def", 3);
        manaAvailable = Label(102, 496, 110, 36, h3_NullString, 30);
        manaInvested = Label(390, 496, 110, 36, h3_NullString, 31);
        slider = CreateScrollbar(231, 490, 137, 16, MANA_SLIDER, 2, Scrolled, FALSE, 0, FALSE);
        summary = Label(215, 445, 170, 42, h3_NullString);
        maximum = CreateButton(228, 520, 64, 32, MAXIMUM, "ircbtns.def", 0, 1, FALSE);
        Hint(maximum, Text("altarMaximum"), false);
        okay = CreateButton(306, 520, 64, 32, TRANSFORM, "TPMrkB.def", 0, 1, FALSE);
        Hint(okay, Text("altarAccept"), false);
        auto *exit = CreateButton(515, 520, 64, 32, EXIT, "IOK6432.def", 0, 1, FALSE, eVKey::H3VK_ENTER);
        if (exit)
            exit->AddHotkey(eVKey::H3VK_ESCAPE);
        Hint(exit, Text("altarCancel"), false);
        hintBar = CreateHint(8, 568, 585, 18);
        if (hintBar)
            hintBar->ShowMessage(Text("altarHint").c_str());
        // The market starts at zero; MAX moves both the amount and the slider to the upper bound.
        mana = 0;
        SetSlider(slider, MaximumMana(), mana);
        Refresh();
    }
    BOOL Select(INT id, H3Msg &) override
    {
        if (id >= 100 && id < 110)
        {
            town = id == 109 ? -1 : id - 100;
            Refresh();
            Redraw();
            return FALSE;
        }
        return TRUE;
    }
    BOOL OnLeftClick(INT id, H3Msg &msg) override
    {
        // 0x5EEC90: selections on LBUTTON_DOWN, interaction buttons on LBUTTON_CLICK.
        if (id == TRANSFORM)
            return ObjectDialog::OnLeftClick(1, msg);
        if (id == EXIT)
            return ObjectDialog::OnLeftClick(2, msg);
        if (id == MAXIMUM)
        {
            SetMana(MaximumMana());
            return TRUE;
        }
        return TRUE;
    }
    BOOL OnKeyPress(eVKey key, eMsgFlag flag) override
    {
        // The market's exit button accepts both Enter and Escape without performing a trade.
        if (key == eVKey::H3VK_ENTER)
            key = eVKey::H3VK_ESCAPE;
        return ObjectDialog::OnKeyPress(key, flag);
    }
    BOOL OnRightClick(H3DlgItem *item) override
    {
        const int id = item ? item->GetID() : -1;
        if (id >= 200 && id < 207)
        {
            hero->ShowCreatureDialog(id - 200, TRUE);
            return FALSE;
        }
        if (id >= 300 && id < 307)
        {
            const int slot = id - 300;
            const int creature = portraits[slot] ? portraits[slot]->GetFrame() - 2 : -1;
            if (util::ValidCreature(creature) && rows[slot].count > 0)
            {
                H3Army preview;
                preview.type[0] = creature;
                preview.count[0] = rows[slot].count;
                // Same native creature window as ShowCreatureDialog, with no hero or town bonuses.
                THISCALL_9(VOID, 0x4C6910, H3Main::Get(), &preview, 0, nullptr, nullptr, 119, 20, 0, TRUE);
            }
            return FALSE;
        }
        // The parent dialog displays configured right-click hints itself.
        return TRUE;
    }
    BOOL DialogProc(H3Msg &msg) override
    {
        if (hintBar)
            hintBar->ShowHint(&msg);
        return ObjectDialog::DialogProc(msg);
    }
    BOOL OnMouseWheel(INT direction) override
    {
        SetMana(mana + (direction > 0 ? 1 : -1));
        return TRUE;
    }
    AltarChoice Choose()
    {
        return Run() ? AltarChoice{mana, mana ? town : -2, true} : AltarChoice{};
    }
};
} // namespace
SkullTarget ChooseSkullTarget()
{
    return SkullDialog().Choose();
}
void ShowSkullSearch(const std::function<void(const SkullTarget &)> &search)
{
    SkullDialog(search).Run();
}
void ShowSkullService(SkullService service, const std::function<void(int, SkullService &)> &action)
{
    SkullServiceDialog(std::move(service), action).Run();
}
bool ConfirmDwellingOffer(H3Hero *hero, const std::vector<std::pair<int, int>> &stacks, int gold)
{
    return DwellingDialog(hero, stacks, gold).Run();
}
int ChoosePalaceGame(bool available)
{
    return PalaceGameDialog(available).Choose();
}
bool ShowPalaceSpin(bool artifacts, const std::array<int, 3> &reels, const std::string &message, bool repeat)
{
    return PalaceSpinDialog(artifacts, reels, message, repeat).Again();
}
void ShowJunkMerchant(std::vector<JunkOffer> offers, const std::function<void(std::vector<JunkOffer> &)> &refresh,
                      const std::function<bool(const JunkOffer &)> &trade)
{
    JunkDialog(std::move(offers), refresh, trade).Run();
}
void ShowSummoningOffers(const std::vector<SummoningOffer> &offers, const std::function<bool(int)> &recruit)
{
    if (offers.empty())
    {
        H3Messagebox::Show(util::Tr("summon.unavailable").c_str());
        return;
    }
    SummoningDialog(offers, recruit).Run();
}
ArcaneTrade ChooseArcaneTrade(H3Hero *hero)
{
    return ArcaneDialog(hero).Choose();
}
AltarChoice ChooseAltarTransformation(H3Hero *hero, const std::array<AltarRow, 7> &rows)
{
    return AltarDialog(hero, rows).Choose();
}
} // namespace handlers
} // namespace wog
