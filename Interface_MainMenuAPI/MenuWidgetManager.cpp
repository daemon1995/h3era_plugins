#include "MenuWidgetManager.h"
BOOL MenuWidgetManager::initialized = false;
MenuWidgetManager &MenuWidgetManager::Get()
{
    static MenuWidgetManager instance;
    return instance;
}
BOOL MenuWidgetManager::IsVisible() const noexcept
{
    return isVisible;
}

void MenuWidgetManager::SetVisible(const BOOL visible, const BOOL forceRedraw)
{
    if (!framedBackground)
        return;
    if (visible != this->isVisible)
    {
        this->isVisible = visible;
        if (visible && !placedOutside && insideBackupScreenPcx)
        {
            const int _x = framedBackground->GetAbsoluteX();
            const int _y = framedBackground->GetAbsoluteY();
            insideBackupScreenPcx->CopyRegion(P_WindowManager->GetDrawBuffer(), _x, _y);
        }

        framedBackground->SetPcx(visible         ? framedBackgroundPcx
                                 : placedOutside ? outsideBackupScreenPcx
                                                 : insideBackupScreenPcx);
        if (visible)
            framedBackground->Show();
        if (visible && forceRedraw)
        {
            framedBackground->Draw();
            framedBackground->Refresh();
        }
        // Era::red
        for (size_t i = 0; i < createdWidgets.size(); i++)
        {
            auto *widget = createdWidgets[i];
            if (auto it = widget->uiElement)
            {
                const int itemId = it->GetID();
                if (itemId >= topWidgetId && itemId <= bottomWidgetId)
                {
                    visible ? it->ShowActivate(), it->Draw(), it->Refresh() : it->HideDeactivate();
                }
            }
        }

        if (auto *it = scrollbar)
        {
            visible ? it->ShowActivate(), it->Draw(), it->Refresh() : it->HideDeactivate();
        }

        for (auto &it : arrows)
            if (it)
                visible ? it->ShowActivate(), it->Draw(), it->Refresh() : it->HideDeactivate();

        if (!visible)
        {
            framedBackground->Draw();
            framedBackground->Refresh();
            framedBackground->HideDeactivate();
        }
    }
}

void MenuWidgetManager::RedrawWidgets(const INT32 firstWidgetIndex, H3BaseDlg *dlg) noexcept
{
    if (firstWidgetIndex >= 0 && firstWidgetIndex != topWidgetId - START_WIDGET_ID &&
        firstWidgetIndex + displayedWidgetsCount <= createdWidgets.size())
    {
        topWidgetId = firstWidgetIndex + START_WIDGET_ID;
        bottomWidgetId = topWidgetId + displayedWidgetsCount - 1;
        if (scrollbar)
        {
            scrollbar->Draw();
            scrollbar->Refresh();
        }

        // int drawnWidgetsCount = 0;
        for (size_t i = 0; i < createdWidgets.size(); i++)
        {
            auto *widget = createdWidgets[i];
            if (auto it = widget->uiElement)
            {
                const int itemId = it->GetID();
                if (itemId >= topWidgetId && itemId <= bottomWidgetId)
                {

                    it->SetX(widgetStartX);
                    it->SetY(widgetStartY + (i - firstWidgetIndex) * (widgetHeight + widgetSpacing));

                    it->ShowActivate();
                    it->Draw();
                    it->Refresh();
                }
                else
                {
                    it->HideDeactivate();
                }
            }
        }
    }
}

VOID __fastcall MenuWidgetManager::DlgScroll_Proc(INT32 tickId, H3BaseDlg *dlg)
{
    Get().RedrawWidgets(tickId, dlg);
}

void MenuWidgetManager::CreateWidgets(H3BaseDlg *dlg, const mainmenu::eMenuFlags menuList)
{

    const size_t registeredWidgetsCount = registeredWidgets.size();
    // no widgets registered for this menu type

    if (registeredWidgetsCount == 0)
        return;

    // createdWidgets.reserve(registeredWidgetsCount);
    menuType = menuList;

    std::vector<LocalMenuWidgetInfo *> topWidgets, bottomWidgets, middleWidgets;

    for (auto &widget : registeredWidgets)
    {
        const int widgetFlags = widget.menuList;
        if (widgetFlags & menuList)
        {
            if (widgetFlags & mainmenu::ON_TOP)
                topWidgets.push_back(&widget);
            else if (widgetFlags & mainmenu::AT_BOTTOM)
                bottomWidgets.push_back(&widget);
            else
                middleWidgets.push_back(&widget);
        }
    }

    createdWidgets.clear();
    createdWidgets.reserve(topWidgets.size() + middleWidgets.size() + bottomWidgets.size());
    createdWidgets.insert(createdWidgets.end(), topWidgets.begin(), topWidgets.end());
    createdWidgets.insert(createdWidgets.end(), middleWidgets.begin(), middleWidgets.end());
    createdWidgets.insert(createdWidgets.end(), bottomWidgets.begin(), bottomWidgets.end());

    if (createdWidgets.empty())
        return;

    createdWidgets.shrink_to_fit();
    size_t currentMenuTypeWidgets = createdWidgets.size();

    auto fnt = P_MediumFont->Get();
    LPCSTR fontName = fnt->GetName(); // h3::NH3Dlg::Text::MEDIUM;

    // H3FontLoader fnt(fontName);
    // put the "main_menu_api_widget" at the top of the list
    constexpr int assetWidth = 174;
    BOOL isBigAsset = false;
    int hideWidgetInd = -1;
    for (size_t i = 0; i < currentMenuTypeWidgets; i++)
    {
        const auto &displayedName = createdWidgets[i]->name;
        if (displayedName == BaseGameWidgets::WIDGET_NAME_HIDE)
            hideWidgetInd = i;

        if (!isBigAsset && fnt->GetLinesCountInText(createdWidgets[i]->text.c_str(), assetWidth) > 1)
            isBigAsset = true;
    }
    // if we have a hide widget, put it at the top of the list
    if (hideWidgetInd >= 0)
    {
        // if there is only one widget, we return
        if (currentMenuTypeWidgets < 2)
        {
            createdWidgets.clear();
            return;
        }

        std::swap(createdWidgets[hideWidgetInd], createdWidgets[0]);
    }

    auto *screen = P_WindowManager->GetDrawBuffer();
    const int gameWidth = screen->width;
    const int gameHeight = screen->height;
    constexpr int minimalGreyHeight = 608;
    constexpr int frameWidth = 4;
    constexpr int scrollbarOffset = 0;
    constexpr int scrollbarWidth = 16;
    constexpr int arrowHeight = 16;

    LPCSTR backgroundName = NH3Dlg::Assets::DIBOXBACK;

    // panelStyle.bigAssets = isBigAsset;

    // select background and button def names
    int dlgStyle = 0;
    if (gameHeight >= minimalGreyHeight)
    {
        backgroundName = "DlgGreyBk.pcx";
        dlgStyle = 2;
    }

    LPCSTR assetName = isBigAsset ? assets::BIG_BUTTON_FORMAT : assets::SMALL_BUTTON_FORMAT;
    libc::sprintf(h3_TextBuffer, assetName, dlgStyle);

    H3String assetNameStr = h3_TextBuffer;
    assetName = assetNameStr.String();

    H3DefLoader def(assetName);
    widgetWidth = def->widthDEF;
    widgetHeight = def->heightDEF;
    const auto backgroundLayout = mainmenu::background::GetLayout(dlg, mainmenu::background::Enabled());
    mainmenu::background::Layout layout;
    int panelWidth, backgroundWidth, backgroundHeight, backgroundX, backgroundY;
    int frameOffset, panelX, outsideSpace;
    const auto placePanel = [&]() {
        panelWidth = widgetWidth + frameWidth * 2;
        layout = mainmenu::background::GetPictureLayout(dlg, panelWidth,
                                                        widgetHeight + frameWidth * 2 + arrowHeight * 2);
        backgroundWidth = layout.width;
        backgroundHeight = layout.height;
        backgroundX = layout.x;
        backgroundY = layout.y;
        const int backgroundRight = backgroundX + backgroundWidth;
        // Custom frames exist only when enabled. The native HD menu keeps its
        // own frame when there is enough room outside the dialog.
        frameOffset = layout.custom ? (layout.frame ? frameWidth : 0)
            : (backgroundX >= frameWidth && backgroundY >= frameWidth &&
               backgroundRight + frameWidth <= gameWidth &&
               backgroundY + backgroundHeight + frameWidth <= gameHeight ? frameWidth : 0);
        const int windowBorder = backgroundLayout.frame ? frameWidth : 0;
        panelX = backgroundRight + frameOffset;
        outsideSpace = gameWidth - windowBorder - panelX;
        placedOutside = outsideSpace >= panelWidth;
        if (!placedOutside)
        {
            panelX = backgroundX;
            outsideSpace = std::min(backgroundWidth, gameWidth - windowBorder - panelX);
            if (layout.custom)
            {
                // A panel over the picture may use the free area after native
                // controls. Inspect the linked list, including non-H3API items.
                int controlsRight = 0;
                auto &items = dlg->GetList();
                auto *item = items.Count() ? items[0] : nullptr;
                if (item)
                    while (item->GetNextItem()) item = item->GetNextItem();
                for (; item; item = item->GetPreviousItem())
                {
                    const auto vtable = *reinterpret_cast<const h3::ADDRESS *>(item);
                    // The campaign selector uses custom buttons, unlike
                    // the main/new/load menus' ordinary DEF buttons.
                    if (vtable == H3DlgDefButton::VTABLE || vtable == H3DlgCustomButton::VTABLE)
                        controlsRight = std::max(controlsRight, item->GetAbsoluteX() + item->GetWidth());
                }
                if (controlsRight && backgroundRight - controlsRight >= panelWidth)
                {
                    panelX = backgroundRight - panelWidth;
                    outsideSpace = panelWidth;
                }
            }
        }

    };
    placePanel();
    // Our renderer fills everything outside the picture with DlgGreyBk,
    // even at a 600-pixel window height. Match buttons to that backing.
    if (dlgStyle != 2 && backgroundLayout.custom &&
        (panelX >= backgroundLayout.x + backgroundLayout.width ||
         panelX + panelWidth <= backgroundLayout.x))
    {
        dlgStyle = 2;
        backgroundName = "DlgGreyBk.pcx";
        libc::sprintf(h3_TextBuffer, isBigAsset ? assets::BIG_BUTTON_FORMAT : assets::SMALL_BUTTON_FORMAT, dlgStyle);
        assetNameStr = h3_TextBuffer;
        assetName = assetNameStr.String();
        def.Set(H3LoadedDef::Load(assetName));
        widgetWidth = def->widthDEF;
        widgetHeight = def->heightDEF;
        // Recalculate with the selected resource's actual dimensions.
        placePanel();
    }

    if (placedOutside && hideWidgetInd >= 0)
    {
        memmove(&createdWidgets[0], &createdWidgets[1], (currentMenuTypeWidgets - 1) * sizeof(LocalMenuWidgetInfo *));
        currentMenuTypeWidgets -= 1; // Remove the hide widget from the list
        createdWidgets.pop_back();
    }

    frameStartX = panelX - dlg->GetX();
    frameStartY = backgroundY - dlg->GetY() - (placedOutside ? frameOffset : 0);

    const int availableHeight = backgroundHeight + (placedOutside ? frameOffset * 2 : 0) - frameWidth * 2;

    enum ScrollType
    {
        SLIDER,
        ARROWS
    };
    const ScrollType scrollType = outsideSpace < panelWidth + scrollbarWidth ? ARROWS : SLIDER;

    BOOL createScrollbar = false;
    INT widgetsToDraw = currentMenuTypeWidgets;
    INT additionalHeight = 0;
    INT additionalWidth = 0;

    const BOOL widgetsFit =
        availableHeight >= widgetHeight * currentMenuTypeWidgets + widgetSpacing * (currentMenuTypeWidgets - 1);

    if (!widgetsFit)
    {
        createScrollbar = true;
        const int heightPerWidget = widgetHeight + widgetSpacing;

        widgetsToDraw = (availableHeight + widgetSpacing) / heightPerWidget;
        if (scrollType == ScrollType::ARROWS)
        {
            const int arrowsHeight = arrowHeight << 1;

            widgetsToDraw = (availableHeight + widgetSpacing - arrowsHeight) / heightPerWidget;
            additionalHeight += arrowsHeight; // Add height for arrows
        }
        else
        {
            additionalWidth = scrollbarWidth + scrollbarOffset; // Add width for scrollbar
        }
    }

    if (widgetsToDraw < 1)
        return;

    const int backgroundAreaHeight =
        widgetHeight * widgetsToDraw + widgetSpacing * (widgetsToDraw - 1) + (frameWidth << 1) + additionalHeight;
    const int backgroundAreaWidth = widgetWidth + additionalWidth + (frameWidth << 1);

    framedBackgroundPcx = H3LoadedPcx16::Create(backgroundAreaWidth, backgroundAreaHeight);

    framedBackground =
        H3DlgPcx16::Create(frameStartX, frameStartY, backgroundAreaWidth, backgroundAreaHeight, 0, nullptr);

    framedBackground->HideDeactivate();
    dlg->AddItem(framedBackground);
    mainmenu::video::SetPanelBackground(dlg, framedBackground);

    framedBackgroundPcx->BackgroundRegion(0, 0, backgroundAreaWidth, backgroundAreaHeight, backgroundName);

    // framedBackgroundPcx->CopyRegion(P_WindowManager->GetDrawBuffer(), framedBackground->GetAbsoluteX(),
    //                                 framedBackground->GetAbsoluteY());
    if (mainmenu::config::Enabled("era.main_menu.widgets.frame.enabled", true))
        framedBackgroundPcx->SimpleFrameRegion(0, 0, backgroundAreaWidth, backgroundAreaHeight);

    framedBackground->SetPcx(framedBackgroundPcx);

    if (placedOutside)
    {
        if (outsideBackupScreenPcx == nullptr)
        {
            outsideBackupScreenPcx = H3LoadedPcx16::Create(backgroundAreaWidth, backgroundAreaHeight);
        }
    }
    else
    {
        insideBackupScreenPcx = H3LoadedPcx16::Create(backgroundAreaWidth, backgroundAreaHeight);
    }
    // HD installs its cached frame during vShow, after this constructor.
    // Capture on the first full redraw, before any panel items are drawn.
    backupDialog = dlg;
    dialogOriginX = dlg->GetX();
    dialogOriginY = dlg->GetY();
    pictureAnchored = layout.custom;
    backupPending = true;

    framedBackground->Show();
    isVisible = true;

    int yArrowOffset = 0;
    widgetStartX = frameStartX + frameWidth;

    if (createScrollbar)
    {
        const int arrowStartY = frameStartY + frameWidth;

        if (scrollType == ARROWS)
        {
            yArrowOffset = arrowHeight; // Offset for arrows
            arrows[0] = dlg->CreateButton(widgetStartX, arrowStartY, widgetWidth, arrowHeight, ARROWS_ITEM_IDS[0],
                                          assets::ARROW_UP, 0, 1);
            arrows[1] = dlg->CreateButton(widgetStartX, frameStartY + backgroundAreaHeight - arrowHeight - frameWidth,
                                          widgetWidth, arrowHeight, ARROWS_ITEM_IDS[1], assets::ARROW_DOWN, 0, 1);
        }
        else
        {
            const int ticksCount = createdWidgets.size() - widgetsToDraw + 1;
            scrollbar = dlg->CreateScrollbar(widgetStartX + widgetWidth + scrollbarOffset, arrowStartY, scrollbarWidth,
                                             backgroundAreaHeight - (frameWidth << 1), SCROLLBAR_ITEM_ID, ticksCount,
                                             DlgScroll_Proc, true);
        }
    }

    widgetStartY = yArrowOffset + frameStartY + frameWidth; // Adjust widget start Y position
    // Создаем кнопки для каждого виджета
    int currentId = START_WIDGET_ID;
    topWidgetId = currentId;

    // create displayed widgets
    for (size_t i = 0; i < widgetsToDraw; i++)
    {
        auto *widget = createdWidgets[i];
        widget->id = currentId++; // Assign and increment ID

        widget->uiElement = dlg->CreateCaptionButton(widgetStartX, widgetStartY + i * (widgetHeight + widgetSpacing),
                                                     widgetWidth, widgetHeight, widget->id, assetName,
                                                     widget->text.c_str(), fontName, 0, 0, 0, 0, eTextColor::REGULAR);
        widget->uiElement->SetClickFrame(1);
    }

    // assign hotkeys to first 10 (MAX_WIDGETS_WITH_HOTKEYS) widgets if no scrollbar
    if (createScrollbar == false)
    {
        size_t maxHotkeyWidgetIndex =
            widgetsToDraw < MAX_WIDGETS_WITH_HOTKEYS ? widgetsToDraw : MAX_WIDGETS_WITH_HOTKEYS;
        for (size_t i = 0; i < maxHotkeyWidgetIndex; i++)
        {
            createdWidgets[i]->uiElement->AddHotkey(eVKey::H3VK_1 + i);
        }
    }
    bottomWidgetId = currentId - 1; // Last widget ID
    // create hidden widgets
    for (size_t i = widgetsToDraw; i < currentMenuTypeWidgets; i++)
    {
        auto *widget = createdWidgets[i];
        widget->id = currentId++; // Assign and increment ID

        widget->uiElement = dlg->CreateCaptionButton(0, 0, widgetWidth, widgetHeight, widget->id, assetName,
                                                     widget->text.c_str(), fontName, 0, 0, 0, 0, eTextColor::REGULAR);
        widget->uiElement->SetClickFrame(1);
        widget->uiElement->HideDeactivate();
    }
    displayedWidgetsCount = widgetsToDraw;
}
void MenuWidgetManager::CaptureBackground(H3BaseDlg *dlg)
{
    if (!backupPending || backupDialog != dlg || !framedBackground)
        return;
    // HD can finish centering the native dialog during Show. Keep the
    // panel's absolute picture anchor, including negative dialog offsets.
    const int dx = pictureAnchored ? dialogOriginX - dlg->GetX() : 0;
    const int dy = pictureAnchored ? dialogOriginY - dlg->GetY() : 0;
    if (dx || dy)
    {
        const auto move = [dx, dy](H3DlgItem *item) {
            if (item)
            {
                item->SetX(item->GetX() + dx);
                item->SetY(item->GetY() + dy);
            }
        };
        move(framedBackground);
        move(scrollbar);
        for (auto *arrow : arrows)
            move(arrow);
        for (auto *widget : createdWidgets)
            move(widget->uiElement);
        frameStartX += dx;
        frameStartY += dy;
        widgetStartX += dx;
        widgetStartY += dy;
        dialogOriginX = dlg->GetX();
        dialogOriginY = dlg->GetY();
    }
    auto *backup = placedOutside ? outsideBackupScreenPcx : insideBackupScreenPcx;
    if (!backup)
        return;
    backup->CopyRegion(P_WindowManager->GetDrawBuffer(), framedBackground->GetAbsoluteX(),
                       framedBackground->GetAbsoluteY());
    backupPending = false;
}

void MenuWidgetManager::DestroyWidgets(H3BaseDlg *dlg, const BOOL forceRedraw)
{
    mainmenu::video::SetPanelBackground(dlg, nullptr);

    if (framedBackground)
    {

        if (isVisible && !backupPending)
        {
            if (!placedOutside && insideBackupScreenPcx)
            {
                framedBackground->SetPcx(insideBackupScreenPcx);
                framedBackground->Draw();
                // framedBackground->Refresh();
            }
            else if (outsideBackupScreenPcx)
            {
                framedBackground->SetWidth(outsideBackupScreenPcx->width);
                framedBackground->SetHeight(outsideBackupScreenPcx->height);
                framedBackground->SetPcx(outsideBackupScreenPcx);

                framedBackground->Draw();
                if (forceRedraw)
                    framedBackground->Refresh();
            }
        }

        framedBackground->SetPcx(nullptr);
        framedBackground = nullptr;
    }

    if (insideBackupScreenPcx)
    {
        insideBackupScreenPcx->Destroy();
        insideBackupScreenPcx = nullptr;
    }

    if (outsideBackupScreenPcx)
    {
        outsideBackupScreenPcx->Destroy();
        outsideBackupScreenPcx = nullptr;
    }

    if (framedBackgroundPcx)
    {
        framedBackgroundPcx->Destroy();
        framedBackgroundPcx = nullptr;
    }

    for (auto &wg : registeredWidgets)
    {
        wg.uiElement = nullptr; // Clear UI elements
        wg.id = 0;
    }

    topWidgetId = 0;
    bottomWidgetId = 0;
    displayedWidgetsCount = 0;
    widgetStartX = 0;
    widgetStartY = 0;
    frameStartX = 0;
    frameStartY = 0;
    isVisible = false;
    placedOutside = false;
    backupDialog = nullptr;
    backupPending = false;
    scrollbar = nullptr;
    memset(arrows, 0, sizeof(arrows));
    menuType = mainmenu::eMenuFlags::MAIN;
    createdWidgets.clear();
}

void MenuWidgetManager::HandleEvent(H3Msg *msg)
{
    if (createdWidgets.empty() || !isVisible)
        return;
    if (msg->itemId >= topWidgetId && msg->itemId <= bottomWidgetId)
    {
        const int widgetInd = msg->itemId - START_WIDGET_ID;
        const LocalMenuWidgetInfo *widget = createdWidgets[widgetInd];

        if (widget && widget->uiElement && widget->customProc && widget->id == msg->itemId &&
            (msg->IsLeftClick() || msg->IsRightClick()))
        {
            // test thingy to hide the menu while processing the event
            // const bool needToHide = false;
            // if (needToHide)
            //{
            //    this->SetVisible(false);
            //}
            const bool result = widget->customProc(msg);
            // if (needToHide)
            //     this->SetVisible(true, true);
            if (result)
                return;
        }
    }
    else if (msg->IsLeftClick())
    {

        if (arrows[0] && msg->itemId == arrows[0]->GetID())
        {
            const int previousId = topWidgetId - START_WIDGET_ID - 1;
            RedrawWidgets(previousId, msg->GetDlg());
        }
        else if (arrows[1] && msg->itemId == arrows[1]->GetID())
        {
            const int nextId = topWidgetId - START_WIDGET_ID + 1;
            RedrawWidgets(nextId, msg->GetDlg());
        }
    }
}

INT MenuWidgetManager::RegisteredNumber() const noexcept
{
    return registeredWidgets.size();
}

BOOL MenuWidgetManager::RegisterWidget(const mainmenu::MenuWidgetInfo &info)
{
    std::string name = info.name;
    if (name.empty())
    {
        std::string errorMsg = "Widget with name is empty!";
        MessageBoxA(NULL, errorMsg.c_str(), "Widget Registration Error", MB_OK | MB_ICONERROR);
        return FALSE;
    }
    if (widgetIndexes.find(name) != widgetIndexes.end())
    {
        std::string errorMsg = "Widget with name '" + name + "' is already registered!";
        MessageBoxA(NULL, errorMsg.c_str(), "Widget Registration Error", MB_OK | MB_ICONERROR);
        return FALSE;
    }

    const int lastId = registeredWidgets.size();

    widgetIndexes[name] = lastId;
    registeredWidgets.emplace_back(LocalMenuWidgetInfo{info});
    return TRUE;
}

H3DlgCaptionButton *MenuWidgetManager::GetWidgetByName(LPCSTR name) const
{
    const auto it = widgetIndexes.find(name);
    if (it != widgetIndexes.end())
        return registeredWidgets[it->second].uiElement;
    return nullptr;
}

bool MenuWidgetManager::HasWidget(const std::string &name) const
{
    return widgetIndexes.find(name) != widgetIndexes.end();
}
int MenuWidgetManager::GetWidgetId(const std::string &name) const
{
    const auto it = widgetIndexes.find(name);
    if (it != widgetIndexes.end())
        return registeredWidgets[it->second].id;
    return 0;
}

BOOL MenuWidgetManager::SetWidgetText(const std::string &name, LPCSTR text)
{
    const auto it = widgetIndexes.find(name);
    if (it != widgetIndexes.end())
    {
        auto &wgt = registeredWidgets[it->second];
        if (wgt.text != text)
        {
            wgt.text = text;
            if (auto it = wgt.uiElement)
            {
                it->SetText(text);
                if (isVisible)
                {
                    it->Draw();
                    it->Refresh();
                }
            }

            return true;
        }
    }

    return false;
}

DllExport BOOL __stdcall MainMenu_RegisterWidget(const mainmenu::MenuWidgetInfo &info)
{
    if (!info.name)
        return false;
    return MenuWidgetManager::Get().RegisterWidget(info);
}

DllExport H3DlgCaptionButton *__stdcall MainMenu_GetDialogButton(const char *name)
{
    if (!name)
        return nullptr;
    return MenuWidgetManager::Get().GetWidgetByName(name);
}

DllExport int __stdcall MainMenu_GetDialogButtonId(const char *name)
{
    if (!name)
        return 0;
    return MenuWidgetManager::Get().GetWidgetId(name);
}

DllExport BOOL __stdcall MainMenu_SetDialogButtonText(const char *name, const char *text)
{
    if (!name || !text)
        return 0;
    return MenuWidgetManager::Get().SetWidgetText(name, text);
}

LocalMenuWidgetInfo::LocalMenuWidgetInfo(const mainmenu::MenuWidgetInfo &ext)
    : name(ext.name), text(ext.text), menuList(ext.menuList), customProc(ext.customProc), uiElement(nullptr), id(0)
{
}
