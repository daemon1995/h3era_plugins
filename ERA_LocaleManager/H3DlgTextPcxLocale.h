#pragma once
#include "framework.h"
class H3DlgPcx16Locale : public H3DlgPcx16
{
    H3LoadedPcx16 *backgroundPcx = nullptr; // Owned by the language dialog.
    const Locale *m_locale = nullptr;
    BOOL isBlueBack = false;
    H3Font *font = nullptr;
    eTextAlignment align = eTextAlignment::MIDDLE_CENTER;

  public:
    void SetLocale(const Locale *locale);
    const Locale *GetLocale() const noexcept;

  public:
    static H3DlgPcx16Locale *Create(const INT32 x, const INT32 y, const DlgStyle &style, const Locale *locale,
                                    H3Font *font, INT32 id, H3LoadedPcx16 *background,
                                    eTextAlignment align = eTextAlignment::MIDDLE_CENTER);
    static H3LoadedPcx16 *CreateBackgroundPcx(const DlgStyle &style, H3DlgCaptionButton *caller);
};
