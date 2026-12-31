#include "TrackMapLoader.h"
#include <windows.h>
#include <winhttp.h>
#include <fstream>
#include <memory>
#include <chrono>

namespace rm::trackmap {
namespace {
constexpr size_t MaxBytes=1024*1024;
struct Close { void operator()(void* h) const { if(h) WinHttpCloseHandle(h); } };
using Handle=std::unique_ptr<void,Close>;
std::string Read(const std::filesystem::path& file) {
    std::error_code error; const auto size=std::filesystem::file_size(file,error);
    if(error || size==0 || size>MaxBytes) return {};
    std::ifstream stream(file,std::ios::binary); std::string data(static_cast<size_t>(size),'\0');
    return stream.read(data.data(),static_cast<std::streamsize>(data.size()))?data:std::string{};
}
bool Write(const std::filesystem::path& file,const std::string& bytes) {
    const auto temp=file.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetCurrentThreadId())+L".tmp";
    std::ofstream stream(temp,std::ios::binary|std::ios::trunc); stream.write(bytes.data(),static_cast<std::streamsize>(bytes.size())); stream.close();
    const bool ok=stream.good() && MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if(!ok) DeleteFileW(temp.c_str());
    return ok;
}
std::string Download(HINTERNET connection,const std::wstring& path,const std::atomic_bool& cancelled,ULONGLONG deadline) {
    if(cancelled || GetTickCount64()>deadline) return {};
    Handle request(WinHttpOpenRequest(connection,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    if(!request) return {};
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER; WinHttpSetOption(request.get(),WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect));
    if(!WinHttpSendRequest(request.get(),WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0) || !WinHttpReceiveResponse(request.get(),nullptr)) return {};
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX) || status!=200) return {};
    std::string result; char buffer[16384]; DWORD read=0;
    while(!cancelled && GetTickCount64()<=deadline) {
        if(!WinHttpReadData(request.get(),buffer,sizeof(buffer),&read)) return {};
        if(!read) return result;
        if(result.size()+read>MaxBytes) return {};
        result.append(buffer,read);
    }
    return {};
}
}
Loaded Load(const Source& source,const std::filesystem::path& cache,const std::atomic_bool& cancelled,bool labels) {
    if(cancelled) { Loaded result; result.map.error="Cancelled"; return result; }
    const auto directory=cache/std::to_wstring(source.id);
    // The marker can select a generated candidate, never supply a download URL.
    const auto marker=Read(directory/L"source.txt");
    const bool useAlternate=!source.alternate.empty() && marker==source.alternate+"\n";
    auto folder=useAlternate?source.alternate:source.folder;
    auto identity=folder+"\n";
    Loaded loaded;
    const bool sameSource=marker==identity;
    const auto turns=sameSource && labels?Read(directory/L"turns.svg"):std::string{};
    // An attempt for optional files within six hours is not repeated.
    auto recentAttempt=[&](const wchar_t* name) {
        std::error_code error; const auto attempt=std::filesystem::last_write_time(directory/name,error);
        return !error && Read(directory/name)==identity && std::filesystem::file_time_type::clock::now()-attempt<std::chrono::hours(6);
    };
    auto prepareCached=[&](const std::string& labelsText) {
        return Prepare(Read(directory/L"active.svg"),Read(directory/L"start-finish.svg"),Read(directory/L"pitroad.svg"),labelsText,Read(directory/L"background.svg"),Read(directory/L"inactive.svg"));
    };
    // Caches from before the background and other-configuration layers get them once; not every track has them.
    const bool layersMissing=Read(directory/L"layers-attempt.txt")!=identity;
    if(sameSource) {
        loaded.map=prepareCached(turns);
        if(loaded.map) {
            loaded.track=TrackFolder(folder);
            loaded.fromCache=loaded.cached=true;
            const bool labelsDone=!labels || !loaded.map.geometry.labels.empty() || recentAttempt(L"turns-attempt.txt");
            if(labelsDone && !layersMissing) return loaded;
        }
    }
    Handle session(WinHttpOpen(L"RaceMate/TrackMapPrototype",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(session) WinHttpSetTimeouts(session.get(),4000,4000,5000,5000);
    Handle connection(session?WinHttpConnect(session.get(),L"members-assets.iracing.com",INTERNET_DEFAULT_HTTPS_PORT,0):nullptr);
    if(!connection || cancelled) {
        if(!loaded.map) loaded.map.error="Could not connect to the official SVG server";
        return loaded;
    }
    std::wstring prefix(folder.begin(),folder.end());
    const auto deadline=GetTickCount64()+20000;
    if(loaded.fromCache) {
        // Upgrade old caches on the worker. Optional files never discard a valid map.
        if(layersMissing) {
            for(const wchar_t* name:{L"background.svg",L"inactive.svg"}) {
                const auto text=Download(connection.get(),prefix+L"/"+name,cancelled,deadline);
                if(cancelled) return loaded;
                if(!text.empty()) Write(directory/name,text);
            }
            Write(directory/L"layers-attempt.txt",identity);
        }
        std::string labelsText=turns;
        if(labels && loaded.map.geometry.labels.empty() && !recentAttempt(L"turns-attempt.txt")) {
            const auto text=Download(connection.get(),prefix+L"/turns.svg",cancelled,deadline);
            if(cancelled) return loaded;
            if(!text.empty()) { labelsText=text; Write(directory/L"turns.svg",text); }
            Write(directory/L"turns-attempt.txt",identity);
        }
        if(auto map=prepareCached(labelsText)) loaded.map=std::move(map);
        return loaded;
    }
    std::string active,finish;
    auto fetchLayout=[&] {
        active=Download(connection.get(),prefix+L"/active.svg",cancelled,deadline);
        if(!active.empty()) finish=Download(connection.get(),prefix+L"/start-finish.svg",cancelled,deadline);
    };
    fetchLayout();
    if((active.empty() || finish.empty()) && !source.alternate.empty() && !cancelled) {
        folder=useAlternate?source.folder:source.alternate;
        identity=folder+"\n";
        prefix.assign(folder.begin(),folder.end());
        fetchLayout();
    }
    if(active.empty() || finish.empty()) { loaded.map.error="Official SVGs unavailable; check connection and retry"; return loaded; }
    auto pit=Download(connection.get(),prefix+L"/pitroad.svg",cancelled,deadline);
    const auto text=labels?Download(connection.get(),prefix+L"/turns.svg",cancelled,deadline):std::string{};
    const auto background=Download(connection.get(),prefix+L"/background.svg",cancelled,deadline);
    const auto inactive=Download(connection.get(),prefix+L"/inactive.svg",cancelled,deadline);
    if(cancelled) { loaded.map.error="Cancelled"; return loaded; }
    loaded.map=Prepare(active,finish,pit,text,background,inactive);
    if(loaded.map) {
        loaded.track=TrackFolder(folder);
        std::error_code error; std::filesystem::create_directories(directory,error);
        if(!error) {
            loaded.cached=Write(directory/L"active.svg",active) && Write(directory/L"start-finish.svg",finish) && Write(directory/L"pitroad.svg",pit)
                && Write(directory/L"turns.svg",text) && Write(directory/L"turns-attempt.txt",labels?identity:std::string{})
                && Write(directory/L"background.svg",background) && Write(directory/L"inactive.svg",inactive) && Write(directory/L"layers-attempt.txt",identity)
                && Write(directory/L"source.txt",identity);
        }
    }
    return loaded;
}
}
