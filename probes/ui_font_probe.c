/* Is there a "Segoe UI" for DirectWrite (and so for WPF)? Altium's Constraint Manager draws
 * its grid with that font and throws a NullReferenceException when it is missing. A Mac does
 * not have it; the set-up engine registers a replacement (apply_settings in engine.sh).
 *
 *   ui_font_probe.exe
 *
 * Prints whether the family is found and the height of its regular face in ems.
 * "UI FONT OK" when there is a usable face.
 * Build: probes/build.sh ui_font_probe */
#define COBJMACROS
#include <windows.h>
#include <dwrite.h>
#include <stdio.h>

static const GUID iid_dwrite_factory = {0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};

int main(void)
{
    IDWriteFactory *factory; IDWriteFontCollection *fonts; IDWriteFontFamily *family; IDWriteFont *font;
    DWRITE_FONT_METRICS metrics; UINT32 index; BOOL exists = FALSE; HRESULT hr;

    hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &iid_dwrite_factory, (IUnknown **)&factory);
    if (FAILED(hr)) { printf("no DirectWrite: %08lx\n", hr); return 1; }
    hr = IDWriteFactory_GetSystemFontCollection(factory, &fonts, FALSE);
    if (FAILED(hr)) { printf("no font collection: %08lx\n", hr); return 1; }
    hr = IDWriteFontCollection_FindFamilyName(fonts, L"Segoe UI", &index, &exists);
    if (FAILED(hr) || !exists) { printf("Segoe UI: not found (%08lx)\n", hr); return 1; }
    if (FAILED(hr = IDWriteFontCollection_GetFontFamily(fonts, index, &family)) ||
        FAILED(hr = IDWriteFontFamily_GetFirstMatchingFont(family, DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font)))
    { printf("Segoe UI: no regular face (%08lx)\n", hr); return 1; }
    IDWriteFont_GetMetrics(font, &metrics);
    if (!metrics.designUnitsPerEm) { printf("Segoe UI: no metrics\n"); return 1; }
    printf("Segoe UI: found, height %.3f em\nUI FONT OK\n",
           (double)(metrics.ascent + metrics.descent) / metrics.designUnitsPerEm);
    return 0;
}
