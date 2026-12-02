#include "H3DlgTextPcxLocale.h"

namespace
{
bool DrawCallerBackground(H3LoadedPcx16 *target, H3DlgCaptionButton *caller, const DlgStyle &style)
{
    auto *def = caller ? caller->GetDef() : nullptr;
    const int bpp = H3BitMode::Get();
    if (!def || def->widthDEF <= 8 || def->heightDEF <= 8 ||
        !def->groups || def->groupsCount < 1 || !def->groups[0] ||
        def->groups[0]->count < 1 || !def->groups[0]->frames || !def->groups[0]->frames[0] ||
        (bpp != 2 && bpp != 4))
        return false;
    auto *source = H3LoadedPcx16::Create(def->widthDEF, def->heightDEF);
    if (!source)
        return false;
    source->BackgroundRegion(0, 0, source->width, source->height, style.isBlueBack);
    // Absolute DEF renderer: retain ERA's PNG replacement chain without
    // adding the active dialog origin to this off-screen buffer. Frame 0
    // contains no caption and does not depend on the caller's pressed state.
    THISCALL_15(void, 0x47B610, def, 0, 0, 0, 0, source->width, source->height,
               source->buffer, 0, 0, source->width, source->height, source->scanlineSize, FALSE, TRUE);
    // Exclude the four-pixel button border and fit its clean texture to a row.
    for (int y = 0; y < target->height; ++y)
    {
        const int sy = 4 + y * (source->height - 8) / target->height;
        for (int x = 0; x < target->width; ++x)
        {
            const int sx = 4 + x * (source->width - 8) / target->width;
            libc::memcpy(target->buffer + y * target->scanlineSize + x * bpp,
                         source->buffer + sy * source->scanlineSize + sx * bpp, bpp);
        }
    }
    source->Destroy();
    return true;
}
} // namespace

void H3DlgPcx16Locale::SetLocale(const Locale *locale)
{
    m_locale = locale;
    LPCSTR localName = m_locale ? m_locale->displayedName.c_str() : h3_NullString;

    if (auto pcx = loadedPcx16)
    {
        const UINT width = pcx->width;
        const UINT height = pcx->height;

        if (backgroundPcx) loadedPcx16->CopyRegion(backgroundPcx, 0, 0);
        if (font)
        {
            std::string text = localName;
            if (m_locale && !m_locale->displayedName.empty())
            {
                text += " (" + m_locale->name + ")";
            }

            font->TextDraw(pcx, text.c_str(), 0, 0, width, height, eTextColor::REGULAR, align);
        }
    }
}

const Locale *H3DlgPcx16Locale::GetLocale() const noexcept
{
    return m_locale;
}

H3DlgPcx16Locale *H3DlgPcx16Locale::Create(const INT32 x, const INT32 y, const DlgStyle &style, const Locale *locale,
                                           H3Font *font, INT32 id, H3LoadedPcx16 *background, eTextAlignment align)
{
    H3DlgPcx16Locale *t = H3ObjectAllocator<H3DlgPcx16Locale>().allocate(1);
    if (t)
    {
        THISCALL_8(H3DlgPcx16Locale *, 0x450340, t, x, y, style.width, style.height, id, nullptr, 0x800);
        H3LoadedPcx16 *pcx = H3LoadedPcx16::Create(style.width, style.height);
        if (!pcx)
        {
            t->vDestroy(TRUE);
            return nullptr;
        }
        t->m_locale = nullptr;
        t->backgroundPcx = background;
        t->isBlueBack = style.isBlueBack;
        t->SetPcx(pcx);
        t->font = font;
        t->align = align;
        t->SetLocale(locale);
    }
    return t;
}

H3LoadedPcx16 *H3DlgPcx16Locale::CreateBackgroundPcx(const DlgStyle &style, H3DlgCaptionButton *caller)
{
    auto *background = H3LoadedPcx16::Create(style.width, style.height);
    if (background)
    {
        if (!DrawCallerBackground(background, caller, style))
            background->BackgroundRegion(0, 0, style.width, style.height, style.isBlueBack);
        background->DarkenArea(0, 0, style.width, style.height, 50);
        background->BevelArea(1, 1, style.width - 2, style.height - 2);
    }
    return background;
}
