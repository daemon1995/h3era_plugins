#pragma once
#include "../headers/DrawPcx16ResizedBicubic.h"

// Shared geometry for the menu background and widget panel.
// Include after header.h; coordinates here are absolute draw-buffer pixels.
namespace mainmenu
{
namespace background
{

struct Layout
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    int assetX = 0;
    int assetY = 0;
    int assetWidth = 0;
    int assetHeight = 0;
    bool frame = false;
    bool custom = false;
};

inline Layout Calculate(int assetWidth, int assetHeight, int screenWidth, int screenHeight,
                        int requestedWidth = 0, int requestedHeight = 0, bool frame = false, bool resize = false)
{
    Layout result;
    if (assetWidth <= 0 || assetHeight <= 0 || screenWidth <= 0 || screenHeight <= 0)
        return result;

    // The frame is outside the image area. Reserve its four-pixel edges so
    // neither the image nor the frame is cropped at the window boundary.
    result.frame = frame && screenWidth >= 808 && screenHeight >= 608;
    const int border = result.frame ? 4 : 0;
    result.width = std::min(std::max(800, requestedWidth > 0 ? requestedWidth : assetWidth), screenWidth - border * 2);
    result.height = std::min(std::max(600, requestedHeight > 0 ? requestedHeight : assetHeight), screenHeight - border * 2);
    result.x = (screenWidth - result.width) / 2;
    result.y = (screenHeight - result.height) / 2;

    // Keep native scale by default; the renderer clips to the padded canvas.
    result.assetWidth = assetWidth;
    result.assetHeight = assetHeight;
    if (resize)
    {
        // Optional proportional fit. Automatic dimensions never enlarge.
        result.assetWidth = requestedWidth > 0 || requestedHeight > 0 ? result.width : std::min(assetWidth, result.width);
        const auto scaledHeight = static_cast<long long>(assetHeight) * result.assetWidth / assetWidth;
        if (scaledHeight <= result.height)
            result.assetHeight = std::max(1, static_cast<int>(scaledHeight));
        else
        {
            result.assetHeight = result.height;
            result.assetWidth = std::max(1, static_cast<int>(static_cast<long long>(assetWidth) * result.height / assetHeight));
        }
    }
    result.assetX = result.x + (result.width - result.assetWidth) / 2;
    result.assetY = result.y + (result.height - result.assetHeight) / 2;
    result.custom = true;
    return result;
}

inline h3::H3LoadedPcx16 *GetAsset()
{
    // MainLoop loads Gamselbk.pcx here and releases it when leaving the menu.
    // Mainmenu.pcx at 0x699564 is the separate overlay used by credits.
    return *reinterpret_cast<h3::H3LoadedPcx16 **>(0x699568);
}

inline bool Enabled()
{
    return config::Enabled("era.main_menu.background.enabled", true);
}

inline Layout GetLayout(h3::H3BaseDlg *dlg, bool configured)
{
    auto *screen = h3::H3WindowManager::Get()->GetDrawBuffer();
    auto *asset = GetAsset();
    if (!configured || !screen || !asset || !asset->buffer || asset->width <= 0 || asset->height <= 0)
    {
        Layout fallback;
        if (!dlg)
            return fallback;
        fallback.x = dlg->GetX();
        fallback.y = dlg->GetY();
        fallback.width = dlg->GetWidth();
        fallback.height = dlg->GetHeight();
        return fallback;
    }
    return Calculate(asset->width, asset->height, screen->width, screen->height,
                     config::Int("era.main_menu.background.width", 0),
                     config::Int("era.main_menu.background.height", 0),
                     config::Enabled("era.main_menu.background.frame.enabled", false),
                     config::Enabled("era.main_menu.background.resize.enabled", false));
}

bool Draw(h3::H3BaseDlg *dlg);
bool HasUncoveredArea(h3::H3BaseDlg *dlg);
bool ShadeOutside(h3::H3BaseDlg *dlg, bool restoreBackground = false);
// Black padding belongs to the menu picture. All anchors use the same
// padded bounds as the renderer, frame and logo.
inline Layout GetPictureLayout(h3::H3BaseDlg *dlg, int minimumWidth = 0, int minimumHeight = 0)
{
    auto layout = GetLayout(dlg, Enabled());
    if (layout.custom && (layout.width < minimumWidth || layout.height < minimumHeight))
        return GetLayout(dlg, false);
    return layout;
}

h3::H3LoadedPcx16 *GetBuffer(h3::H3BaseDlg *dlg = nullptr);
void ReleaseCache();
} // namespace background
} // namespace mainmenu
