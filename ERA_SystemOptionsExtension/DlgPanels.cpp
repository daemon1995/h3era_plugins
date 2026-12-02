#include "DlgPanels.h"
#include <cstring>

const H3RGB565 frameColor(0x7A, 0x65, 0x48);

H3DlgFrame *CreateThickFrameOverItem(H3DlgItem *item)
{

    H3DlgFrame *frame = H3DlgFrame::Create(item, frameColor, -1, 1);
    frame->DeActivate();
    return frame;
}

CheckBoxSetting *CheckBoxSetting::Create(const SettingsInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept
{

    CheckBoxSetting *setting = new CheckBoxSetting(info);
    if (!setting)
        return setting;

    const int itemX = info.position.x;
    const int itemY = info.position.y;

    const int frameId = setting->value.current;

    auto checkBox = H3DlgDef::Create(itemX + WIDTH - CHECKBOX_WIDTH, itemY, info.firstItemId,
                                     NH3Dlg::Assets::ON_OFF_CHECKBOX, frameId, frameId);
    if (info.rmcHint)
        checkBox->SetRightClickHint(EraJS::read(info.rmcHint));

    if (info.isBlocked)
    {
        checkBox->SendCommand(5, 4096);
        checkBox->SendCommand(6, 2);
    }

    itemsVec += CreateThickFrameOverItem(checkBox);
    itemsVec += checkBox;

    setting->checkBoxItem = checkBox;
    auto text =
        H3DlgText::Create(itemX, itemY, WIDTH - CHECKBOX_WIDTH, CHECKBOX_HEIGHT, EraJS::read(info.displayedName),
                          NH3Dlg::Text::MEDIUM, eTextColor::REGULAR, -1, eTextAlignment::MIDDLE_LEFT);
    itemsVec += text;
    setting->BindText(text, info.displayedName);
    setting->BindHint(checkBox, info.rmcHint);
    return setting;
}

RadioBoxSetting *RadioBoxSetting::Create(const RadioButtonInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept
{
    RadioBoxSetting *setting = new RadioBoxSetting(info);
    if (!setting)
        return setting;
    if (!info.size)
        return setting;

    int itemX = info.position.x;
    int itemY = info.position.y;

    if (auto &text = info.displayedName)
        setting->titleItem = setting->CreateOwnTitle(itemX, itemY, text, itemsVec);

    // Clamp before selecting a frame, even if another plugin supplied an invalid value.
    setting->value.current = Clamp(0, setting->value.current, static_cast<int>(info.size) - !!info.requiresSelection);

    int itemId = info.firstItemId;
    const UINT size = info.size;
    const int selectedBoxId = setting->value.current - (info.requiresSelection ? 0 : 1);
    for (size_t i = 0; i < size; i++)
    {

        const BOOL8 frameId = i == selectedBoxId;

        auto checkBox =
            H3DlgDef::Create(itemX + WIDTH - CHECKBOX_WIDTH, itemY, itemId++, RADIOBOX_DEF, frameId, frameId);

        itemsVec += CreateThickFrameOverItem(checkBox);
        setting->checkBoxes += checkBox;
        auto text =
            H3DlgText::Create(itemX, itemY, WIDTH - CHECKBOX_WIDTH, CHECKBOX_HEIGHT, EraJS::read(info.textPtrs[i]),
                              NH3Dlg::Text::MEDIUM, eTextColor::REGULAR, -1, eTextAlignment::MIDDLE_LEFT);
        setting->checkBoxTexts += text;
        setting->BindText(text, info.textPtrs[i]);
        if (info.rmcHints)
            setting->BindHint(checkBox, info.rmcHints[i]);

        itemsVec += text;
        itemsVec += checkBox;
        itemY += BASE_SETTINGS_Y_OFFSET;
    }

    if (!info.rmcHints)
        return setting;

    for (size_t i = 0; i < size; i++)
        if (auto hint = info.rmcHints[i])
            setting->checkBoxes[i]->SetRightClickHint(EraJS::read(hint));

    return setting;
}

CaptionButtonSetting *CaptionButtonSetting::Create(const SettingsInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept
{

    CaptionButtonSetting *setting = new CaptionButtonSetting(info);
    if (!setting)
        return setting;

    int x = info.position.x;
    int y = info.position.y;

    H3LoadedDef *def = H3LoadedDef::Load(SINGLE_BUTTON);

    x = x + ((WIDTH - def->widthDEF) >> 1);

    const auto caption = CaptionButtonSetting::FormatCaption(EraJS::read(info.displayedName));
    auto bttn = H3DlgCaptionButton::Create(x, y - 1, info.firstItemId, def->GetName(), caption.c_str(),
                                           NH3Dlg::Text::MEDIUM, 0, 0, false, 0, eTextColor::REGULAR);
    bttn->SetClickFrame(1);

    if (info.rmcHint)
        bttn->SetRightClickHint(EraJS::read(info.rmcHint));

    itemsVec += CreateThickFrameOverItem(bttn);
    itemsVec += bttn;
    setting->captionButton = bttn;
    if (info.displayedName && *info.displayedName &&
        (!info.uuid || std::strcmp(info.uuid, "system_select_language")))
        setting->languageUpdates.emplace_back(
            [setting, key = std::string(info.displayedName)] { setting->SetCaption(EraJS::read(key)); });
    setting->BindHint(bttn, info.rmcHint);
    def->Dereference();
    return setting;
}

SwitchPanel *SwitchPanel::Create(const SwitchPanelInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept
{
    SwitchPanel *setting = new SwitchPanel(info);

    if (!setting)
        return setting;

    setting->position = info.position;

    int itemX = info.position.x;
    int itemY = info.position.y;

    if (auto &text = info.displayedName)
        setting->titleItem = setting->CreateOwnTitle(itemX, itemY, text, itemsVec);

    // create text field with name of the setting
    const auto size = info.defsNum;
    if (!size)
        return setting;
    itemY -= BASE_SETTINGS_Y_OFFSET - TITLE_HEIGHT; // -6;
    auto def = H3LoadedDef::Load(info.defNamesPtrs[0]);

    itemsVec += H3DlgFrame::Create(itemX - 1, itemY - 1, WIDTH + 2, def->heightDEF + 3, -1, frameColor);
    itemY += 1;

    const int padding = (WIDTH - size * def->widthDEF) / (size + 1);
    itemX += padding + 1;
    for (size_t i = 0; i < size; i++)
    {
        auto def = H3DlgDefButton::Create(itemX, itemY, info.firstItemId + i, info.defNamesPtrs[i], 0, 1, FALSE, NULL);
        setting->switchButtons += def;
        if (info.rmcHints)
            setting->BindHint(def, info.rmcHints[i]);
        itemsVec += def;
        itemX += def->GetWidth() + padding;
    }
    def->Dereference();

    setting->ClampValue();
    setting->switchButtons[setting->value.current - setting->valueOffset]->SendCommand(5, 4096);

    if (!info.rmcHints)
        return setting;

    for (size_t i = 0; i < size; i++)
        if (auto hint = info.rmcHints[i])
            setting->switchButtons[i]->SetRightClickHint(EraJS::read(hint));

    return setting;
}

Switch10XPanel *Switch10XPanel::Create(const SettingsInfo &info, H3Vector<H3DlgItem *> &itemsVec) noexcept
{
    Switch10XPanel *setting = new Switch10XPanel(info);

    if (!setting)
        return setting;

    int itemX = info.position.x;
    int itemY = info.position.y;

    setting->titleItem = setting->CreateOwnTitle(itemX, itemY, info.displayedName, itemsVec);
    itemY -= BASE_SETTINGS_Y_OFFSET - TITLE_HEIGHT; // -6;

    // create background pcx
    setting->backgroundPcx = H3DlgPcx::Create(itemX, itemY, Switch10XPanel::bgPcxPath);

    itemsVec += CreateThickFrameOverItem(setting->backgroundPcx);
    itemsVec += setting->backgroundPcx;
    itemY += 3;
    itemX += 4;

    for (size_t i = 0; i < BUTTONS_COUNT; i++)
    {
        auto &def = setting->switchButtons[i];
        def = H3DlgDef::Create(itemX, itemY, info.firstItemId + i, NH3Dlg::Assets::SYSLB_DEF, i);

        def->SendCommand(6, 4);
        if (info.rmcHints)
            setting->BindHint(def, info.rmcHints[i]);
        itemsVec += def;
        itemX += 19;
    }
    // display current selection
    setting->switchButtons[setting->value.current]->SendCommand(5, 4);

    if (!info.rmcHints)
        return setting;

    for (size_t i = 0; i < BUTTONS_COUNT; i++)
        if (auto hint = info.rmcHints[i])
            setting->switchButtons[i]->SetRightClickHint(EraJS::read(hint));

    return setting;
}
