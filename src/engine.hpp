#pragma once
#include <windows.h>
#include <mpv/client.h>
#include <atomic>
#include <string>
#include <vector>

// The only libmpv callbacks run on arbitrary threads. Do no work there.
constexpr UINT MPV_READY = WM_APP + 1;
struct Engine {
    HWND owner{};
    HMODULE library{};
    mpv_handle* ctx{};
    std::atomic<bool> pending{false};
#define API(fn) decltype(&mpv_##fn) fn{};
    API(client_api_version) API(create) API(initialize) API(set_option_string)
    API(command_async) API(set_wakeup_callback) API(wait_event) API(observe_property)
    API(get_property_string) API(get_property_async) API(free) API(terminate_destroy)
#undef API
    bool init(HWND window, HWND video) {
        owner = window;
        library = LoadLibraryExW(L"libmpv-2.dll", nullptr,
                                  LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library) return false;
#define LOAD(fn) { auto addr=GetProcAddress(library,"mpv_" #fn); if(!addr) return false; memcpy(&fn,&addr,sizeof(addr)); }
        LOAD(client_api_version) LOAD(create) LOAD(initialize) LOAD(set_option_string)
        LOAD(command_async) LOAD(set_wakeup_callback) LOAD(wait_event) LOAD(observe_property)
        LOAD(get_property_string) LOAD(get_property_async) LOAD(free) LOAD(terminate_destroy)
#undef LOAD
        if ((client_api_version() >> 16) != 2 || !(ctx = create())) return false;
        auto opt=[&](const char* k,const char* v){return set_option_string(ctx,k,v)>=0;};
        auto id=std::to_string(reinterpret_cast<uintptr_t>(video));
        if(!opt("wid",id.c_str()) || !opt("vo","gpu") || !opt("idle","yes")) return false;
        opt("hwdec","auto");
        opt("demuxer-readahead-secs","0.6");
        opt("demuxer-max-bytes","16MiB");
        opt("demuxer-max-back-bytes","4MiB");
        opt("audio-buffer","0.12");
        opt("config","no"); opt("load-scripts","no"); opt("osc","no"); opt("ytdl","no");
        opt("input-default-bindings","no"); opt("input-vo-keyboard","no");
        opt("input-cursor","no"); opt("input-drag-and-drop","no");
        opt("osd-level","0"); opt("audio-display","no"); opt("force-window","no");
        opt("volume-max","100"); opt("volume","65"); opt("audio-pitch-correction","yes");
        opt("sub-auto","fuzzy"); opt("keep-open","no");
        if(initialize(ctx)<0) return false;
        set_wakeup_callback(ctx,[](void* data){
            auto& e=*static_cast<Engine*>(data);
            if(!e.pending.exchange(true)) PostMessageW(e.owner,MPV_READY,0,0);
        },this);
        return true;
    }
    std::string read(const char* key) const {
        char* text=get_property_string(ctx,key);
        if (!text) return {};
        std::string value(text);
        free(text);
        return value;
    }
    int send(std::initializer_list<std::string> args, uint64_t token=0) const {
        std::vector<const char*> v;
        for(auto& a:args) v.push_back(a.c_str());
        v.push_back(nullptr);
        return command_async(ctx,token,v.data());
    }
    void close() {
        if(ctx){ set_wakeup_callback(ctx,nullptr,nullptr); terminate_destroy(ctx); ctx=nullptr; }
        if(library){FreeLibrary(library); library=nullptr;}
    }
};
