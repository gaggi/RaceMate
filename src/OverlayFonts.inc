// Font IDs are process-local. Profiles and exported layouts keep family names,
// including a missing family when a layout is opened on another PC.
constexpr const wchar_t* RecommendedFonts[]={
    L"Segoe UI", L"Bahnschrift", L"Arial", L"Tahoma", L"Trebuchet MS", L"Consolas",
    L"Roboto Condensed", L"Rajdhani", L"Barlow Condensed"
};
constexpr int FirstEmbeddedFont=6;
struct FontResource {
    void* data=nullptr;
    DWORD size=0;
    explicit FontResource(int id) {
        if(auto resource=FindResourceW(app.instance,MAKEINTRESOURCEW(id),RT_RCDATA)) {
            size=SizeofResource(app.instance,resource);
            data=LockResource(LoadResource(app.instance,resource));
        }
    }
};
HFONT CreateOverlayFace(const wchar_t* name,int pixels,int weight) {
    return CreateFontW(-pixels,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,name);
}
// Reject substitutions and symbol-only fonts. GDI can return a valid handle
// for a family that is not installed.
struct FontWidths { int time=0, leader=0, number=0; };
bool CheckOverlayFace(const wchar_t* name,FontWidths* widths=nullptr) {
    HDC dc=CreateCompatibleDC(nullptr);
    auto font=CreateOverlayFace(name,14,FW_NORMAL);
    auto old=SelectObject(dc,font);
    wchar_t actual[LF_FACESIZE]{};
    constexpr wchar_t sample[]=L"AZaz0123456789.:+-";
    WORD glyphs[std::size(sample)-1]{};
    const bool valid=old && GetTextFaceW(dc,LF_FACESIZE,actual) && !_wcsicmp(actual,name) &&
        GetGlyphIndicesW(dc,sample,static_cast<int>(std::size(glyphs)),glyphs,GGI_MARK_NONEXISTING_GLYPHS)!=GDI_ERROR &&
        std::find(std::begin(glyphs),std::end(glyphs),0xffff)==std::end(glyphs);
    if(valid && widths) {
        auto measure=[dc](const wchar_t* text) {
            SIZE size{}; GetTextExtentPoint32W(dc,text,static_cast<int>(wcslen(text)),&size);
            return static_cast<int>(size.cx)+10; // 8 px gap plus rounding at fractional scale.
        };
        widths->time=measure(L"8:88.888");
        widths->leader=measure(L"LEADER");
        if(HFONT bold=CreateOverlayFace(name,14,FW_SEMIBOLD)) {
            SelectObject(dc,bold); widths->number=measure(L"#888"); SelectObject(dc,font); DeleteObject(bold);
        }
    }
    if(old) SelectObject(dc,old);
    DeleteObject(font); DeleteDC(dc);
    return valid;
}
struct OverlayFontStore {
    struct Face {
        std::wstring name;
        bool available=false;
        FontWidths widths;
        std::unique_ptr<Gdiplus::FontFamily> family;
    };
    std::array<HANDLE,5> embedded{};
    std::unique_ptr<Gdiplus::PrivateFontCollection> collection;
    std::deque<Face> faces;
    std::map<std::pair<int,int>,HFONT> samples;
    OverlayFontStore() { Id(RecommendedFonts[0]); }
    ~OverlayFontStore() {
        for(const auto& item:samples) DeleteObject(item.second);
        faces.clear(); collection.reset();
        for(auto handle:embedded) if(handle) RemoveFontMemResourceEx(handle);
    }
    void LoadEmbedded() {
        if(collection) return;
        collection=std::make_unique<Gdiplus::PrivateFontCollection>();
        for(int i=0;i<static_cast<int>(embedded.size());++i) {
            FontResource resource(201+i);
            if(!resource.data) continue;
            DWORD count=0;
            embedded[i]=AddFontMemResourceEx(resource.data,resource.size,nullptr,&count);
            collection->AddMemoryFont(resource.data,static_cast<INT>(resource.size));
        }
    }
    int Id(const wchar_t* name) {
        for(int i=0;i<static_cast<int>(faces.size());++i)
            if(!_wcsicmp(faces[i].name.c_str(),name)) return i;
        bool bundled=false;
        for(size_t i=FirstEmbeddedFont;i<std::size(RecommendedFonts);++i)
            if(!_wcsicmp(name,RecommendedFonts[i])) bundled=true;
        if(bundled) LoadEmbedded();
        auto& face=faces.emplace_back();
        face.name=name;
        // Keep existing default layout dimensions exactly as they were.
        face.available=CheckOverlayFace(name,faces.size()==1?nullptr:&face.widths);
        if(face.available || faces.size()==1) {
            face.family=std::make_unique<Gdiplus::FontFamily>(name,bundled?collection.get():nullptr);
            if(face.family->GetLastStatus()!=Gdiplus::Ok ||
                !face.family->GetEmHeight(Gdiplus::FontStyleRegular) ||
                !face.family->GetEmHeight(Gdiplus::FontStyleBold)) face.family.reset();
        }
        return static_cast<int>(faces.size())-1;
    }
    HFONT Sample(int id,int dpi) {
        auto& font=samples[{id,dpi}];
        if(!font) font=CreateOverlayFace(faces[id].name.c_str(),MulDiv(15,dpi,96),FW_NORMAL);
        return font;
    }
};
// Owned by wWinMain, within the lifetime of GDI+.
OverlayFontStore* overlayFonts=nullptr;
int ReadFont(const wchar_t* section,const wchar_t* key,int fallback) {
    wchar_t name[LF_FACESIZE+1]{};
    const DWORD n=GetPrivateProfileStringW(section,key,L"",name,LF_FACESIZE+1,app.config.c_str());
    if(!n || n>=LF_FACESIZE || name[0]==L'@' || !_wcsicmp(name,L"Default")) return fallback;
    return overlayFonts->Id(name);
}
int OverlayFont(const Overlay& o) {
    const int id=o.place.font<0?app.defaultFont:o.place.font;
    return overlayFonts->faces[id].available?id:0;
}
HFONT MakeOverlayFont(int id,int pixels,int weight) {
    return CreateOverlayFace(overlayFonts->faces[id].name.c_str(),pixels,weight);
}
const Gdiplus::FontFamily& MapFontFamily(const Overlay& o) {
    const auto& family=overlayFonts->faces[OverlayFont(o)].family;
    if(family) return *family;
    const auto& fallback=overlayFonts->faces.front().family;
    return fallback?*fallback:*Gdiplus::FontFamily::GenericSansSerif();
}
