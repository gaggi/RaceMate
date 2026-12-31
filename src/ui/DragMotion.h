#pragma once

#include "UiTheme.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
#include <windows.h>

// What entries need to slide aside while one of them is dragged: the pace, and pictures of native controls to move
// in their place. A timer runs it only while something is dragged or settles.
namespace DragMotion
{
    inline constexpr UINT_PTR Timer = 0x4D56;
    inline constexpr UINT Interval = 10;

    // The share of the remaining way to go since the last call: most of it within 0.15 s, slowing down at the end.
    // Everything at once where Windows' own animations are switched off.
    class Clock
    {
    public:
        void Start()
        {
            BOOL on = TRUE;
            SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
            animated_ = on != FALSE;
            QueryPerformanceCounter(&last_);
        }
        double Share()
        {
            LARGE_INTEGER now{}, frequency{};
            QueryPerformanceCounter(&now);
            QueryPerformanceFrequency(&frequency);
            const double seconds = static_cast<double>(now.QuadPart - last_.QuadPart) / static_cast<double>(frequency.QuadPart);
            last_ = now;
            return animated_ ? 1 - std::exp(-seconds / .04) : 1;
        }
    private:
        LARGE_INTEGER last_{};
        bool animated_{true};
    };

    // Moves value towards target; whether it changed.
    inline bool Approach(double& value, double target, double share)
    {
        if (value == target) return false;
        value += (target - value) * share;
        if (std::abs(target - value) < .5) value = target;
        return true;
    }

    // The controls inside an area of their parent, on the surface color.
    class Picture
    {
    public:
        Picture() = default;
        Picture(HWND parent, const RECT& area) : width_(area.right - area.left), height_(area.bottom - area.top)
        {
            if (width_ <= 0 || height_ <= 0) return;
            const HDC screen = GetDC(parent), dc = CreateCompatibleDC(screen), one = CreateCompatibleDC(screen);
            bitmap_ = CreateCompatibleBitmap(screen, width_, height_);
            const auto old = SelectObject(dc, bitmap_);
            const RECT whole{0, 0, width_, height_};
            FillRect(dc, &whole, UiTheme::SurfaceBrush());
            for (HWND control = GetWindow(parent, GW_CHILD); control; control = GetWindow(control, GW_HWNDNEXT))
            {
                RECT rect{}, shared{};
                GetWindowRect(control, &rect);
                MapWindowPoints(nullptr, parent, reinterpret_cast<POINT*>(&rect), 2);
                if (!IsWindowVisible(control) || !IntersectRect(&shared, &rect, &area)) continue;
                const int width = rect.right - rect.left, height = rect.bottom - rect.top;
                const HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
                const auto before = SelectObject(one, bitmap);
                const RECT all{0, 0, width, height};
                FillRect(one, &all, UiTheme::SurfaceBrush());
                SendMessageW(control, WM_PRINT, reinterpret_cast<WPARAM>(one), PRF_CLIENT | PRF_NONCLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
                BitBlt(dc, rect.left - area.left, rect.top - area.top, width, height, one, 0, 0, SRCCOPY);
                SelectObject(one, before);
                DeleteObject(bitmap);
            }
            SelectObject(dc, old);
            DeleteDC(one);
            DeleteDC(dc);
            ReleaseDC(parent, screen);
        }
        Picture(Picture&& other) noexcept { *this = std::move(other); }
        Picture& operator=(Picture&& other) noexcept
        {
            std::swap(bitmap_, other.bitmap_);
            std::swap(width_, other.width_);
            std::swap(height_, other.height_);
            return *this;
        }
        ~Picture() { if (bitmap_) DeleteObject(bitmap_); }

        int Width() const noexcept { return width_; }
        int Height() const noexcept { return height_; }
        void Draw(HDC target, int x, int y) const
        {
            if (!bitmap_) return;
            const HDC dc = CreateCompatibleDC(target);
            const auto old = SelectObject(dc, bitmap_);
            BitBlt(target, x, y, width_, height_, dc, 0, 0, SRCCOPY);
            SelectObject(dc, old);
            DeleteDC(dc);
        }
    private:
        HBITMAP bitmap_{};
        int width_{}, height_{};
    };
}
