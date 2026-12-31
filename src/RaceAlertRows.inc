// Both pages edit the selected instance. The editor example never becomes a live alert.
RowList::Row RaceAlertRow(const Overlay& o,int type) {
    constexpr const wchar_t* details[]={
        L"Count cars closing from one faster class within 5 seconds behind.",
        L"Time gained or lost to each class rival after both of you pass or are passed by the same car.",
        L"Show the distance to the nearest unusually slow car ahead within 350 m."
    };
    RowList::Row row;
    row.title=AlertTitles[type]; row.detail=details[type]; row.toggle=o.alerts[type]?1:0;
    const bool live=!app.preview && !o.editorPreview && (LayoutLive(o.layout) || Driving());
    row.button=live?L"Live":o.alertSample==type && o.alerts[type]?L"Reset":L"Preview";
    row.buttonEnabled=!live && o.alerts[type];
    return row;
}
void SetRaceAlert(Overlay& o,int type,int code,bool on) {
    if(!SupportsRaceAlert(o.kind,type)) return;
    if(code==RowList::kToggled) {
        o.alerts[type]=on;
        o.alertSample=type;
        SettingChanged();
    } else if(code==RowList::kButton && o.alerts[type]) {
        o.alertSample=o.alertSample==type?-1:type;
        UpdateOverlays();
    }
}
