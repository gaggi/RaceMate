#pragma once

#include "DragGrip.h"
#include "RowList.h"
#include "UiTheme.h"

#include <algorithm>
#include <cwchar>
#include <string>
#include <vector>
#include <windows.h>
#include <commctrl.h>

// Native controls inside the expanded area of one RowList row. Positions are in
// DIPs relative to that area; call Position() on RowList::kLayoutChanged. The
// controls are children of the list, which passes their WM_COMMAND on unchanged.
class RowEditors
{
public:
    void Attach(RowList& list, HINSTANCE instance, HFONT font)
    {
        list_ = &list;
        instance_ = instance;
        font_ = font;
    }

    bool Empty() const noexcept { return editors_.empty(); }
    int Row() const noexcept { return row_; }

    // Starts a new set of controls for `row`, removing the previous ones.
    void Begin(int row)
    {
        Clear();
        row_ = row;
    }

    void Clear()
    {
        for (const auto& editor : editors_) DestroyWindow(editor.control);
        editors_.clear();
        row_ = -1;
    }

    // width <= 0 stretches the control to the right edge, keeping -width DIPs free.
    HWND Add(const wchar_t* className, const wchar_t* text, DWORD style, int id, int x, int y, int width, int height = 24)
    {
        const HWND control = CreateWindowExW(0, className, text, WS_CHILD | WS_CLIPSIBLINGS | style, 0, 0, 10, 10, list_->Handle(),
            id == 0 ? nullptr : reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        if (_wcsicmp(className, L"EDIT") == 0 && !(style & ES_MULTILINE)) UiTheme::StyleTextInput(control);
        UiTheme::StyleControl(control);
        if (_wcsicmp(className, L"EDIT") == 0 && (style & ES_MULTILINE))
            SetWindowLongPtrW(control, GWL_EXSTYLE, GetWindowLongPtrW(control, GWL_EXSTYLE) | WS_EX_CLIENTEDGE);
        editors_.push_back({control, x, y, width, height});
        return control;
    }

    HWND Label(const wchar_t* text, int x, int y, int width)
    {
        return Add(L"STATIC", text, SS_CENTERIMAGE | SS_ENDELLIPSIS, 0, x, y, width);
    }

    HWND Edit(int id, const std::wstring& text, int x, int y, int width)
    {
        return Add(L"EDIT", text.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, id, x, y, width);
    }

    HWND Check(int id, const wchar_t* text, bool checked, int x, int y, int width)
    {
        const HWND box = Add(L"BUTTON", text, WS_TABSTOP | BS_AUTOCHECKBOX, id, x, y, width);
        SendMessageW(box, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
        return box;
    }

    // Checkboxes stand below each other: where the next one goes, and the row's expandHeight for so many.
    static constexpr int CheckY(int index) { return 10 + 28 * index; }
    static constexpr int ChecksHeight(int count) { return CheckY(count) + 10; }

    HWND Combo(int id, const std::vector<std::wstring>& items, int selected, int x, int y, int width)
    {
        const HWND combo = Add(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, id, x, y, width, 300);
        for (const auto& item : items) SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
        SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(std::max(0, selected)), 0);
        return combo;
    }

    HWND Button(int id, const wchar_t* text, int x, int y, int width)
    {
        return Add(L"BUTTON", text, WS_TABSTOP | BS_PUSHBUTTON, id, x, y, width, 28);
    }

    // A square button for one symbol, as high as the control beside it. That height follows the font, not the DIPs here.
    HWND SquareButton(int id, const wchar_t* text, HWND beside, int x, int y)
    {
        const HWND button = Button(id, text, x, y, 24);
        editors_.back().beside = beside;
        return button;
    }

    HWND Grip(int id, const std::wstring& name, int side, int index, std::array<int, 2> counts, int sidePitch, int x, int y)
    {
        const HWND grip = DragGrip::Create(instance_, list_->Handle(), id, name, side, index, counts, sidePitch);
        if (grip) editors_.push_back({grip, x, y, DragGrip::Width, DragGrip::Height});
        return grip;
    }

    HWND Get(int id) const { return GetDlgItem(list_->Handle(), id); }

    std::wstring Text(int id) const
    {
        wchar_t text[4096]{};
        GetDlgItemTextW(list_->Handle(), id, text, static_cast<int>(std::size(text)));
        return text;
    }

    bool Checked(int id) const { return SendMessageW(Get(id), BM_GETCHECK, 0, 0) == BST_CHECKED; }
    int Selection(int id) const { return static_cast<int>(SendMessageW(Get(id), CB_GETCURSEL, 0, 0)); }

    // Moves the controls to the row's current place and shows them. While the row is
    // collapsed (for example between SetRows and Begin for another row) they stay
    // hidden; otherwise they would flash at the top of the list.
    void Position()
    {
        if (editors_.empty()) return;
        const RECT area = list_->ExpansionRect(row_);
        if (IsRectEmpty(&area))
        {
            for (const auto& editor : editors_) ShowWindow(editor.control, SW_HIDE);
            return;
        }
        const UINT dpi = GetDpiForWindow(list_->Handle());
        const auto scale = [dpi](int value) { return MulDiv(value, static_cast<int>(dpi), 96); };
        const int width = MulDiv(area.right - area.left, 96, static_cast<int>(dpi));
        for (const auto& editor : editors_)
        {
            if (editor.beside)
            {
                // Windows draws a button one pixel smaller than its window on each side.
                RECT beside{};
                GetWindowRect(editor.beside, &beside);
                const int size = static_cast<int>(beside.bottom - beside.top) + 2;
                SetWindowPos(editor.control, nullptr, area.left + scale(editor.x), area.top + scale(editor.y) - 1, size, size,
                    SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
                InvalidateRect(editor.control, nullptr, TRUE);
                ShowWindow(editor.control, SW_SHOW);
                continue;
            }
            const int controlWidth = editor.width > 0 ? editor.width : std::max(40, width - editor.x + editor.width);
            // Painted anew at the new place: letting Windows copy their old pixels along left a neighbour's text in
            // a label after a big scroll step, such as the mouse wheel's.
            SetWindowPos(editor.control, nullptr, area.left + scale(editor.x), area.top + scale(editor.y), scale(controlWidth),
                scale(editor.height), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
            InvalidateRect(editor.control, nullptr, TRUE);
            ShowWindow(editor.control, SW_SHOW);
        }
    }

private:
    struct Editor
    {
        HWND control{};
        int x{};
        int y{};
        int width{};
        int height{};
        HWND beside{}; // A square button takes its size from this control.
    };

    RowList* list_{};
    HINSTANCE instance_{};
    HFONT font_{};
    std::vector<Editor> editors_;
    int row_{-1};
};
