#pragma once
#include "framework.h"
#include <functional>
#include <unordered_map>
#include <vector>

struct LocalMenuWidgetInfo
{
    std::string name; // Renamed from id
    std::string text;
    mainmenu::eMenuFlags menuList = mainmenu::eMenuFlags::MAIN;
    int(__fastcall *customProc)(void *) = nullptr;
    H3DlgCaptionButton *uiElement = nullptr;
    int id = 0; // Integer ID for the dialog item
  public:
    LocalMenuWidgetInfo(const mainmenu::MenuWidgetInfo &ext);
};

class MenuWidgetManager
{
  public:
    static BOOL initialized;

  private:
    struct assets
    {
        static constexpr LPCSTR BIG_BUTTON_FORMAT = "ecptbig%d.def";
        static constexpr LPCSTR SMALL_BUTTON_FORMAT = "ecptsml%d.def";
        static constexpr LPCSTR ARROW_UP = "emenuup.def";
        static constexpr LPCSTR ARROW_DOWN = "emenudwn.def";
    };
    static constexpr int ARROWS_ITEM_IDS[2] = {397, 398}; // Starting ID for widgets
    static constexpr int SCROLLBAR_ITEM_ID = 399;         // Starting ID for widgets
    static constexpr int START_WIDGET_ID = 400;           // Starting ID for widgets
    static constexpr int MAX_WIDGETS_WITH_HOTKEYS = 10;
    BOOL isVisible = false;
    BOOL placedOutside = false;
    int widgetWidth = 174;
    int widgetHeight = 24;

    int frameStartX = 0;
    int frameStartY = 0;
    int widgetStartX = 0;
    int widgetStartY = 0;
    int widgetSpacing = 2;

    int topWidgetId = 0;
    int bottomWidgetId = 0;
    int displayedWidgetsCount = 0;
    mainmenu::eMenuFlags menuType = mainmenu::eMenuFlags::MAIN;
    H3LoadedPcx16 *framedBackgroundPcx = nullptr;
    H3LoadedPcx16 *insideBackupScreenPcx = nullptr;
    H3LoadedPcx16 *outsideBackupScreenPcx = nullptr;
    // H3LoadedPcx16 *backupScreens[4] = {nullptr, nullptr, nullptr, nullptr};
    H3DlgScrollbar *scrollbar = nullptr;
    H3DlgDefButton *arrows[2] = {nullptr, nullptr};
    H3DlgPcx16 *framedBackground = nullptr;
    H3BaseDlg *backupDialog = nullptr;
    int dialogOriginX = 0;
    int dialogOriginY = 0;
    bool pictureAnchored = false;
    bool backupPending = false;
    std::unordered_map<std::string, int> widgetIndexes;
    std::vector<LocalMenuWidgetInfo> registeredWidgets;
    std::vector<LocalMenuWidgetInfo *> createdWidgets;
    MenuWidgetManager() = default;

  private:
    // void ScrollArrows(const int step) noexcept;
    void RedrawWidgets(const INT32 firstWidgetIndex, H3BaseDlg *dlg) noexcept;

  public:
    INT RegisteredNumber() const noexcept;
    BOOL RegisterWidget(const mainmenu::MenuWidgetInfo &info);
    void CreateWidgets(H3BaseDlg *dlg, const mainmenu::eMenuFlags menuList);
    void CaptureBackground(H3BaseDlg *dlg);
    void DestroyWidgets(H3BaseDlg *dlg, const BOOL forceRedraw = false);
    void HandleEvent(H3Msg *msg);
    BOOL IsVisible() const noexcept;
    void SetVisible(const BOOL visible, const BOOL forceRedraw = false);

    // Новый API для доступа к виджетам по id
    H3DlgCaptionButton *GetWidgetByName(LPCSTR name) const;
    bool HasWidget(const std::string &name) const;
    int GetWidgetId(const std::string &name) const;
    BOOL SetWidgetText(const std::string &name, LPCSTR text);

  public:
    static MenuWidgetManager &Get();
    static VOID __fastcall DlgScroll_Proc(INT32 tickId, H3BaseDlg *dlg);
};

// Экспорт для других плагинов
DllExport BOOL __stdcall MainMenu_RegisterWidget(const mainmenu::MenuWidgetInfo &info);
DllExport H3DlgCaptionButton *__stdcall MainMenu_GetDialogButton(const char *name);
DllExport int __stdcall MainMenu_GetDialogButtonId(const char *name);
DllExport BOOL __stdcall MainMenu_SetDialogButtonText(const char *name, const char *text);
