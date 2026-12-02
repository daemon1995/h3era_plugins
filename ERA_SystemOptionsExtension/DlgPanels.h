#pragma once
#include <functional>

#include "framework.h"
void DrawThickFrameOverItem(H3LoadedPcx16 *back, H3DlgItem *item);
H3DlgFrame *CreateThickFrameOverItem(H3DlgItem *item);

struct SettingsInfo
{
    LPCSTR uuid = nullptr;
    tagPOINT position = {};
    int firstItemId = 0;
    int *const valuePtr = 0;
    LPCSTR displayedName = nullptr;
    union {
        LPCSTR rmcHint;
        LPCSTR *rmcHints = nullptr;
    };
    BOOL isBlocked = FALSE;
    AdditionalConfig::ConfigEntry *configEntry = nullptr;
};
struct RadioButtonInfo
{
    LPCSTR uuid = nullptr;
    tagPOINT position;
    const int firstItemId;
    int *const valuePtr;
    LPCSTR displayedName = nullptr;
    const UINT size;
    LPCSTR *textPtrs = nullptr;
    LPCSTR *rmcHints = nullptr;
    const BOOL requiresSelection = FALSE;
    AdditionalConfig::ConfigEntry *configEntry = nullptr;
};
struct SwitchPanelInfo
{
    tagPOINT position = {};
    const int firstItemId = 0;
    int *const valuePtr = 0;
    LPCSTR displayedName = nullptr;
    const UINT defsNum = 0;
    LPCSTR *defNamesPtrs = nullptr;
    LPCSTR *rmcHints = nullptr;
    const int valuesOffset = 0;
};

struct ISetting
{
    struct Value
    {
        int *const valuePtr = nullptr;
        INT32 dlgStart = 0;
        INT32 current = 0;
        BOOL isBlocked = FALSE;
        AdditionalConfig::ConfigEntry *configEntry = nullptr;
    };
    using OnChangeCallback = std::function<void(ISetting *sender)>;
    static constexpr int WIDTH = 195;
    static constexpr int TITLE_HEIGHT = 24;
    static constexpr int BASE_SETTINGS_Y_OFFSET = 30;             // TITLE_Y_OFFSET + 6;
    static constexpr int TITLE_Y_OFFSET = BASE_SETTINGS_Y_OFFSET; // TITLE_HEIGHT + 4 + 4;

    tagPOINT position;

    struct Value value;
    H3DlgPcx16 *titleItem = nullptr;
    std::vector<std::function<void()>> languageUpdates;
    int firstClickableItemId = -1;
    int lastClickableItemId = -1;

  protected:
    OnChangeCallback m_onChange = nullptr;

  public:
    ISetting(const tagPOINT &position, const Value &value) : position(position), value(value)
    {
        if (value.valuePtr)
        {
            const int currentValue = AdditionalConfig::ReadNativeValue(value.valuePtr);
            this->value.dlgStart = currentValue;
            this->value.current = currentValue;
        }
    }
    virtual ~ISetting()
    {
        // destroy created picture buffer
        if (titleItem)
        {
            H3LoadedPcx16 *pcx = titleItem->GetPcx();
            if (pcx)
            {
                pcx->Destroy();
                titleItem->SetPcx(nullptr);
            }
        }
    };

  public:
    virtual void ClampValue() noexcept {};
    virtual void SetVisible(const BOOL visible) noexcept {};
    virtual void RefreshValue() noexcept {};
    virtual BOOL ProcessMessage(H3Msg &msg) noexcept = 0;

  public:
    void SetOnChange(OnChangeCallback cb) noexcept
    {
        m_onChange = cb;
    }

    void TriggerChange() noexcept
    {
        if (value.isBlocked)
            return;
        if (value.configEntry)
            value.configEntry->SetValue(value.current, AdditionalConfig::EOptionChangeSource::Dialog);
        else if (value.valuePtr)
            AdditionalConfig::SetNativeValue(value.valuePtr, value.current, TRUE);
        if (m_onChange)
            m_onChange(this);
        SyncFromSource(TRUE);
    }

    void SyncFromSource(const BOOL redraw) noexcept
    {
        const int sourceValue = AdditionalConfig::ReadNativeValue(value.valuePtr);
        if (value.valuePtr && value.current != sourceValue)
        {
            value.current = sourceValue;
            ClampValue();
            if (redraw)
                RefreshValue();
        }
    }

    template <class T> void BindText(T *item, LPCSTR key)
    {
        if (item && key && *key)
            languageUpdates.emplace_back([item, key = std::string(key)] { item->SetText(EraJS::read(key)); });
    }

    void BindHint(H3DlgItem *item, LPCSTR key)
    {
        if (item && key && *key)
            languageUpdates.emplace_back([item, key = std::string(key)] { item->SetRightClickHint(EraJS::read(key)); });
    }

    void RefreshLanguage()
    {
        for (const auto &update : languageUpdates)
            update();
    }

    H3DlgPcx16 *CreateOwnTitle(int x, int &y, LPCSTR key, H3Vector<H3DlgItem *> &items)
    {
        H3DlgText *text = nullptr;
        auto title = CreateTitle(x, y, key, items, &text);
        BindText(text, key);
        return title;
    }

  public:
    static H3DlgPcx16 *CreateTitle(int x, int &y, LPCSTR displayedText, H3Vector<H3DlgItem *> &itemsVec,
                                   H3DlgText **createdText = nullptr) noexcept
    {
        auto titleItem = H3DlgText::Create(x, y, WIDTH, TITLE_HEIGHT, EraJS::read(displayedText), NH3Dlg::Text::MEDIUM,
                                           eTextColor::HIGHLIGHT, -1);

        constexpr int pcxHeight = TITLE_HEIGHT - 2;
        H3LoadedPcx16 *titleBackPcx16 = H3LoadedPcx16::Create(WIDTH, pcxHeight);
        H3PcxLoader pcxBack(NH3Dlg::Assets::DIBOXBACK);

        pcxBack->DrawToPcx16(titleBackPcx16, 0, 0, 1);
        H3DlgPcx16 *titleBack = H3DlgPcx16::Create(x, y + 1, nullptr);
        titleBack->SetWidth(WIDTH);
        titleBack->SetHeight(pcxHeight);
        const auto color = H3RGB888(0x7A, 0x65, 0x48);

        titleBackPcx16->DarkenArea(0, 0, WIDTH, pcxHeight, 25);

        titleBack->SetPcx(titleBackPcx16);
        itemsVec += titleBack;
        itemsVec += CreateThickFrameOverItem(titleBack);
        itemsVec += titleItem;
        if (createdText)
            *createdText = titleItem;

        y += TITLE_Y_OFFSET; // +6;

        return titleBack;
    }
};

struct CheckBoxSetting : public ISetting
{
    static constexpr int CHECKBOX_WIDTH = 32;
    static constexpr int CHECKBOX_HEIGHT = 24;
    H3DlgDef *checkBoxItem{};

  public:
    CheckBoxSetting(const SettingsInfo &info)
        : ISetting(info.position, {info.valuePtr, 0, 0, info.isBlocked, info.configEntry})
    {
        firstClickableItemId = info.firstItemId;
        lastClickableItemId = info.firstItemId;
        ClampValue();
    }
    virtual ~CheckBoxSetting() {};

  public:
    void RefreshValue() noexcept override
    {
        SetCheckBoxValue(checkBoxItem, value.current);
    }
    virtual void ClampValue() noexcept override
    {
        value.current = Clamp(0, value.current, 1);
    }
    virtual void SetVisible(const BOOL visible) noexcept override
    {
        if (!visible)
            return;
        checkBoxItem->SetFrame(value.current);
        if (!value.isBlocked)
            return;
        checkBoxItem->SendCommand(5, 4096);
        checkBoxItem->SendCommand(6, 2);
    }
    virtual BOOL ProcessMessage(H3Msg &msg) noexcept override
    {
        if (!value.isBlocked && msg.IsLeftDown() && msg.itemId == firstClickableItemId)
        {
            const int newValue = value.current ^= 1; // value.current;
            ClampValue();
            // *value.valuePtr = newValue;
            SetCheckBoxValue(checkBoxItem, newValue);
            TriggerChange();
            P_SoundManager->ClickSound();

            return TRUE;
        }
        return FALSE;
    }

  public:
    static void SetCheckBoxValue(H3DlgDef *checkBox, const BOOL newValue) noexcept
    {
        checkBox->SetFrame(newValue);
        checkBox->Draw();
        checkBox->Refresh();
        // TriggerChange();
    }
    static CheckBoxSetting *Create(const SettingsInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept;
};

struct RadioBoxSetting : public ISetting
{
    static constexpr int CHECKBOX_WIDTH = 32;
    static constexpr int CHECKBOX_HEIGHT = 24;
    static constexpr LPCSTR RADIOBOX_DEF = "SYSOPRAD.def";
    BOOL requiresSelection = FALSE;

    H3Vector<H3DlgDef *> checkBoxes;
    H3Vector<H3DlgText *> checkBoxTexts;

  public:
    RadioBoxSetting(const RadioButtonInfo &info)
        : ISetting(info.position, {info.valuePtr, 0, 0, 0, info.configEntry}), requiresSelection(info.requiresSelection)
    {
        firstClickableItemId = info.firstItemId;
        lastClickableItemId = info.firstItemId + info.size - 1;
    }
    virtual ~RadioBoxSetting() {};

  public:
    void RefreshValue() noexcept override
    {
        for (UINT i = 0; i < checkBoxes.Size(); ++i)
            CheckBoxSetting::SetCheckBoxValue(checkBoxes[i], static_cast<int>(i) == value.current - !requiresSelection);
    }
    virtual void ClampValue() noexcept override
    {
        value.current = Clamp(0, value.current, checkBoxes.Size() - requiresSelection);
    }
    virtual void SetVisible(const BOOL visible) noexcept override
    {
        if (!visible)
            return;
        for (UINT i = 0; i < checkBoxes.Size(); ++i)
        {
            auto checkBox = checkBoxes[i];
            checkBox->SetFrame(static_cast<int>(i) == value.current - !requiresSelection);
            if (value.isBlocked)
            {
                checkBox->SendCommand(5, 4096);
                checkBox->SendCommand(6, 2);
            }
        }
    }

    virtual BOOL ProcessMessage(H3Msg &msg) noexcept override
    {

        if (!value.isBlocked && msg.IsLeftDown() && msg.itemId >= firstClickableItemId &&
            msg.itemId <= lastClickableItemId)
        {
            const int valueIndex = msg.itemId - firstClickableItemId;

            if (valueIndex == value.current - !requiresSelection)
            {
                if (!requiresSelection)
                {
                    CheckBoxSetting::SetCheckBoxValue(checkBoxes[valueIndex], FALSE);
                    value.current = 0;
                    TriggerChange();
                    P_SoundManager->ClickSound();
                }
                return TRUE;
            }

            value.current = valueIndex + !requiresSelection; // value.current;

            ClampValue();
            const auto size = checkBoxes.Size();

            for (size_t i = 0; i < size; i++)
            {
                CheckBoxSetting::SetCheckBoxValue(checkBoxes[i], i == valueIndex);
            }
            TriggerChange();
            P_SoundManager->ClickSound();

            return TRUE;
        }
        return FALSE;
    }

  public:
    static RadioBoxSetting *Create(const RadioButtonInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept;
};

struct CaptionButtonSetting : public ISetting
{
    static constexpr LPCSTR SINGLE_BUTTON = "GSPsys0.def";
    H3DlgCaptionButton *captionButton{};

    CaptionButtonSetting(const SettingsInfo &info) : ISetting(info.position, {})
    {
        this->firstClickableItemId = info.firstItemId;
        this->lastClickableItemId = info.firstItemId;
    }
    virtual ~CaptionButtonSetting() {};

  public:
    static std::string FormatCaption(LPCSTR text)
    {
        std::string caption = text ? text : "";
        if (caption.empty() || (caption.front() == '{' && caption.back() == '}'))
            return caption;
        return "{" + caption + "}";
    }
    void SetCaption(LPCSTR text)
    {
        captionButton->SetText(FormatCaption(text).c_str());
    }

    virtual BOOL ProcessMessage(H3Msg &msg) noexcept override
    {
        if (msg.IsLeftClick() && msg.itemId == firstClickableItemId)
        {
            TriggerChange();
            return TRUE;
        }
        return FALSE;
    }

  public:
    static CaptionButtonSetting *Create(const SettingsInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept;
};

struct SwitchPanel : public ISetting
{
    static constexpr int HEIGHT = 50;

    H3Vector<H3DlgDefButton *> switchButtons;
    int valueOffset = 0;

  public:
    SwitchPanel(const SwitchPanelInfo &info)
        : ISetting(info.position, {info.valuePtr, 0, 0, 0}), valueOffset(info.valuesOffset)
    {
        firstClickableItemId = info.firstItemId;
        lastClickableItemId = info.firstItemId + info.defsNum - 1;
    }
    virtual ~SwitchPanel() {};

  public:
    void RefreshValue() noexcept override
    {
        SetVisible(TRUE);
        for (auto *button : switchButtons)
        {
            button->Draw();
            button->Refresh();
        }
    }
    virtual void ClampValue() noexcept override
    {
        if (const auto size = switchButtons.Size())
        {
            value.current = Clamp(valueOffset, value.current, valueOffset + size - 1);
        }
    }
    virtual void SetVisible(const BOOL visible) noexcept override
    {
        if (!visible)
            return;
        const auto size = switchButtons.Size();
        for (size_t i = 0; i < size; i++)
        {
            switchButtons[i]->SendCommand(6, 4096);
        }
        switchButtons[value.current - valueOffset]->SendCommand(5, 4096);
    }
    virtual BOOL ProcessMessage(H3Msg &msg) noexcept override
    {
        if (!value.isBlocked && msg.IsLeftClick() && msg.itemId >= firstClickableItemId &&
            msg.itemId <= lastClickableItemId)
        {
            const int buttonIndex = msg.itemId - firstClickableItemId;
            if (value.current - valueOffset == buttonIndex)
            {
                return TRUE;
            }

            auto &oldButton = switchButtons[value.current - valueOffset];
            oldButton->SendCommand(6, 4096);
            oldButton->Draw();
            oldButton->Refresh();
            value.current = buttonIndex + valueOffset;
            TriggerChange();
            auto &newButton = switchButtons[buttonIndex];
            newButton->SendCommand(5, 4096);
            newButton->Draw();
            newButton->Refresh();

            return TRUE;
        }
        return 0;
    }

  public:
    static SwitchPanel *Create(const SwitchPanelInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept;
};
struct Switch10XPanel : public ISetting
{
    static constexpr int BUTTONS_COUNT = 10;
    static constexpr int HEIGHT = 60;
    static constexpr LPCSTR bgPcxPath = "GSP10pnl.pcx";
    H3DlgPcx *backgroundPcx{};
    H3DlgDef *switchButtons[BUTTONS_COUNT]{};

  public:
    Switch10XPanel(const SettingsInfo &info)
        : ISetting(info.position, {info.valuePtr, 0, 0, info.isBlocked, info.configEntry})
    {
        firstClickableItemId = info.firstItemId;
        lastClickableItemId = info.firstItemId + BUTTONS_COUNT - 1;
        ClampValue();
    };
    virtual ~Switch10XPanel() {};

  public:
    void RefreshValue() noexcept override
    {
        SetVisible(TRUE);
        backgroundPcx->Draw();
        for (auto *button : switchButtons)
            button->Draw();
        backgroundPcx->Refresh();
    }
    virtual void ClampValue() noexcept override
    {
        value.current = Clamp(0, value.current, BUTTONS_COUNT - 1);
    }
    virtual void SetVisible(const BOOL visible) noexcept override
    {
        if (!visible)
            return;

        for (size_t i = 0; i < BUTTONS_COUNT; i++)
        {
            switchButtons[i]->SendCommand(6, 4);
        }
        switchButtons[value.current]->SendCommand(5, 4);
    }
    virtual BOOL ProcessMessage(H3Msg &msg) noexcept override
    {
        if (!value.isBlocked && msg.IsLeftDown() && msg.itemId >= firstClickableItemId &&
            msg.itemId <= lastClickableItemId)
        {
            const int buttonIndex = msg.itemId - firstClickableItemId;
            if (value.current == buttonIndex)
            {
                return TRUE;
            }
            switchButtons[value.current]->SendCommand(6, 4);

            ClampValue();
            value.current = buttonIndex;

            backgroundPcx->Draw();
            backgroundPcx->Refresh();
            switchButtons[value.current]->SendCommand(5, 4);
            switchButtons[value.current]->Draw();
            switchButtons[value.current]->Refresh();
            TriggerChange();
            P_SoundManager->ClickSound();
            return TRUE;
        }
        return FALSE;
    }

  public:
    static Switch10XPanel *Create(const SettingsInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept;
};
