#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <string>
#include <stdexcept>

using Microsoft::WRL::ComPtr;
using Box = D2D1_RECT_F;
using Color = unsigned;

struct Graphics {
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> fonts;
    ComPtr<ID2D1DCRenderTarget> surface;
    bool start() {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf())) ||
            FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown **>(fonts.GetAddressOf()))))
            return false;
        return createTarget();
    }
    bool createTarget() {
        auto props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        return SUCCEEDED(d2d->CreateDCRenderTarget(&props, surface.ReleaseAndGetAddressOf()));
    }
};

// Preserve the alpha channel when copying the client area over the DWM backdrop.
class Canvas {
    Graphics &graphics;
    HDC output;
    RECT area;
    HDC buffer;
    HBITMAP bitmap{};
    HGDIOBJ previous{};
    ComPtr<ID2D1SolidColorBrush> ink;
    ID2D1DCRenderTarget *target;

  public:
    float width, height;
    Canvas(const Canvas &) = delete;
    Canvas(Graphics &g, HDC dc, RECT r, UINT dpi)
        : graphics(g), output(dc), area(r), buffer(CreateCompatibleDC(dc)), target(g.surface.Get()) {
        int w = r.right - r.left, h = r.bottom - r.top;
        width = w * 96.f / dpi;
        height = h * 96.f / dpi;
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        void *pixels{};
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        previous = SelectObject(buffer, bitmap);
        RECT local{0, 0, w, h};
        if (!bitmap || !buffer || !target || FAILED(target->BindDC(buffer, &local)) ||
            FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0u), &ink))) {
            release();
            throw std::runtime_error("Unable to create the drawing surface.");
        }
        target->SetDpi(float(dpi), float(dpi));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target->BeginDraw();
    }
    void release() {
        SelectObject(buffer, previous);
        DeleteObject(bitmap);
        DeleteDC(buffer);
    }
    ~Canvas() {
        auto hr = target->EndDraw();
        if (SUCCEEDED(hr))
            BitBlt(output, area.left, area.top, area.right - area.left, area.bottom - area.top, buffer, 0, 0,
                   SRCCOPY);
        else if (hr == D2DERR_RECREATE_TARGET) {
            graphics.createTarget();
            if (auto window = WindowFromDC(output))
                InvalidateRect(window, nullptr, FALSE);
        }
        release();
    }
    void clear(Color color, float alpha = 1) { target->Clear(D2D1::ColorF(color, alpha)); }
    void rect(Box box, Color color, float radius = 0, float stroke = 0) {
        ink->SetColor(D2D1::ColorF(color));
        auto shape = D2D1::RoundedRect(box, radius, radius);
        if (stroke)
            target->DrawRoundedRectangle(shape, ink.Get(), stroke);
        else
            target->FillRoundedRectangle(shape, ink.Get());
    }
    void label(const std::wstring &text, Box box, Color color, float size = 14, bool bold = false,
               DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, bool icon = false) {
        if (text.empty() || box.right <= box.left)
            return;
        ComPtr<IDWriteTextFormat> font;
        auto family = icon         ? L"Segoe Fluent Icons"
                      : size >= 22 ? L"Segoe UI Variable Display"
                                   : L"Segoe UI Variable Small";
        if (FAILED(graphics.fonts->CreateTextFormat(
                family, nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &font)))
            return;
        font->SetTextAlignment(align);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        ComPtr<IDWriteInlineObject> dots;
        graphics.fonts->CreateEllipsisTrimmingSign(font.Get(), &dots);
        font->SetTrimming(&trim, dots.Get());
        ink->SetColor(D2D1::ColorF(color));
        target->DrawText(text.data(), UINT32(text.size()), font.Get(), box, ink.Get(),
                         D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
};
