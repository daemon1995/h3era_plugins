
#include "LanguageSelectionDlg.h"

#ifdef CREATE_TEXT_JSON_EXPORTS
#include "ExportManager.h"
#include "../headers/EraPluginsAPI/ConfigExportUIAPI.h"
#endif // CREATE_TEXT_JSON_EXPORTS

#pragma comment(linker, "/EXPORT:CallLocaleSelectionDlg=_CallLocaleSelectionDlg@12")
#pragma comment(linker, "/EXPORT:GetDisplayedName=_GetDisplayedName@0")

DllExport Era::int32_bool __stdcall CallLocaleSelectionDlg(const int x, const int y, const int styleIndex);
DllExport LPCSTR __stdcall GetDisplayedName();

constexpr UINT16 FRAME_WIDGET_ID = 2;
constexpr UINT16 FIRST_SELECTION_WIDGET_ID = 3;
constexpr UINT16 LOCALEDLG_BUTTON_ID = 4445;

std::vector<DlgStyle> LanguageSelectionDlg::styles;
namespace
{
bool menuButtonRegistered = false;
}

bool LanguageSelectionDlg::CreateAssets(const BOOL forceRecreate)
{
    if (forceRecreate)
        styles.clear();

    if (styles.empty())
    {
        styles.emplace_back(DlgStyle(200, 23, 7, false, DlgStyle::BROWN_BACK, h3::NH3Dlg::Text::MEDIUM));
        styles.emplace_back(DlgStyle(150, 20, 25, true, DlgStyle::BLUE_BACK, h3::NH3Dlg::Text::MEDIUM));
    }
    return !styles.empty();
}

Era::int32_bool StartDlg(const int x, const int y, const int styleIndex, H3DlgCaptionButton *callerItem)
{
    if (styleIndex < 0 || static_cast<size_t>(styleIndex) >= LanguageSelectionDlg::styles.size())
    {
        H3Messagebox("Invalid style index");
        return false;
    }

    const auto &style = LanguageSelectionDlg::styles[styleIndex];

    LocaleManager localeManager;

    const UINT localesCount = localeManager.GetCount() + (style.createExportButton);

    const UINT16 maxLocalesToDisplay = style.maxRows;
    const bool createSlider = localesCount > maxLocalesToDisplay;
    // if there are locales
    if (const INT32 itemsToDisplay = createSlider ? maxLocalesToDisplay : localesCount)
    {
        // calc width based on the dlg asset width + assumed scroll width
        const UINT16 dlgWidth = style.width + 16 * createSlider;
        const UINT16 dlgHeight = style.height * itemsToDisplay;

        int dlgX = x;
        int dlgY = y;
        if (callerItem)
        {
            const int callerX = callerItem->GetAbsoluteX();
            const int callerY = callerItem->GetAbsoluteY();
            const int callerWidth = callerItem->GetWidth();
            auto *screen = H3WindowManager::Get()->GetDrawBuffer();
            const int maxX = std::max(0, screen->width - dlgWidth);
            const int maxY = std::max(0, screen->height - dlgHeight);

            // Menu API buttons may be outside the native 800x600 dialog.
            // Anchor to the actual button, using screen bounds for clipping.
            dlgX = callerX + callerWidth;
            if (dlgX > maxX)
                dlgX = callerX - dlgWidth;
            dlgX = Clamp(0, dlgX, maxX);
            dlgY = Clamp(0, callerY, maxY);
        }

        const std::string currentLocale = LocaleManager::ReadCurrentLanguage();
        LanguageSelectionDlg langDlg(dlgX, dlgY, dlgWidth, dlgHeight, style, &localeManager, callerItem);
        langDlg.Start();

        const std::string selectedLocale = LocaleManager::ReadCurrentLanguage();
        if (currentLocale != selectedLocale)
        {
            LanguageSelectionDlg::RefreshMenuButton();
            return true;
        }
    }
    else
    {
        H3Messagebox("ERROR:\nNo locales");
    }
    return false;
}
/// function to get last locale from vector
// This function retrieves the last locale from the available locales
// and returns it for further processing or display.
int __fastcall CurrentDlg_HandleLocaleDlgStart(void *_msg)
{
    const auto msg = static_cast<H3Msg *>(_msg);
    if (msg->IsLeftClick())
    {
        const auto callerItem = msg->GetDlg()->GetCaptionButton(msg->itemId);
        const BOOL languageChanged = StartDlg(-1, -1, DlgStyle::BLUE_BACK, callerItem);
        if (languageChanged && H3Messagebox::Choice(EraJS::read("era.locale.dlg.restart")))
        {
            Era::RestartCurrentProcess();
        }
    }
    return true;
}

LanguageSelectionDlg::LanguageSelectionDlg(const int x, const int y, const int width, const int height,
                                           const DlgStyle &style, LocaleManager *handler, H3DlgCaptionButton *caller)
    : H3Dlg(width, height, x, y, false, false), style(style), localeManager(handler)
{

    flags ^= 0x10; // disable dlg shadow
    fontLoader = style.fontName.String();
    rowBackground = H3DlgPcx16Locale::CreateBackgroundPcx(style, caller);

    CreateDlgItems();
    dlgText.Load();
}

void LanguageSelectionDlg::CreateDlgItems()
{
    const UINT widgetWidth = style.width;
    const UINT widgetHeight = style.height;

    const UINT SIZE = localeManager->GetCount();
    const BOOL createExportButton = style.createExportButton;

    const UINT16 MAX_ITEMS_PER_HEIGHT =
        Clamp(createExportButton, style.maxRows, heightDlg / widgetHeight) - createExportButton;

    const int exportButtonHeight = createExportButton ? widgetHeight : 0; // +2 for export button and frame
    const int exportButtonWidth = createExportButton ? widgetWidth : 0;   // +2 for export button and frame
    // if items more than need
    const int overload = SIZE - MAX_ITEMS_PER_HEIGHT;
    if (overload > 0)
    {
        // create Scroll Bar
        constexpr int SCROLLBAR_WIDTH = 16;
        CreateScrollbar(widgetWidth, 0, SCROLLBAR_WIDTH, heightDlg - exportButtonHeight, 1, overload + 1, DlgSroll_Proc,
                        style.isBlueBack);
    }

    if (localesToDraw = SIZE < MAX_ITEMS_PER_HEIGHT ? SIZE : MAX_ITEMS_PER_HEIGHT)
    {
        static_assert(FIRST_SELECTION_WIDGET_ID > 2, "First selection widget ID must be > 2");
        firstLocaleItemId = FIRST_SELECTION_WIDGET_ID;
        lastLocaleItemId = firstLocaleItemId - 1;
        for (size_t i = 0; i < localesToDraw; i++)
        {
            const int y = i * widgetHeight;
            const int itemId = firstLocaleItemId + i;

            auto textPcx = H3DlgPcx16Locale::Create(0, y, style, &localeManager->LocaleAt(i), fontLoader.Get(),
                                                    ++lastLocaleItemId, rowBackground);
            if (!textPcx) continue;
            displayedLocales.push_back(textPcx);
            AddItem(textPcx);
        }
    }
#ifdef CREATE_TEXT_JSON_EXPORTS

    if (createExportButton)
    {
        const UINT16 exportButtonItemId =
            ((firstLocaleItemId != UINT16_MAX) ? lastLocaleItemId + 1 : FIRST_SELECTION_WIDGET_ID);
        // create special button to export available text
        exportDlgPcx = H3DlgPcx16::Create(0, localesToDraw * widgetHeight, exportButtonWidth, exportButtonHeight,
                                          exportButtonItemId, nullptr);

        auto pcx = H3LoadedPcx16::Create(exportButtonWidth, exportButtonHeight);

        if (!exportDlgPcx || !pcx)
        {
            if (pcx) pcx->Destroy();
            return;
        }
        libc::memset(pcx->buffer, 0, pcx->buffSize);
        if (rowBackground)
            pcx->CopyRegion(rowBackground, 0, 0);
        else
            pcx->BackgroundRegion(0, 0, exportButtonWidth, exportButtonHeight, style.isBlueBack);
        pcx->SimpleFrameRegion(0, 0, exportButtonWidth, exportButtonHeight);

        if (fontLoader.Get()) fontLoader->TextDraw(pcx, EraJS::read(ExportDlg::BUTTON_NAME), 0, 0, exportButtonWidth, exportButtonHeight);
        exportDlgPcx->SetPcx(pcx);

        AddItem(exportDlgPcx);
    }
#endif // CREATE_TEXT_JSON_EXPORTS

    H3RGB565 color(H3RGB888::Highlight());
    selectionFrame = this->CreateFrame(0, 0, widgetWidth, widgetHeight, FRAME_WIDGET_ID, color);
    if (selectionFrame) selectionFrame->HideDeactivate();

    // auto frame = CreateFrame(0, 0, widthDlg, heightDlg, -1, color);
    // frame->DeActivate();
}

void __fastcall LanguageSelectionDlg::DlgSroll_Proc(INT32 tickId, H3BaseDlg *dlg)
{
    // try to cast dlg to our dlg
    if (auto localeDlg = dynamic_cast<LanguageSelectionDlg *>(dlg))
    {
        localeDlg->RedrawLocales(tickId);
        localeDlg->Redraw();
    }
}

BOOL LanguageSelectionDlg::OnMouseHover(H3DlgItem *it)
{
    if (it->GetID() >= firstLocaleItemId && it->GetID() <= lastLocaleItemId)
    {
        if (auto pcxLocale = it->Cast<H3DlgPcx16Locale>())
        {
            localeManager->SetSelected(pcxLocale->GetLocale());

            PlaceFrameAtWidget(pcxLocale);
            this->Redraw();
        }
    }

    return 0;
}

void LanguageSelectionDlg::RedrawLocales(UINT16 firstItemId) noexcept
{
    // iterate all items by id
    for (uint16_t i = 0; i < localesToDraw; i++)
    {
        // assure those support locale edits
        if (auto selectionWidget = Get<H3DlgPcx16Locale>(i + firstLocaleItemId))
        { // set new locale according on the scroll offset
            auto &locale = localeManager->LocaleAt(i + firstItemId);
            selectionWidget->SetLocale(&locale);
            if (selectionFrame && selectionWidget->GetX() == selectionFrame->GetX() && selectionWidget->GetY() == selectionFrame->GetY())
            {
                PlaceFrameAtWidget(selectionWidget);
            }
        }
    }
}
void LanguageSelectionDlg::HideFrame() const noexcept
{
    if (selectionFrame) selectionFrame->HideDeactivate();
    localeManager->SetSelected(nullptr);
}
void LanguageSelectionDlg::PlaceFrameAtWidget(const H3DlgPcx16Locale *it) const noexcept
{
    if (!selectionFrame || !it) return;
    selectionFrame->SetX(it->GetX());
    selectionFrame->SetY(it->GetY());
    selectionFrame->ShowActivate();
    localeManager->SetSelected(it->GetLocale());
}

BOOL LanguageSelectionDlg::DialogProc(H3Msg &msg)
{
    if (msg.IsLeftDown())
    {
        if (msg.itemId == FRAME_WIDGET_ID)
        {
            P_SoundManager->ClickSound();

            const Locale *locale = localeManager->GetSelected();

            if (!locale) return 0;
            const BOOL sameLocale = locale == localeManager->GetCurrent();

            LPCSTR formatPtr = sameLocale ? dlgText.sameLocaleFormat : dlgText.questionformat;

            std::string comment;
            if (locale->broken)
                comment = EraJS::FormatText(EraJS::read(LocaleManager::format::error::name), {locale->name});
            const auto message = EraJS::FormatText(formatPtr, {locale->name, locale->displayedName, comment});

            if (sameLocale)
            {
                H3Messagebox::Show(message.c_str());
            }
            else
            {
                // ask question
                if (H3Messagebox::Choice(message.c_str()))
                {
                    if (localeManager->SetForUser(locale)) Stop();
                    else H3Messagebox::Show("Could not apply or save the selected language.");
                }
            }
        }
        else if (exportDlgPcx && msg.itemId == exportDlgPcx->GetID())
        {
#ifdef CREATE_TEXT_JSON_EXPORTS
            P_SoundManager->ClickSound();
            // create export dialog
            try
            {
                era_config_ui::Open(era_config_ui::Translations);
            }
            catch (const std::exception &error)
            {
                H3Messagebox::Show(error.what());
            }
#endif //  CREATE_TEXT_JSON_EXPORTS
        }
    }
    else if (msg.IsKeyDown())
    {
        const eVKey keyCode = msg.GetKey();
        if (keyCode == eVKey::H3VK_ESCAPE || keyCode == eVKey::H3VK_SPACEBAR || keyCode == eVKey::H3VK_ENTER)
        {
            Stop();
        }
    }
    else if (msg.ClickOutside())
        Stop();

    return 0;
}

LanguageSelectionDlg::~LanguageSelectionDlg()
{
    fontLoader.Release();
    if (exportDlgPcx)
    {
        if (auto pcx = exportDlgPcx->GetPcx())
        {
            pcx->Destroy();
            exportDlgPcx->SetPcx(nullptr);
        }
    }
    // destroy created pictures
    for (auto &i : displayedLocales)
    {
        if (auto pcx = i->GetPcx())
        {
            pcx->Destroy();
            i->SetPcx(nullptr);
        }
    }
    if (rowBackground)
        rowBackground->Destroy();
}

void LanguageSelectionDlg::DlgText::Load() noexcept
{
    questionformat = EraJS::read("era.locale.dlg.question");
    localeHasNoDescriptionFormat = EraJS::read("era.locale.dlg.noDescription");
    sameLocaleFormat = EraJS::read("era.locale.dlg.sameLocale");
}
void InitLanguageSelectionDlg()
{
    LanguageSelectionDlg::Init();
}

void LanguageSelectionDlg::Init()
{
    if (!menuButtonRegistered && CreateAssets())
    {
        using namespace mainmenu;

        const eMenuFlags flags = static_cast<eMenuFlags>(eMenuFlags::ALL | eMenuFlags::ON_TOP);

        MenuWidgetInfo langInfo{UNIQUE_BUTTON_NAME, GetDisplayedName(), flags, &CurrentDlg_HandleLocaleDlgStart};
        menuButtonRegistered = MainMenu_RegisterWidget(langInfo) != FALSE;
    }
}

void LanguageSelectionDlg::RefreshMenuButton()
{
    // Reload may run during startup before the menu widget has been registered.
    if (menuButtonRegistered)
        mainmenu::MainMenu_SetDialogButtonText(UNIQUE_BUTTON_NAME, GetDisplayedName());
}

DllExport Era::int32_bool __stdcall CallLocaleSelectionDlg(const int x, const int y, const int styleIndex)
{
    return StartDlg(x, y, styleIndex, nullptr);
}
DllExport LPCSTR __stdcall GetDisplayedName()
{
    const auto text = LocaleManager::GetButtonText();
    return Era::ToStaticStr(text.c_str());
}
