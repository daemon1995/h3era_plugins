#pragma once
#include <array>

int GetCreatureBankIndex(const int objType, const int subtype);
namespace rmgdlg
{

/// <summary>
/// FOR the PANDORA BOXES Create Spoilers:
///
/// </summary>

struct GraphicalAttributes
{
    const H3ObjectAttributes *attributes = nullptr;
    H3LoadedPcx16 *objectPcx = nullptr;
    GraphicalAttributes *next = nullptr;
    const H3RmgObjectGenerator *objectGenerator = nullptr;
};

class RMGDialogDataManager
{
  public:
    using ObjectVector = std::vector<GraphicalAttributes>;
    static constexpr size_t PAGE_COUNT = static_cast<size_t>(extender::ePandoraBox) + 1;
    using PageVectors = std::array<ObjectVector, PAGE_COUNT>;

  private:
    PageVectors pageObjects;

  public:
    ~RMGDialogDataManager();

    ObjectVector &GetPage(const size_t pageId) noexcept
    {
        return pageObjects[pageId];
    }
    const ObjectVector &GetPage(const size_t pageId) const noexcept
    {
        return pageObjects[pageId];
    }
    PageVectors &GetPages() noexcept
    {
        return pageObjects;
    }
    const PageVectors &GetPages() const noexcept
    {
        return pageObjects;
    }
};

class RMGDlgObject
{

  public:
    // displayed/edited rmgObjInfo
    RMGObjectInfo objectInfo;
    const H3RmgObjectGenerator *objectGenerator = nullptr;
    H3String displayName;
    // properties of the real object - dont change
    //   const H3ObjectAttributes *attributes;
    // displayd resized pcx16 - should be deleted before dlg close
    //  H3LoadedPcx16 *objectPcx = nullptr;
    GraphicalAttributes *graphicalAttributes;
    // std::vector<Graphics> objectPictures;
    // UINT lastDrawnFrame = NULL;

  public:
    //	Object(const H3ObjectAttributes& attributes, const RMGObjectInfo& objectInfo);
    // Object(const H3ObjectAttributes& attributes);
    RMGDlgObject(GraphicalAttributes *graphicalAttributes);

  public:
    BOOL SwitchToNextPicture() noexcept;
    void RestoreDefault() noexcept;
    void SetRandom() noexcept;
    void SaveCurrent() const noexcept;
    BOOL WriteToINI(LPCSTR iniPath = RMGObjectInfo::INI_FILE_PATH) const noexcept;
    // Object(std::pair < H3ObjectAttributes, H3LoadedPcx16*> info);
    //~Object();
};

class RMG_SettingsDlg : public H3Dlg
{

    static constexpr float SETTINGS_VERSION = .1f;

  public:
    static DWORD userRandSeed;
    static BOOL completelyRandomIsPressed;

  public:
    static constexpr LPCSTR MAIN_MENU_WIDGET_UUID = "rmg_main_menu_widget";
    static constexpr LPCSTR MAIN_MENU_JSON_KEY = "RMG.text.title";

    static constexpr LPCSTR DLG_TEXT_JSON_KEY = MAIN_MENU_JSON_KEY;
    static constexpr LPCSTR SETTINGS_INI_SECTION = "DlgSettings";
    static constexpr LPCSTR INI_ALWAYS_RANDOM = "alwaysRandom";
    static constexpr LPCSTR INI_FILE_PATH = "Runtime/RMG_CustomizeObjectsProperties.ini";
    // std::vector<H3CreatureBankSetup> &creatureBanks;

  private:
    struct Page;

    struct ObjectsPanel
    {
        int x;
        int y;
        static UINT id;

        BOOL visible = false;
        Page *parentPage = nullptr;
        RMGDlgObject *rmgObject = nullptr;

        H3DlgPcx16 *pictureItem = nullptr;
        H3DlgPcx16 *backgroundPcx = nullptr;
        H3DlgText *objectNameItem = nullptr;

        // dlg control for user input
        union {
            struct
            {
                H3DlgEdit *mapLimitEdit;
                H3DlgEdit *zoneLimitEdit;
                H3DlgEdit *valueEdit;
                H3DlgEdit *densityEdit;
            };
            H3DlgEdit *edits[4] = {};
        };

        H3DlgDef *enabledCheckBox = nullptr;
        H3DlgDefButton *defaultButton = nullptr;

        std::vector<H3DlgItem *> items;
        DWORD lastChangedPictureTime = 0;

      public:
        ObjectsPanel(const int x, const int y, Page *parent);
        virtual ~ObjectsPanel();

      public:
        void SetVisible(const BOOL state) noexcept;
        void SetObject(RMGDlgObject *mapObject) noexcept;
        //	void ObjectInfoToPanelInfo() noexcept;
        void ObjectInfoToPanelInfo() noexcept;
        void PanelInfoToObjectInfo() noexcept;

        // returns true if any of edits was focused
        const BOOL UnfocusEdits(const BOOL saveChanges) noexcept;
    };

    struct Page
    {
        static RMG_SettingsDlg *dlg;

        const char *name;
        UINT id;
        BOOL visible = false;
        UINT firstItemCount = 0;
        H3DlgCaptionButton *captionbttn = nullptr;
        H3DlgScrollbar *verticalScrollBar = nullptr;
        H3DlgScrollbar *horizontalScrollBar = nullptr;

        Page(H3DlgCaptionButton *captionbttn);
        virtual ~Page();

      public:
        virtual void FillObjects(int firstItemId = 0) = 0;
        virtual void SetVisible(const BOOL state) = 0;
        virtual void SaveData() = 0;
        virtual void SetRandom(const H3Msg &msg) = 0;
        virtual void SetDefault() = 0;
        virtual BOOL Proc(H3Msg &msg) = 0;
    };

    struct ObjectsPage : public Page
    {
        static constexpr DWORD REFRESH_RATE_FREQUENCY = 2500;

        struct PageHeader
        {

            BOOL visible = false;
            H3DlgPcx16 *backgroundPcx = nullptr;
            std::vector<H3DlgDef *> arrows;
            std::vector<H3DlgItem *> items;

            PageHeader(const int x, const int y, const int width, const int height, const int objectsNum);

            // PageHeader();
            void SetVisible(const BOOL state);

        } *pageHeader = nullptr;

        struct
        {
            int type = -1;
            BOOL isReverse = false;
        } lastSorting;

        BOOL ignoreSubtypes;

        std::vector<ObjectsPanel *> objectsPanels;
        std::vector<RMGDlgObject> rmgDlgObjects;
        std::vector<RMGDlgObject *> displayedObjects;
        int objectsStartY = 100;
        size_t maxVisiblePanels = 8;

        ObjectsPage(H3DlgCaptionButton *captionbttn, const std::vector<GraphicalAttributes> &attributes,
                    const BOOL ignoreSubtypes = false, const int objectsStartY = 100,
                    const size_t maxVisiblePanels = 8);
        virtual ~ObjectsPage();

      protected:
        virtual void FillObjects(const int firstItem) override;
        virtual void SaveData();
        virtual void SetRandom(const H3Msg &msg) override;
        virtual void SetDefault() override;
        virtual void ToggleMassEnabled(const BOOL reverse, const BOOL newState);
        virtual BOOL Proc(H3Msg &msg) override;
        virtual BOOL ShowObjectExtendedInfo(const ObjectsPanel *panel, const H3Msg &msg) const noexcept;
        virtual void AppendObjectExtendedInfo(const ObjectsPanel *panel, H3String &text) const noexcept {}
        virtual int GetObjectExtendedInfoAdditionalHeight(const ObjectsPanel *panel) const noexcept { return 100; }
        virtual void RebuildDisplayedObjects();

      protected:
        virtual void SetVisible(const BOOL state) override;
        void CreateVerticalScrollBar();
        void RecreateVerticalScrollBar();
        void CreateHorizontalScrollBar();

      public:
        void ResetSortingState();

      private:
        static void __fastcall VerticalScrollBarProc(INT32 tick, H3BaseDlg *dlg);
        static void __fastcall HorizontalScrollBarProc(INT32 tick, H3BaseDlg *dlg);
    };

    struct BanksPage : public ObjectsPage
    {
        BanksPage(H3DlgCaptionButton *captionbttn, const std::vector<GraphicalAttributes> &data,
                  const BOOL ignoreSubtypes = false);
        virtual ~BanksPage();

        virtual BOOL ShowObjectExtendedInfo(const ObjectsPanel *panel, const H3Msg &msg) const noexcept final override;

        // bool SaveSettings();
    };

    struct PrisonPage : public ObjectsPage
    {
        PrisonPage(H3DlgCaptionButton *captionbttn, const std::vector<GraphicalAttributes> &data);
        virtual ~PrisonPage();
    };

    struct PandoraPage : public ObjectsPage
    {
        static constexpr INT CATEGORY_FIRST_ID = 29000;

        struct Category
        {
            ePandoraGeneratorKind kind;
            H3DlgCaptionButton *button = nullptr;
            BOOL expanded = true;
            size_t objectsCount = 0;
        };

        std::array<Category, 4> categories;

        PandoraPage(H3DlgCaptionButton *captionbttn, const std::vector<GraphicalAttributes> &data);
        virtual ~PandoraPage();

      protected:
        virtual void RebuildDisplayedObjects() override;
        virtual BOOL Proc(H3Msg &msg) override;
        virtual void SetVisible(const BOOL state) override;
        virtual void ToggleMassEnabled(const BOOL reverse, const BOOL newState) override;
        virtual void AppendObjectExtendedInfo(const ObjectsPanel *panel, H3String &text) const noexcept override;
        virtual int GetObjectExtendedInfoAdditionalHeight(const ObjectsPanel *panel) const noexcept override;

      private:
        void UpdateCategoryButtons() noexcept;
    };

  private:
    // static constexpr const char* m_iniPath = "Runtime/RMG_CustomizeObjectsProperties.ini";

    UINT m_lastPageId = 0;
    H3DlgPcx16 *headerPcx = nullptr;
    BOOL blockLettersInput = false;
    Page *m_currentPage;
    std::vector<Page *> m_pages;
    std::vector<size_t> m_pageIds;

  private:
    static RMG_SettingsDlg *instance;
    static BOOL isDlgTextEditInput;
    static BOOL userHasAccessToDlg;
    static H3MainSetup *mainSetup; // used to get default objects info from zaobj or obje txt;
    static RMGDialogDataManager m_data;

    // ctors
  public:
    RMG_SettingsDlg(int width, int height, int x, int y);

    // virtual methods
  private:
    virtual INT vDialogProc(H3Msg &msg) override;
    virtual BOOL OnCreate() override;
    virtual BOOL DialogProc(H3Msg &msg) override;
    virtual VOID OnOK() override;
    virtual VOID OnCancel() override;
    virtual ~RMG_SettingsDlg();

  private:
    static void ShowDialog();
    BOOL ReadIniDlgSettings() noexcept;
    BOOL WriteIniDlgSettings() const noexcept;

    BOOL SetActivePage(const size_t pageId) noexcept;
    BOOL SaveRMGObjectsInfo(const BOOL saveIni = true) const noexcept;

    VOID OnHelp() const noexcept;

    BOOL RemoveEditsFocus(const BOOL save) const noexcept;
    void FinishEdit(H3DlgEdit *edit, BOOL save) const noexcept;

    // hooks
  private:
    static _LHF_(H3SelectScenarioDialog_HideRandomMapsSettings);
    static _LHF_(H3SelectScenarioDialog_ShowRandomMapsSettings);
    static _LHF_(H3SelectScenarioDialog_StartButtonClick);

    // static void __stdcall Dlg_SelectScenario_Proc(HiHook* hook, H3Msg* msg);
    static _LHF_(Dlg_SelectScenario_Proc);

    static void __stdcall NewScenarioDlg_Create(HiHook *hook, H3SelectScenarioDialog *dlg, const DWORD dlgCallType);
    static H3Msg *__stdcall H3DlgEdit__TranslateInputKey(HiHook *h, H3InputManager *inpt, H3Msg *msg);
    static int __fastcall RMGDlgOptionsButtonProc(void *msg);
    static _ERH_(OnAfterReloadLanguageData);

  public:
    static BOOL GetApiDialogEntry(int index, void *draft, void *current, void *key = nullptr) noexcept;
    static bool IsOpen() noexcept
    {
        return instance != nullptr;
    }
    // Caller owns the preview; includes definitions without an RMG generator.
    static H3LoadedPcx16 *CreateWogificationPreview(int type, int subtype);
    static void SetPatches(PatcherInstance *_pi);
    static RMGDialogDataManager::PageVectors &GetObjectAttributes() noexcept
    {
        return m_data.GetPages();
    }
    static extender::eRmgDlgObjectPage GetObjectAttributesPageByObjectType(const int type,
                                                                           const int subtype = -1) noexcept;
    static BOOL CreateObjectPrototypesLists(const H3Vector<H3RmgObjectGenerator *> *objectGenerators);
    static void CopyOriginalObjectDefsIntoPcx16();
    static void ReleaseOriginalObjectPcx16() noexcept;
    static void AssignPrototypeToObjectGens(const H3RmgObjectGenerator *objGen,
                                            std::vector<GraphicalAttributes> *workingVector,
                                            std::unordered_map<UINT64, size_t> &uniqueObjectsIndex,
                                            const int objectTypeAlias) noexcept;

    inline static DWORD GetUserRandSeedInput() noexcept
    {
        return userRandSeed;
    }
};

} // namespace rmgdlg
