#pragma once

#include "DragMotion.h"
#include "UiTheme.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <windows.h>
#include <windowsx.h>

// The six dots beside an entry of two lists shown next to each other, as child of the RowList that holds them.
// Dragging moves the entry within its list or to the other one; so do the arrow keys. While dragged, the entry follows
// the mouse and the others slide aside: pictures of them on a window above the controls. Esc puts it back.
// The page receives WM_COMMAND with the grip's id, kMoved and, as lParam, the target: side * 100 + place.
class DragGrip
{
public:
    static constexpr WORD kMoved = 0x7F01;
    static constexpr int Width = 20, Height = 24, Pitch = 34; // DIPs; Pitch is the distance between two entries.

    static HWND Create(HINSTANCE instance, HWND list, int id, const std::wstring& name, int side, int index, std::array<int, 2> counts, int sidePitch)
    {
        WNDCLASSW type{};
        if (!GetClassInfoW(instance, kClass, &type))
        {
            type.lpfnWndProc = Proc; type.hInstance = instance; type.lpszClassName = kClass;
            type.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
            RegisterClassW(&type);
        }
        auto grip = std::make_unique<DragGrip>();
        grip->side_ = side; grip->index_ = index; grip->counts_ = counts; grip->sidePitch_ = sidePitch;
        const HWND window = CreateWindowExW(0, kClass, name.c_str(), WS_CHILD | WS_CLIPSIBLINGS | WS_TABSTOP, 0, 0, 10, 10, list,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, grip.get());
        if (window) grip.release(); // Freed in WM_NCDESTROY.
        return window;
    }

private:
    static constexpr wchar_t kClass[] = L"RaceMateDragGrip";

    int Scale(int value) const { return MulDiv(value, static_cast<int>(GetDpiForWindow(window_)), 96); }

    bool Changes(std::pair<int, int> target) const { return target.first != side_ || (target.second != index_ && target.second != index_ + 1); }
    void Move(std::pair<int, int> target) const
    {
        // Posted: the page replaces its controls, this one among them.
        if (Changes(target)) PostMessageW(GetParent(GetParent(window_)), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(window_), kMoved), target.first * 100 + target.second);
    }
    struct Entry { int side{}, index{}; DragMotion::Picture picture; double x{}, y{}; };
    int ColumnX(int side) const { return Scale(2) + side * Scale(sidePitch_); }

    void BeginDrag()
    {
        const HWND list = GetParent(window_);
        RECT own{}, client{};
        GetWindowRect(window_, &own);
        MapWindowPoints(nullptr, list, reinterpret_cast<POINT*>(&own), 2);
        GetClientRect(list, &client);
        // The stage covers both lists with the buttons below them. An entry's picture starts 4 DIPs above and left of its grip.
        const int row = Scale(Pitch), left = own.left - side_ * Scale(sidePitch_) - Scale(6), top = own.top - index_ * row - Scale(4);
        entries_.clear();
        for (int side = 0; side < 2; ++side)
            for (int index = 0; index < counts_[side]; ++index)
            {
                const int x = ColumnX(side), y = index * row;
                entries_.push_back({side, index, DragMotion::Picture(list, {left + x, top + y, left + x + Scale(sidePitch_ - 20), top + y + Scale(Pitch - 2)}),
                    static_cast<double>(x), static_cast<double>(y)});
            }
        dragging_ = true; settling_ = commit_ = posted_ = false; slot_ = {side_, index_};
        stage_ = CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD | WS_CLIPSIBLINGS | SS_OWNERDRAW, left, top,
            std::min<int>(2 * Scale(sidePitch_), client.right - Scale(2) - left), (std::max(counts_[0], counts_[1]) + 1) * row + Scale(4), list, nullptr, nullptr, nullptr);
        if (stage_)
        {
            SetWindowSubclass(stage_, StageProc, 1, reinterpret_cast<DWORD_PTR>(this));
            SetWindowPos(stage_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        clock_.Start();
        SetTimer(window_, DragMotion::Timer, DragMotion::Interval, nullptr);
    }
    void EndDrag()
    {
        KillTimer(window_, DragMotion::Timer);
        dragging_ = settling_ = false;
        if (stage_) DestroyWindow(stage_);
        stage_ = nullptr;
        entries_.clear();
    }
    // The entry was let go: it slides to its new place, or back.
    void Settle(bool commit)
    {
        settling_ = true; commit_ = commit;
        if (!commit) slot_ = {side_, index_};
        if (GetCapture() == window_) ReleaseCapture();
    }
    // One step of the drag: finds the slot under the entry and moves every entry on.
    void StepDrag()
    {
        // The page has not replaced its controls, so nothing changed.
        if (posted_) { EndDrag(); return; }
        const int row = Scale(Pitch);
        const auto dragged = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& entry) { return entry.side == side_ && entry.index == index_; });
        if (dragged == entries_.end()) { EndDrag(); return; }
        bool moved = false;
        if (!settling_)
        {
            const int most = std::max(counts_[0], counts_[1]);
            const double x = std::clamp(ColumnX(side_) + mouse_.x - start_.x, 0L + ColumnX(0), 0L + ColumnX(1));
            const double y = std::clamp(index_ * row + mouse_.y - start_.y, 0L, 0L + most * row);
            moved = x != dragged->x || y != dragged->y;
            dragged->x = x; dragged->y = y;
            const int side = x >= (ColumnX(0) + ColumnX(1)) / 2 ? 1 : 0;
            slot_ = {side, std::clamp(static_cast<int>(y + row / 2) / row, 0, side == side_ ? counts_[side] - 1 : counts_[side])};
        }
        const double share = clock_.Share();
        for (auto& entry : entries_)
        {
            const bool own = &entry == &*dragged;
            if (own && !settling_) continue;
            int place = own ? slot_.second : entry.index;
            if (!own)
            {
                if (entry.side == side_ && entry.index > index_) --place;
                if (entry.side == slot_.first && place >= slot_.second) ++place;
            }
            moved = DragMotion::Approach(entry.x, ColumnX(own ? slot_.first : entry.side), share) || moved;
            moved = DragMotion::Approach(entry.y, place * row, share) || moved;
        }
        if (moved) { if (stage_) InvalidateRect(stage_, nullptr, FALSE); return; }
        if (!settling_) return;
        const std::pair<int, int> target{slot_.first, slot_.second + (slot_.first == side_ && slot_.second > index_ ? 1 : 0)};
        if (!commit_ || !Changes(target)) { EndDrag(); return; }
        // The stage stays until the page has replaced the controls below it, this one among them.
        Move(target);
        posted_ = true;
        SetTimer(window_, DragMotion::Timer, 300, nullptr);
    }
    void PaintStage(HDC target) const
    {
        RECT client{};
        GetClientRect(stage_, &client);
        const HDC dc = CreateCompatibleDC(target);
        const HBITMAP bitmap = CreateCompatibleBitmap(target, std::max<LONG>(1, client.right), std::max<LONG>(1, client.bottom));
        const auto oldBitmap = SelectObject(dc, bitmap);
        FillRect(dc, &client, UiTheme::SurfaceBrush());
        const auto frame = [&](int x, int y, HBRUSH brush, COLORREF color)
        {
            const HPEN pen = CreatePen(PS_SOLID, 1, color);
            const auto oldPen = SelectObject(dc, pen);
            const auto oldBrush = SelectObject(dc, brush);
            RoundRect(dc, x, y, x + Scale(sidePitch_ - 20), y + Scale(Pitch - 2), Scale(8), Scale(8));
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        };
        const Entry* dragged = nullptr;
        frame(ColumnX(slot_.first), slot_.second * Scale(Pitch), UiTheme::BackgroundBrush(), UiTheme::Background); // The gap.
        for (const auto& entry : entries_)
        {
            if (entry.side == side_ && entry.index == index_) dragged = &entry;
            else entry.picture.Draw(dc, static_cast<int>(std::lround(entry.x)), static_cast<int>(std::lround(entry.y)));
        }
        if (dragged)
        {
            const int x = static_cast<int>(std::lround(dragged->x)), y = static_cast<int>(std::lround(dragged->y));
            dragged->picture.Draw(dc, x, y);
            frame(x, y, static_cast<HBRUSH>(GetStockObject(NULL_BRUSH)), UiTheme::Colors.accent);
        }
        BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, oldBitmap);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
    static LRESULT CALLBACK StageProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR grip)
    {
        const auto* self = reinterpret_cast<const DragGrip*>(grip);
        if (message == WM_ERASEBKGND) return 1;
        if (message == WM_PAINT)
        {
            PAINTSTRUCT paint{};
            self->PaintStage(BeginPaint(window, &paint));
            EndPaint(window, &paint);
            return 0;
        }
        if (message == WM_PRINTCLIENT) { self->PaintStage(reinterpret_cast<HDC>(wParam)); return 0; }
        if (message == WM_NCDESTROY) RemoveWindowSubclass(window, StageProc, id);
        return DefSubclassProc(window, message, wParam, lParam);
    }
    void Paint(HDC dc) const
    {
        RECT client{};
        GetClientRect(window_, &client);
        FillRect(dc, &client, UiTheme::SurfaceBrush());
        const HBRUSH brush = CreateSolidBrush(hover_ || dragging_ ? UiTheme::Colors.strong : UiTheme::Colors.faint);
        const auto oldBrush = SelectObject(dc, brush);
        const auto oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
        const int dot = std::max(2, Scale(3)), gap = Scale(5);
        const int x0 = client.right / 2 - (dot + gap) / 2, y0 = client.bottom / 2 - dot / 2 - gap;
        for (int across = 0; across < 2; ++across)
            for (int down = 0; down < 3; ++down)
                Ellipse(dc, x0 + across * gap, y0 + down * gap, x0 + across * gap + dot + 1, y0 + down * gap + dot + 1);
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        DeleteObject(brush);
        if (GetFocus() == window_)
        {
            SetTextColor(dc, UiTheme::Text);
            SetBkColor(dc, UiTheme::Surface);
            DrawFocusRect(dc, &client);
        }
    }
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT paint{}; Paint(BeginPaint(window_, &paint)); EndPaint(window_, &paint); return 0; }
        case WM_PRINTCLIENT: Paint(reinterpret_cast<HDC>(wParam)); return 0;
        case WM_GETDLGCODE: return dragging_ ? DLGC_WANTALLKEYS : DLGC_WANTARROWS;
        case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(window_, nullptr, FALSE); return 0;
        case WM_KEYDOWN:
            if (dragging_)
            {
                if (wParam == VK_ESCAPE && !settling_) Settle(false);
                return 0;
            }
            if (wParam == VK_UP && index_ > 0) Move({side_, index_ - 1});
            else if (wParam == VK_DOWN && index_ + 1 < counts_[side_]) Move({side_, index_ + 2});
            else if (wParam == VK_RIGHT && side_ == 0) Move({1, std::min(index_, counts_[1])});
            else if (wParam == VK_LEFT && side_ == 1) Move({0, std::min(index_, counts_[0])});
            else break;
            return 0;
        case WM_TIMER:
            if (wParam != DragMotion::Timer) break;
            if (dragging_) StepDrag();
            return 0;
        case WM_MOUSEWHEEL:
            if (dragging_) return 0; // The pictures stand still over the list.
            break;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            if (dragging_) return 0; // Still settling, a moment.
            SetFocus(window_); SetCapture(window_);
            start_ = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            return 0;
        case WM_MOUSEMOVE:
        {
            const int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
            if (GetCapture() == window_)
            {
                mouse_ = {x, y};
                if (!dragging_ && std::max(std::abs(x - start_.x), std::abs(y - start_.y)) >= Scale(4)) BeginDrag();
            }
            else if (!hover_)
            {
                hover_ = true;
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
                TrackMouseEvent(&track);
                InvalidateRect(window_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE: hover_ = false; InvalidateRect(window_, nullptr, FALSE); return 0;
        case WM_LBUTTONUP:
            if (dragging_ && !settling_)
            {
                mouse_ = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                StepDrag(); // The slot under the last position.
                Settle(true);
            }
            else if (GetCapture() == window_) ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED: if (dragging_ && !settling_) Settle(false); return 0;
        case WM_DESTROY: EndDrag(); break;
        }
        return DefWindowProcW(window_, message, wParam, lParam);
    }
    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        auto* self = reinterpret_cast<DragGrip*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE)
        {
            self = static_cast<DragGrip*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            self->window_ = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window, message, wParam, lParam);
        if (message == WM_NCDESTROY)
        {
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            delete self;
            return DefWindowProcW(window, message, wParam, lParam);
        }
        return self->Handle(message, wParam, lParam);
    }

    HWND window_{}, stage_{};
    int side_{}, index_{}, sidePitch_{};
    std::array<int, 2> counts_{};
    POINT start_{}, mouse_{};
    std::pair<int, int> slot_{}; // The side and place the dragged entry would take.
    std::vector<Entry> entries_;
    DragMotion::Clock clock_;
    // Let go, it settles, for good or back; then the page has been told.
    bool dragging_{}, settling_{}, commit_{}, posted_{}, hover_{};
};
