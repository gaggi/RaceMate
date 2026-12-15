// Only the "More fonts" dialog enumerates the system collection. The preview
// uses the same GDI faces as the overlays without changing a layout on Cancel.
struct FontPicker {
    std::vector<std::wstring> installed;
    std::wstring selected;
    bool usable=false;

    static int CALLBACK AddFamily(const LOGFONTW* font,const TEXTMETRICW*,DWORD type,LPARAM data) {
        if((type&TRUETYPE_FONTTYPE) && font->lfCharSet!=SYMBOL_CHARSET && font->lfFaceName[0]!=L'@')
            reinterpret_cast<FontPicker*>(data)->installed.emplace_back(font->lfFaceName);
        return 1;
    }
    void Enumerate(HWND window) {
        HDC dc=GetDC(window); LOGFONTW query{}; query.lfCharSet=DEFAULT_CHARSET;
        EnumFontFamiliesExW(dc,&query,AddFamily,reinterpret_cast<LPARAM>(this),0);
        ReleaseDC(window,dc);
        std::sort(installed.begin(),installed.end(),[](const auto& a,const auto& b){return _wcsicmp(a.c_str(),b.c_str())<0;});
        installed.erase(std::unique(installed.begin(),installed.end()),installed.end());
    }
    void Select(HWND window) {
        const auto list=GetDlgItem(window,232);
        const int row=ListBox_GetCurSel(list);
        wchar_t name[LF_FACESIZE]{};
        if(row!=LB_ERR) ListBox_GetText(list,row,name);
        selected=name;
        usable=!selected.empty() && CheckOverlayFace(name);
        EnableWindow(GetDlgItem(window,IDOK),usable);
        SetDlgItemTextW(window,233,selected.empty()?L"No matching fonts":usable?name:L"This font cannot display overlay text and numbers.");
        InvalidateRect(GetDlgItem(window,234),nullptr,FALSE);
    }
    void Filter(HWND window) {
        wchar_t search[LF_FACESIZE]{}; GetDlgItemTextW(window,231,search,LF_FACESIZE);
        const auto list=GetDlgItem(window,232);
        SendMessageW(list,WM_SETREDRAW,FALSE,0);
        ListBox_ResetContent(list);
        int match=0;
        for(const auto& name:installed) {
            if(*search && !StrStrIW(name.c_str(),search)) continue;
            const int row=ListBox_AddString(list,name.c_str());
            if(name==selected) match=row;
        }
        ListBox_SetCurSel(list,match);
        SendMessageW(list,WM_SETREDRAW,TRUE,0); InvalidateRect(list,nullptr,TRUE);
        Select(window);
    }
    void Paint(const DRAWITEMSTRUCT& item) const {
        HDC dc=item.hDC; RECT r=item.rcItem;
        const int saved=SaveDC(dc);
        SetDCBrushColor(dc,Ink::Panel); FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        if(usable) {
            SetBkMode(dc,TRANSPARENT);
            const int dpi=GetDpiForWindow(item.hwndItem);
            auto line=[&](const wchar_t* text,int size,int weight,COLORREF color,RECT area) {
                HFONT font=CreateOverlayFace(selected.c_str(),MulDiv(size,dpi,96),weight);
                auto old=SelectObject(dc,font); SetTextColor(dc,color);
                DrawTextW(dc,text,-1,&area,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
                SelectObject(dc,old); DeleteObject(font);
            };
            const LONG split=(r.top+r.bottom)/2;
            line(L"P1   #27   Max Bauer    +0.147",14,FW_NORMAL,Ink::White,{r.left,r.top,r.right,split});
            line(L"1:48.325     ABS   SLIP",22,FW_SEMIBOLD,Ink::Accent,{r.left,split,r.right,r.bottom});
        }
        RestoreDC(dc,saved);
    }
    static INT_PTR CALLBACK Dialog(HWND window,UINT message,WPARAM wp,LPARAM lp) {
        if(message==WM_INITDIALOG) {
            auto& picker=*reinterpret_cast<FontPicker*>(lp);
            SetWindowLongPtrW(window,DWLP_USER,lp);
            UiTheme::StyleFrame(window); UiTheme::Apply(window);
            SendDlgItemMessageW(window,231,EM_SETLIMITTEXT,LF_FACESIZE-1,0);
            picker.Enumerate(window); picker.Filter(window);
            return TRUE;
        }
        auto* picker=reinterpret_cast<FontPicker*>(GetWindowLongPtrW(window,DWLP_USER));
        if(!picker) return FALSE;
        if(message==WM_DRAWITEM && wp==234) { picker->Paint(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)); return TRUE; }
        if(message==WM_COMMAND) {
            const int id=LOWORD(wp),code=HIWORD(wp);
            if(id==231 && code==EN_CHANGE) { picker->Filter(window); return TRUE; }
            if(id==232 && code==LBN_SELCHANGE) { picker->Select(window); return TRUE; }
            if(id==IDOK || (id==232 && code==LBN_DBLCLK)) { if(picker->usable) EndDialog(window,IDOK); return TRUE; }
            if(id==IDCANCEL) { EndDialog(window,IDCANCEL); return TRUE; }
        }
        return FALSE;
    }
};

RowList::Row FontRow(int id,bool global) {
    RowList::Row row;
    const int chosen=id<0?app.defaultFont:id;
    const auto& face=overlayFonts->faces[chosen];
    row.title=global?L"Default overlay font":L"Font";
    row.button=id<0?L"Default":face.name;
    if(face.available) {
        row.detail=(id<0?face.name+L"    ":L"")+L"RaceMate    #27    1:48.325    +0.147";
        row.detailFont=overlayFonts->Sample(chosen,GetDpiForWindow(app.main));
    } else row.detail=face.name+L" unavailable on this PC. Using Segoe UI.";
    return row;
}
template<class Choose> int PickFont(int current,bool global,Choose choose) {
    const auto& face=overlayFonts->faces[current<0?app.defaultFont:current];
    std::vector<std::wstring> names;
    int checked=-1;
    if(!global) {
        names.push_back(L"Default ("+overlayFonts->faces[app.defaultFont].name+L")");
        if(current<0) checked=0;
        names.emplace_back();
    }
    for(const auto name:RecommendedFonts) {
        if(current>=0 && !_wcsicmp(face.name.c_str(),name)) checked=static_cast<int>(names.size());
        names.emplace_back(name);
    }
    if(checked<0) { checked=static_cast<int>(names.size()); names.push_back(face.name); }
    names.emplace_back(); names.emplace_back(L"More fonts\u2026");
    const int picked=choose(names,checked);
    if(picked<0 || picked>=static_cast<int>(names.size()) || names[picked].empty()) return current;
    if(!global && picked==0) return -1;
    if(picked!=static_cast<int>(names.size())-1) return overlayFonts->Id(names[picked].c_str());
    FontPicker picker; picker.selected=face.name;
    if(DialogBoxParamW(app.instance,MAKEINTRESOURCEW(230),app.main,FontPicker::Dialog,reinterpret_cast<LPARAM>(&picker))!=IDOK) return current;
    return overlayFonts->Id(picker.selected.c_str());
}

INT_PTR CALLBACK FontLicenses(HWND window,UINT message,WPARAM wp,LPARAM) {
    if(message==WM_INITDIALOG) {
        UiTheme::StyleFrame(window); UiTheme::Apply(window);
        std::wstring text;
        for(int i=0;i<3;++i) {
            FontResource resource(211+i);
            if(!resource.data) continue;
            text+=RecommendedFonts[FirstEmbeddedFont+i]; text+=L"\r\n\r\n";
            for(wchar_t c:Wide(std::string(static_cast<const char*>(resource.data),resource.size))) {
                if(c==L'\n') text+=L'\r';
                if(c!=L'\r') text+=c;
            }
            text+=L"\r\n\r\n";
        }
        SetDlgItemTextW(window,221,text.c_str());
        SendDlgItemMessageW(window,221,EM_SETSEL,0,0);
        SetFocus(GetDlgItem(window,IDOK));
        return FALSE;
    }
    if(message==WM_COMMAND && (LOWORD(wp)==IDOK || LOWORD(wp)==IDCANCEL)) { EndDialog(window,LOWORD(wp)); return TRUE; }
    return FALSE;
}
