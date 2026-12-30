#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include "engine.hpp"
#include "wave.hpp"
#include "draw.hpp"

using namespace ui;
namespace fs=std::filesystem;
using std::string;
using std::to_wstring;
using Files=std::vector<wstring>;
using Clock=std::chrono::steady_clock;
const auto started=Clock::now();
static long long elapsed(){
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-started).count();
}
static string utf8(const wstring& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),-1,nullptr,0,nullptr,nullptr);
    string r(n,0); WideCharToMultiByte(CP_UTF8,0,s.c_str(),-1,r.data(),n,nullptr,nullptr);
    if(n)r.pop_back();
    return r;
}
static wstring wide(const string& s){
    int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,nullptr,0);
    wstring r(n,0); MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,r.data(),n);
    if(n)r.pop_back();
    return r;
}
static wstring timestamp(double seconds){
    wchar_t b[32]; int t=int(std::clamp(seconds,0.,3599999.));
    if(t>=3600)swprintf_s(b,L"%d:%02d:%02d",t/3600,t/60%60,t%60);
    else swprintf_s(b,L"%d:%02d",t/60,t%60);
    return b;
}
static wstring speedLabel(double v){
    wchar_t b[20];swprintf_s(b,L"%.2f",v);wstring s=b;
    while(s.back()==L'0')s.pop_back();
    if(s.back()==L'.')s.pop_back();
    return s+L"×";
}
static float unit(double v){return float(std::clamp(v,0.,1.));}

enum Target {None,Open,Queue,Compact,Pin,Minimize,Maximize,Close,Previous,Play,Next,
             Mute,Volume,Seek,Speed,Repeat,Expand,Surface};
enum Timer:UINT_PTR{Position=1,Hide,Click,Probe};
constexpr float header=42;
constexpr DWORD normalStyle=WS_POPUP|WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_CLIPCHILDREN;
constexpr UINT DEFERRED_CLOSE=WM_APP+9;

struct Player {
    HWND window{},videoHost{},top{},bottom{};
    Engine engine;
    Wave wave;
    Peaks peaks{};
    bool waveform=false, video=false, loaded=false, paused=false, muted=false;
    bool pinned=false, compact=false, full=false, visible=true, finished=false;
    bool loading=false, draggingLoop=false, checking=false, measuring=false, waitingTime=false;
    RECT restore{};
    WINDOWPLACEMENT saved{sizeof(WINDOWPLACEMENT)};
    float dpi=1,w=556,h=252,mx=-1,my=-1;
    double pos=0,duration=0,volume=65,speed=1,a=-1,b=-1,dragOrigin=0;
    wstring title,artist,error;
    Target hot=None, held=None;
    Files queue;
    int index=-1,phase=0,code=0;
    uint64_t serial=0;
    long long playedAt=-1;
    bool active() const { return loaded||finished; }
    int px(float x)const{return int(std::lround(x*dpi));}
    float foot() const {return video?90.f:compact?78.f:182.f;}
    float controls()const{return h-(compact&&!video?32.f:38.f);}
    float timeline()const{return video?h-76.f:compact?h-63.f:h-100.f;}
    float startX()const{return (compact||video)?76.f:24.f;}
    double timeAt(float x)const{return duration*unit((x-startX())/(w-2*startX()));}
    struct Strip {
        HDC dc{};
        HBITMAP image{};
        HGDIOBJ original{};
        int width=0,height=0;
        void clear(){
            if(!dc)return;
            SelectObject(dc,original);DeleteObject(image);DeleteDC(dc);
            dc=nullptr;
        }
        bool prepare(HDC dest,int x,int y){
            if(dc&&width==x&&height==y)return false;
            clear();width=x;height=y;
            dc=CreateCompatibleDC(dest);
            image=CreateCompatibleBitmap(dest,x,y);
            original=SelectObject(dc,image);return true;
        }
        ~Strip(){clear();}
    } track,played;
    bool dirty=true;
    int lastSecond=-1;
    void redraw(){dirty=true;InvalidateRect(top,nullptr,FALSE);InvalidateRect(bottom,nullptr,FALSE);}
    void barDirty(bool refresh=true){
        dirty|=refresh;
        if(visible&&!IsIconic(window))InvalidateRect(bottom,nullptr,FALSE);
    }
    void report(const char* type){
        if(!measuring)return;
        std::string log=std::to_string(elapsed())+" "+type+" "+(video?"video":"audio")+
          " "+std::to_string(pos)+" "+std::to_string(duration)+" "+(paused?"paused":"playing")+" "+
          (waveform?"wave":"bar")+" "+std::to_string(index);
        if(video&&strcmp(type,"sample")==0)log+=" "+engine.read("hwdec-current")+" "+engine.read("current-vo");
        log+="\n";
        DWORD written=0;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),log.data(),DWORD(log.size()),&written,nullptr);
    }
    void layout(){
        if(!bottom||IsIconic(window))return;
        RECT rc;GetClientRect(window,&rc);
        w=rc.right/dpi;h=rc.bottom/dpi;
        int y=px(header),height=active()?px(foot()):rc.bottom-y;
        UINT flags=SWP_NOACTIVATE | (visible?SWP_SHOWWINDOW:SWP_HIDEWINDOW);
        SetWindowPos(top,HWND_TOP,0,0,rc.right,y,flags);
        SetWindowPos(bottom,HWND_TOP,0,rc.bottom-height,rc.right,height,flags);
        SetWindowPos(videoHost,HWND_BOTTOM,0,full?0:y,rc.right,full?rc.bottom:std::max(1,int(rc.bottom-y-height)),
                     SWP_NOACTIVATE|((video&&loaded)?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
        redraw();
    }
    void sizeForMode(){
        if(full||IsZoomed(window)||IsIconic(window)){layout();return;}
        RECT r;GetWindowRect(window,&r);
        MONITORINFO mon{sizeof(mon)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&mon);
        auto m=mon.rcWork;
        int width=std::min(px(video?942.f:compact&&active()?500.f:556.f),int(m.right-m.left));
        int height=std::min(px(video?662.f:compact&&active()?120.f:active()?224.f:252.f),int(m.bottom-m.top));
        int x=std::clamp(int(r.left+(r.right-r.left-width)/2),int(m.left),int(m.right)-width);
        int y=std::clamp(int(r.top+(r.bottom-r.top-height)/2),int(m.top),int(m.bottom)-height);
        SetWindowPos(window,nullptr,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
        layout();
    }
    void showBars(bool show){
        if(visible!=show){
            visible=show;
            ShowWindow(top,show?SW_SHOWNOACTIVATE:SW_HIDE);
            ShowWindow(bottom,show?SW_SHOWNOACTIVATE:SW_HIDE);
            if(show)redraw();
        }
        KillTimer(window,Hide);
        if(full&&show)SetTimer(window,Hide,1900,nullptr);
    }
    void fullscreen(){
        if(!video&&!full)return;
        if(!full){
            GetWindowRect(window,&restore);GetWindowPlacement(window,&saved);
            MONITORINFO m{sizeof(m)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&m);
            full=true;
            SetWindowLongPtrW(window,GWL_STYLE,WS_POPUP|WS_CLIPCHILDREN|WS_VISIBLE);
            auto r=m.rcMonitor;
            SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
        }else{
            full=false;
            SetWindowLongPtrW(window,GWL_STYLE,normalStyle|WS_VISIBLE);
            SetWindowPos(window,pinned?HWND_TOPMOST:HWND_NOTOPMOST,restore.left,restore.top,
                restore.right-restore.left,restore.bottom-restore.top,SWP_FRAMECHANGED);
            SetWindowPlacement(window,&saved);
        }
        showBars(true);layout();
    }
    void clearLoop(){
        a=b=-1;
        if(loaded){engine.send({"set","ab-loop-b","no"});engine.send({"set","ab-loop-a","no"});}
        barDirty();
    }
    void seek(double value){
        if(!loaded||duration<=0)return;
        pos=std::clamp(value,0.,std::max(0.,duration-.01));
        engine.send({"seek",std::to_string(pos),"absolute+exact"});barDirty();
    }
    void setLoop(double start,double end){
        a=std::min(start,end);b=std::max(start,end);
        if(b-a<.12){clearLoop();return;}
        engine.send({"set","ab-loop-a",std::to_string(a)});
        engine.send({"set","ab-loop-b",std::to_string(b)});
        seek(a);
    }
    void mark(){
        if(!loaded||duration<=0)return;
        if(a<0)a=pos;else if(b<0)setLoop(a,pos);else clearLoop();
        barDirty();
    }
    void changeSpeed(double v){
        speed=std::clamp(std::round(v*100)/100,.25,3.);
        engine.send({"set","speed",std::to_string(speed)});barDirty();
    }
    void setVolume(double v){
        volume=std::clamp(v,0.,100.);
        if(muted){muted=false;engine.send({"set","mute","no"});}
        engine.send({"set","volume",std::to_string(volume)});barDirty();
    }
    void fail(){
        KillTimer(window,Position);loading=loaded=finished=false;
        if(full)fullscreen();
        error=L"No s’ha pogut reproduir el fitxer";
        video=false;wave.request(window,L"");sizeForMode();report("error");
        if(measuring){code=3;PostMessageW(window,DEFERRED_CLOSE,0,0);}
    }
    void load(int i){
        if(i<0||i>=int(queue.size()))return;
        ++serial; index=i; waitingTime=false;
        clearLoop();wave.request(window,L"");waveform=false;waveStarted=false;
        title=fs::path(queue[i]).stem().wstring(); artist.clear(); error.clear();
        SetWindowTextW(window,(title+L"  —  Batec").c_str());
        KillTimer(window,Position);KillTimer(window,Click);
        pos=duration=0;loading=true;paused=finished=false;
        if(engine.send({"loadfile",utf8(queue[i]),"replace"},serial)<0){fail();return;}
        engine.send({"set","pause","no"});
        redraw();
    }
    void add(Files items,bool append){
        if(items.empty())return;
        if(append&&!queue.empty()&&(active()||loading)){
            queue.insert(queue.end(),items.begin(),items.end()); redraw();return;
        }
        queue=std::move(items);load(0);
    }
    void choose(bool append=false){
        std::vector<wchar_t> buffer(65536);
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner=window;dialog.lpstrFile=buffer.data();dialog.nMaxFile=DWORD(buffer.size());
        dialog.lpstrFilter=L"Àudio i vídeo\0*.mp3;*.wav;*.flac;*.ogg;*.opus;*.oga;*.wma;*.aac;*.m4a;*.aif;*.aiff;*.mp4;*.mpg;*.mpeg;*.mkv;*.webm;*.mov;*.avi;*.m4v;*.wmv;*.ts;*.m2ts;*.flv;*.3gp\0Tots els fitxers\0*.*\0";
        dialog.lpstrTitle=append?L"Afegeix a la cua":L"Obre amb Batec";
        dialog.Flags=OFN_EXPLORER|OFN_ALLOWMULTISELECT|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
        if(!GetOpenFileNameW(&dialog))return;
        wstring first=buffer.data();auto p=buffer.data()+first.size()+1;
        Files items;
        if(!*p)items.push_back(first);
        while(*p){items.push_back((fs::path(first)/p).wstring());p+=wcslen(p)+1;}
        add(std::move(items),append);
    }
    void toggle(){
        if(finished)load(index);
        else if(loaded)engine.send({"cycle","pause"});
        else if(!loading)choose();
    }
    void timerState(){
        KillTimer(window,Position);
        if(loaded&&!paused&&!IsIconic(window))SetTimer(window,Position,125,nullptr);
    }
    void onLoaded(){
        bool wasVideo=video,wasLoaded=loaded;
        auto vid=engine.read("vid");
        video=!vid.empty()&&vid!="no"&&vid!="auto"&&vid!="0";
        duration=std::max(0.,atof(engine.read("duration").c_str()));
        auto name=wide(engine.read("metadata/by-key/title"));
        artist=wide(engine.read("metadata/by-key/artist"));
        if(!name.empty())title=name;
        if(!video&&full)fullscreen();
        loaded=true;loading=finished=false;pos=0;
        if(wasVideo!=video||!wasLoaded)sizeForMode();else layout();
        timerState();report("loaded");
    }
    void events(){
        engine.pending=false;
        for(;;){
            mpv_event* ev=engine.wait_event(engine.ctx,0);
            if(!ev||ev->event_id==MPV_EVENT_NONE)break;
            switch(ev->event_id){
            case MPV_EVENT_FILE_LOADED:
                if(index>=0&&engine.read("path")==utf8(queue[index]))onLoaded();
                break;
            case MPV_EVENT_PLAYBACK_RESTART:
                if(loaded&&!loading){
                    if(playedAt<0)playedAt=elapsed();
                    report("ready");
                    if(!video&&!waveform && duration>0 && duration<=900 && !waveStarted){
                        waveStarted=true;wave.request(window,queue[index]);
                    }
                }
                break;
            case MPV_EVENT_PROPERTY_CHANGE:{
                auto property=static_cast<mpv_event_property*>(ev->data);
                if(property->format==MPV_FORMAT_FLAG&&property->data){
                    paused=!!*static_cast<int*>(property->data);
                    timerState();barDirty(); report("pause-change");
                }
                break;
            }
            case MPV_EVENT_GET_PROPERTY_REPLY:{
                if(ev->reply_userdata!=serial)break;
                waitingTime=false;
                auto p=static_cast<mpv_event_property*>(ev->data);
                if(ev->error>=0&&p&&p->format==MPV_FORMAT_DOUBLE&&p->data&&held!=Seek&&loaded&&!loading){
                    pos=*static_cast<double*>(p->data);barDirty(false);
                }
                break;
            }
            case MPV_EVENT_COMMAND_REPLY:
                if(ev->reply_userdata==serial&&ev->error<0)fail();
                break;
            case MPV_EVENT_END_FILE:{
                auto end=static_cast<mpv_event_end_file*>(ev->data);
                if(end->reason==MPV_END_FILE_REASON_ERROR){fail();break;}
                if(end->reason!=MPV_END_FILE_REASON_EOF||loading)break;
                report("eof");
                if(index+1<int(queue.size())) load(index+1);
                else {
                    loaded=false;finished=true;pos=duration;timerState();
                    if(full)fullscreen();
                    bool change=video;video=false; a=b=-1;
                    if(change)sizeForMode();else layout();
                }
                break;
            }
            case MPV_EVENT_SHUTDOWN: PostMessageW(window,DEFERRED_CLOSE,0,0);break;
            default:break;
            }
        }
    }
    bool waveStarted=false;
    Target hit(float x,float y)const{
        if(!visible)return Surface;
        if(y<header){
            if(x>=w-44)return Close;
            if(x>=w-84)return Maximize;
            if(x>=w-124)return Minimize;
            if(x>=w-166)return Pin;
            if(x>=w-208)return video?Expand:Compact;
            if(x>=w-254)return Queue;
            if(x>=w-294)return Open;
            return None;
        }
        if(!active())return Open;
        if(video&&y<h-foot())return Surface;
        if(std::abs(y-timeline())<((!compact&&!video)?29.f:12.f) && x>=startX()-6&&x<w-startX()+6)return Seek;
        if(std::abs(y-controls())<25){
            if(std::abs(x-w/2)<25)return Play;
            if(std::abs(x-w/2+57)<21)return Previous;
            if(std::abs(x-w/2-57)<21)return Next;
            if(x>13&&x<81)return Speed;
            if(x>=81&&x<128)return Repeat;
            if(x>w-119)return Volume;
            if(x>w-157)return Mute;
        }
        return None;
    }
    const wchar_t* hint()const{
        switch(hot){
        case Open:return L"Obre  ·  Ctrl + O";
        case Queue:return L"Cua  ·  Q";
        case Compact:return L"Compacte  ·  C";
        case Pin:return L"Al davant  ·  P";
        case Expand:return L"Pantalla completa  ·  F";
        case Repeat:return L"Bucle A–B  ·  B";
        case Speed:return L"Velocitat  ·  + / −";
        case Play:return paused||finished?L"Reprodueix  ·  Espai":L"Pausa  ·  Espai";
        case Previous:return L"Anterior  ·  H";
        case Next:return L"Següent  ·  N";
        case Mute:return L"Silenci  ·  M";
        case Volume:return L"Volum  ·  ↑ ↓";
        case Seek:return L"Maj + arrossega  ·  Bucle";
        default:return nullptr;
        }
    }
    void paintTop(Canvas& c){
        c.g.Clear(bg);
        c.logo(19,21,.84f);
        c.text(L"Batec",45,20,60,15,ink,0,L"Segoe UI Semibold");
        if(hint())c.text(hint(),101,21,w-398,12,mint);
        else if(compact||video)c.text(title,101,21,w-404,12,dim);
        auto button=[&](Target t,float x,wchar_t icon,bool on=false){
            if(hot==t)c.dot(t==Close?0xffae3949:hover,x,21,15);
            c.glyph(icon,x,21,on?mint:hot==t?ink:dim,14);
        };
        button(Open,w-275,0xe8e5);
        button(Queue,w-233,0xe8fd,queue.size()>1);
        button(video?Expand:Compact,w-187,video?(full?0xe73f:0xe740):0xe8a7,compact&&!video);
        button(Pin,w-145,0xe718,pinned);
        c.stroke(0xff343b40,w-125,14,w-125,28,1);
        button(Minimize,w-104,0xe921);
        button(Maximize,w-64,(IsZoomed(window)||full)?0xe923:0xe922);
        button(Close,w-22,0xe8bb);
    }
    void paintBottom(Canvas& c,float height,bool filled){
        c.g.Clear(bg);
        if(!active()){c.welcome(w,height,hot==Open,loading?L"Obrint…":error);return;}
        float mid=w/2, y=controls()-h+height, t=timeline()-h+height;
        auto button=[&](Target id,wchar_t sym,float x,bool on=false,bool disabled=false){
            if(hot==id&&!disabled)c.dot(hover,x,y,17);
            c.glyph(sym,x,y,disabled?line:on?mint:hot==id?ink:dim,17);
        };
        float x0=startX(),x1=w-x0,width=x1-x0;
        bool large=!compact&&!video;
        if(large){
            c.text(title,21,18,w-199,20,ink,0,L"Segoe UI Semibold");
            auto info=fs::path(queue[index]).extension().wstring();
            if(!info.empty())info.erase(0,1);
            CharUpperBuffW(info.data(),DWORD(info.size()));
            if(!artist.empty())info=artist+L"   ·   "+info;
            if(queue.size()>1)info+=L"   ·   "+to_wstring(index+1)+L" / "+to_wstring(queue.size());
            c.text(info,22,42,w-49,13,dim);
        }
        double cursor=hot==Seek?timeAt(mx):pos;
        if(large){
            c.text(timestamp(cursor)+L"   /   "+timestamp(duration),w-181,19,161,13,hot==Seek?mint:dim,2);
        }else{
            c.text(timestamp(cursor),3,t,65,12,hot==Seek?mint:dim,2);
            c.text(timestamp(duration),w-68,t,65,12,dim);
        }
        if(large&&waveform){
            int count=std::max(1,int(width/3.f));
            for(int i=0;i<count;i++){
                float level=0;
                for(size_t j=i*peaks.size()/count;j<(i+1)*peaks.size()/count;++j)
                    level=std::max(level,peaks[j]);
                float size=1+level*21.f;
                float x=x0+(i+.5f)*width/count;
                c.stroke(filled?mint:0xff596974,x,t-size,x,t+size,1.8f);
            }
        }else{
            c.stroke(filled?mint:line,x0,t,x1,t,4);
        }
        if(a>=0&&duration>0){
            float left=x0+width*unit(a/duration),right=x0+width*unit(b/duration);
            float r=large?26.f:9.f;
            c.stroke(orange,left,t-r,left,t+r,2);
            if(b>=0){
                SolidBrush brush(0x44ffbf64);
                c.g.FillRectangle(&brush,std::min(left,right),t-r,std::abs(left-right),2*r);
                c.stroke(orange,right,t-r,right,t+r,2);
            }
        }
        if(hot==Seek)c.dot(ink,std::clamp(mx,x0,x1),t,3.8f);
        if(hot==Speed)c.stroke(hover,30,y,62,y,30);
        c.text(speedLabel(speed),14,y,64,15,(speed!=1||hot==Speed)?mint:ink,1,L"Segoe UI Semibold");
        if(hot==Repeat)c.dot(hover,103,y,17);
        if(a>=0)c.text(b>=0?L"A–B":L"A",79,y,48,14,orange,1,L"Segoe UI Semibold");
        else c.glyph(0xe8ee,103,y,hot==Repeat?ink:dim,17);
        button(Previous,0xe892,mid-57,false,index<=0&&pos<=0);
        c.play(mid,y,loaded&&!paused,hot==Play,compact&&!video?19.f:22.f);
        button(Next,0xe893,mid+57,false,index+1>=int(queue.size()));
        button(Mute,muted||volume==0?0xe74f:0xe767,w-135);
        float start=w-110,vol=start+86*unit(muted?0:volume/100);
        c.stroke(line,start,y,w-24,y,3);c.stroke(dim,start,y,vol,y,3);
        c.dot(hot==Volume?mint:ink,vol,y,hot==Volume?6.f:4.3f);
    }
    void paint(HWND pane){
        PAINTSTRUCT paint{}; auto dc=BeginPaint(pane,&paint);
        RECT r;GetClientRect(pane,&r);
        if(r.right>0&&r.bottom>0){
            if(pane==top){
                auto mem=CreateCompatibleDC(dc);
                auto bitmap=CreateCompatibleBitmap(dc,r.right,r.bottom);
                auto old=SelectObject(mem,bitmap);
                { Graphics g(mem);Canvas c(g,dpi);paintTop(c); }
                BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);
                SelectObject(mem,old);DeleteObject(bitmap);DeleteDC(mem);
                EndPaint(pane,&paint);return;
            }
            // Rasterize the two track colors only when content changes. Most
            // position ticks need two blits and a playhead, not a new waveform.
            dirty|=track.prepare(dc,r.right,r.bottom);
            if(active())dirty|=played.prepare(dc,r.right,r.bottom);
            if(dirty||lastSecond!=int(pos)){
                {Graphics g(track.dc);Canvas c(g,dpi);paintBottom(c,r.bottom/dpi,false);}
                if(active()){Graphics g(played.dc);Canvas c(g,dpi);paintBottom(c,r.bottom/dpi,true);}
                lastSecond=int(pos);dirty=false;
            }
            float at=startX()+(w-2*startX())*unit(pos/std::max(duration,.001));
            int cut=active()?px(at):0;
            if(cut>0)BitBlt(dc,0,0,cut,r.bottom,played.dc,0,0,SRCCOPY);
            BitBlt(dc,cut,0,r.right-cut,r.bottom,track.dc,cut,0,SRCCOPY);
            if(active()){
                float t=timeline()-h+r.bottom/dpi;
                Graphics g(dc);Canvas c(g,dpi);
                if(waveform&&!video&&!compact)c.stroke(mint,at,t-25,at,t+25,1.6f);
                else c.dot(mint,at,t,hot==Seek?6.f:4.f);
            }
        }
        EndPaint(pane,&paint);
    }
    void menu(Target target){
        HMENU menu=CreatePopupMenu();
        auto item=[&](int id,const wstring& s,bool checked=false){
            AppendMenuW(menu,MF_STRING|(checked?MF_CHECKED:0),id,s.c_str());
        };
        auto sep=[&]{AppendMenuW(menu,MF_SEPARATOR,0,nullptr);};
        // Freeze the displayed list while TrackPopupMenu pumps window messages.
        Files snapshot;
        if(target==Queue){
            snapshot=queue; item(1,L"Afegeix fitxers…\tCtrl + Maj + O");
            if(!snapshot.empty()){
                item(2,L"Conserva només la pista actual");sep();
                for(int i=0;i<int(snapshot.size());i++){
                    auto label=fs::path(snapshot[i]).filename().wstring();
                    for(size_t k=0;(k=label.find(L'&',k))!=wstring::npos;k+=2)label.insert(k,1,L'&');
                    item(100+i,to_wstring(i+1)+L"    "+label,i==index);
                }
            }
        }else if(target==Speed){
            for(int pct:{25,50,75,90,100,110,125,150,175,200,250,300})
                item(5000+pct,speedLabel(pct/100.),std::abs(pct-speed*100)<.01);
        }else{
            item(3,L"Obre fitxers…\tCtrl + O");item(1,L"Afegeix a la cua…\tCtrl + Maj + O");
            item(4,L"Cua de reproducció\tQ");sep();
            item(5,L"Sempre al davant\tP",pinned);
            if(video)item(6,L"Pantalla completa\tF",full);
            else item(7,L"Mode compacte\tC",compact);
            if(loaded){sep();item(8,L"Velocitat\t− / +");item(9,L"Marca o esborra el bucle A–B\tB");}
            sep();item(10,L"Dreceres de teclat\tF1");item(11,L"Surt\tAlt + F4");
        }
        POINT pt;GetCursorPos(&pt);
        int cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,window,nullptr);
        DestroyMenu(menu);
        hot=None;redraw();
        if(target==Queue&&cmd>=100){if(queue==snapshot)load(cmd-100);return;}
        if(target==Speed&&cmd>5000){changeSpeed((cmd-5000)/100.);return;}
        switch(cmd){
        case 1:choose(true);break;
        case 2:if(index>=0){queue={queue[index]};index=0;redraw();}break;
        case 3:choose();break;
        case 4:this->menu(Queue);break;
        case 5:action(Pin);break;
        case 6:fullscreen();break;
        case 7:action(Compact);break;
        case 8:this->menu(Speed);break;
        case 9:mark();break;
        case 10:help();break;
        case 11:PostMessageW(window,WM_CLOSE,0,0);break;
        }
    }
    void help(){
        MessageBoxW(window,L"Ctrl + O     Obre fitxers\nCtrl + Maj + O     Afegeix a la cua\n"
          L"Q     Mostra la cua        N / H     Següent / anterior\nEspai     Reprodueix o pausa\n"
          L"← / →     Salta 5 s      Maj + ← / →     Salta 1 s\n↑ / ↓     Volum        M     Silenci\n"
          L"− / +     Velocitat        0     Torna a 1×\n"
          L"B     Marca A, marca B i esborra el bucle\nMaj + arrossega     Selecciona un fragment\n"
          L"C     Mode compacte        P     Sempre al davant\n"
          L"F o doble clic     Pantalla completa        Esc     Torna\n\n"
          L"Roda sobre la barra, el volum o la velocitat per ajustar-los.\n"
          L"Clic dret per obrir el menú o restablir la velocitat.",
          L"Batec  0.1.0   ·   Dreceres",MB_OK);
    }
    void action(Target target){
        switch(target){
        case Open:choose();break;
        case Queue:case Speed:menu(target);break;
        case Compact:if(!video){compact=!compact;if(active())sizeForMode();else redraw();}break;
        case Expand:fullscreen();break;
        case Pin:
            pinned=!pinned;
            SetWindowPos(window,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);
            redraw();break;
        case Minimize:ShowWindow(window,SW_MINIMIZE);break;
        case Maximize:if(full)fullscreen();else ShowWindow(window,IsZoomed(window)?SW_RESTORE:SW_MAXIMIZE);break;
        case Close:PostMessageW(window,WM_CLOSE,0,0);break;
        case Mute:muted=!muted;engine.send({"set","mute",muted?"yes":"no"});barDirty();break;
        case Play:toggle();break;
        case Previous:if(index>0)load(index-1);else if(finished)load(index);else seek(0);break;
        case Next:load(index+1);break;
        case Repeat:mark();break;
        case Surface:SetTimer(window,Click,GetDoubleClickTime(),nullptr);break;
        default:break;
        }
    }
    void key(WPARAM k){
        bool shift=GetKeyState(VK_SHIFT)<0;
        switch(k){
        case 'O':if(GetKeyState(VK_CONTROL)<0)choose(shift);break;
        case VK_SPACE:case VK_MEDIA_PLAY_PAUSE:toggle();break;
        case 'H':case VK_MEDIA_PREV_TRACK:action(Previous);break;
        case 'N':case VK_MEDIA_NEXT_TRACK:action(Next);break;
        case VK_LEFT:case VK_RIGHT:seek(pos+(k==VK_LEFT?-1:1)*(shift?1:5));break;
        case VK_UP:case VK_DOWN:setVolume(volume+(k==VK_UP?5:-5));break;
        case VK_HOME:seek(0);break;
        case 'M':action(Mute);break;
        case 'B':mark();break;
        case 'P':action(Pin);break;
        case 'C':action(Compact);break;
        case 'Q':menu(Queue);break;
        case VK_OEM_PLUS:case VK_ADD:changeSpeed(speed+.1);break;
        case VK_OEM_MINUS:case VK_SUBTRACT:changeSpeed(speed-.1);break;
        case '0':case VK_NUMPAD0:changeSpeed(1);break;
        case 'F':case VK_F11:fullscreen();break;
        case VK_ESCAPE:if(full)fullscreen();else if(a>=0)clearLoop();else if(compact)action(Compact);break;
        case VK_F1:help();break;
        }
    }
    void cursor(LPARAM lp){
        mx=GET_X_LPARAM(lp)/dpi;my=GET_Y_LPARAM(lp)/dpi;
        if(full&&(my<h*.08f||my>h-foot()-16))showBars(true);
        Target t=hit(mx,my);
        if(hot!=t||t==Seek){hot=t;redraw();}
    }
    void drag(){
        if(held==Volume)setVolume((mx-w+110)*100/86.);
        if(held==Seek&&loaded){
            if(draggingLoop){a=dragOrigin;b=timeAt(mx);}else pos=timeAt(mx);
            barDirty();
        }
    }
    void probe(){
        // Diagnostic runs use the same video host, controls and real output, muted.
        if(elapsed()>13000){code=4;report("timeout");PostMessageW(window,DEFERRED_CLOSE,0,0);return;}
        if(playedAt<0)return;
        long long t=elapsed()-playedAt;
        if(!checking){
            if(t>6000){code=pos>1?0:5;report("sample");PostMessageW(window,DEFERRED_CLOSE,0,0);}
            return;
        }
        if(phase==0&&t>750&&pos>.1){
            report("progress");toggle();phase++;
        }else if(phase==1&&paused){
            seek(2.5);changeSpeed(1.25);
            if(video)fullscreen();else action(Compact);
            phase++;
        }else if(phase==2&&t>1250){
            if(video)fullscreen();else action(Compact);
            toggle();phase++;
        }else if(phase==3&&pos>2.65&&!paused&&engine.read("speed").find("1.25")==0){
            report("seek-ok");setLoop(1,1.65);phase++;
        }else if(phase==4&&t>3100&&pos>=.9&&pos<1.88){
            report("loop-ok");clearLoop();changeSpeed(1);seek(duration-.42);phase++;
        }else if(phase==5&&((queue.size()>1&&index==1&&loaded&&!loading&&pos>.1)||finished)){
            report("pass");PostMessageW(window,DEFERRED_CLOSE,0,0);phase++;
        }
    }
    LRESULT handle(UINT msg,WPARAM wp,LPARAM lp){
        switch(msg){
        case WM_NCCALCSIZE:
            if(wp&&IsZoomed(window)&&!full){
                auto p=reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                MONITORINFO m{sizeof(m)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&m);
                p->rgrc[0]=m.rcWork;
            }
            return 0;
        case WM_NCHITTEST:{
            POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(window,&p);
            float x=p.x/dpi,y=p.y/dpi;
            if(!full&&!IsZoomed(window)){
                bool l=x<6,r=x>w-6,u=y<5,d=y>h-5;
                if(u)return l?HTTOPLEFT:r?HTTOPRIGHT:HTTOP;
                if(d)return l?HTBOTTOMLEFT:r?HTBOTTOMRIGHT:HTBOTTOM;
                if(l||r)return l?HTLEFT:HTRIGHT;
            }
            if(!full&&y<header&&hit(x,y)==None)return HTCAPTION;
            return HTCLIENT;
        }
        case WM_GETMINMAXINFO:{
            auto limits=reinterpret_cast<MINMAXINFO*>(lp);
            limits->ptMinTrackSize={px(466),px(!active()?252.f:video?300.f:compact?120.f:224.f)};
            return 0;
        }
        case WM_DPICHANGED:{
            dpi=HIWORD(wp)/96.f;
            auto r=reinterpret_cast<RECT*>(lp);
            SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            return 0;
        }
        case WM_SIZE:layout();timerState();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;auto dc=BeginPaint(window,&ps);FillRect(dc,&ps.rcPaint,(HBRUSH)GetStockObject(BLACK_BRUSH));
            EndPaint(window,&ps);return 0;
        }
        case WM_DROPFILES:{
            auto drop=reinterpret_cast<HDROP>(wp);Files items;
            UINT n=DragQueryFileW(drop,0xffffffff,nullptr,0);
            for(UINT i=0;i<n;++i){
                wstring s(DragQueryFileW(drop,i,nullptr,0)+1,0);
                s.resize(DragQueryFileW(drop,i,s.data(),UINT(s.size())));items.push_back(s);
            }
            DragFinish(drop);add(std::move(items),GetKeyState(VK_CONTROL)<0);return 0;
        }
        case WM_MOUSEMOVE:{
            cursor(lp);drag();
            TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,window,0};TrackMouseEvent(&tracking);
            return 0;
        }
        case WM_MOUSELEAVE:hot=None;redraw();return 0;
        case WM_SETCURSOR:
            if(LOWORD(lp)==HTCLIENT){
                SetCursor(LoadCursorW(nullptr,hot==Surface||hot==None?IDC_ARROW:IDC_HAND));return TRUE;
            }
            break;
        case WM_LBUTTONDBLCLK:
            if(video&&hit(GET_X_LPARAM(lp)/dpi,GET_Y_LPARAM(lp)/dpi)==Surface){
                KillTimer(window,Click);fullscreen();return 0;
            }
            [[fallthrough]];
        case WM_LBUTTONDOWN:
            cursor(lp);held=hot;SetCapture(window);
            if(held==Seek){dragOrigin=timeAt(mx);draggingLoop=(wp&MK_SHIFT)!=0;}
            drag();return 0;
        case WM_LBUTTONUP:{
            cursor(lp);auto t=held;held=None;ReleaseCapture();
            if(t==Seek&&loaded){if(draggingLoop)setLoop(dragOrigin,timeAt(mx));else seek(timeAt(mx));}
            else if(t==Seek&&finished){load(index);}
            else if(t==hot)action(t);
            return 0;
        }
        case WM_CAPTURECHANGED:
            if(held==Seek&&draggingLoop)clearLoop();
            held=None;return 0;
        case WM_RBUTTONUP:
            cursor(lp);
            if(hot==Speed)changeSpeed(1);
            else if(hot==Repeat||hot==Seek)clearLoop();
            else menu(None);
            return 0;
        case WM_MOUSEWHEEL:{
            POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(window,&p);
            auto t=hit(p.x/dpi,p.y/dpi);
            double delta=double(GET_WHEEL_DELTA_WPARAM(wp))/120.;
            if(t==Speed)changeSpeed(speed+delta*.1);
            else if(t==Seek||GET_KEYSTATE_WPARAM(wp)&MK_CONTROL)seek(pos+delta*3);
            else setVolume(volume+delta*3);
            return 0;
        }
        case WM_KEYDOWN:key(wp);return 0;
        case MPV_READY:if(engine.ctx)events();return 0;
        case WAVE_READY:if(wave.take(peaks)){waveform=true;barDirty();report("waveform");}return 0;
        case WM_TIMER:
            if(wp==Position&&!waitingTime&&loaded&&!loading&&held!=Seek)
                waitingTime=engine.get_property_async(engine.ctx,serial,"time-pos",MPV_FORMAT_DOUBLE)>=0;
            if(wp==Hide&&full&&held==None)showBars(false);
            if(wp==Click){KillTimer(window,Click);toggle();}
            if(wp==Probe)probe();
            return 0;
        case DEFERRED_CLOSE:case WM_CLOSE:
            KillTimer(window,Position);KillTimer(window,Probe);KillTimer(window,Click);KillTimer(window,Hide);
            wave.stop();engine.close();DestroyWindow(window);return 0;
        case WM_DESTROY:PostQuitMessage(code);return 0;
        }
        return DefWindowProcW(window,msg,wp,lp);
    }
};
static Player app;
static LRESULT CALLBACK rootProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_NCCREATE)app.window=h;
    if(!app.window)return DefWindowProcW(h,m,w,l);
    return app.handle(m,w,l);
}
static LRESULT CALLBACK panelProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_PAINT){app.paint(h);return 0;}
    if(m==WM_ERASEBKGND)return 1;
    if(m==WM_NCHITTEST)return HTTRANSPARENT;
    return DefWindowProcW(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ULONG_PTR token{};GdiplusStartupInput input;
    if(GdiplusStartup(&token,&input,nullptr)!=Ok)return 1;
    int count=0; auto argv=CommandLineToArgvW(GetCommandLineW(),&count);
    Files paths;
    for(int i=1;i<count;i++){
        wstring s=argv[i];
        if(i==1&&(s==L"--measure"||s==L"--check")){
            app.measuring=true;app.checking=s==L"--check";continue;
        }
        std::error_code ec;
        auto path=fs::absolute(s,ec);
        if(!ec)paths.push_back(path.wstring());
    }
    LocalFree(argv);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.hInstance=instance;wc.lpfnWndProc=rootProc;wc.style=CS_DBLCLKS;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    wc.lpszClassName=L"BatecWindow";if(!RegisterClassExW(&wc))return 1;
    wc.lpfnWndProc=panelProc;wc.lpszClassName=L"BatecPanel";if(!RegisterClassExW(&wc))return 1;
    app.dpi=GetDpiForSystem()/96.f;
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    int width=app.px(556),height=app.px(252);
    HWND root=CreateWindowExW(WS_EX_ACCEPTFILES,L"BatecWindow",L"Batec",normalStyle,
        (work.left+work.right-width)/2,(work.top+work.bottom-height)/2,width,height,nullptr,nullptr,instance,nullptr);
    if(!root)return 1;
    app.dpi=GetDpiForWindow(root)/96.f;
    BOOL dark=TRUE;DwmSetWindowAttribute(root,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    DWM_WINDOW_CORNER_PREFERENCE corner=DWMWCP_ROUND;
    DwmSetWindowAttribute(root,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof(corner));
    auto child=[&](const wchar_t* type,DWORD style){
        return CreateWindowExW(0,type,L"",WS_CHILD|WS_CLIPSIBLINGS|style,0,0,1,1,root,nullptr,instance,nullptr);
    };
    app.videoHost=child(L"STATIC",SS_BLACKRECT|WS_DISABLED|WS_CLIPCHILDREN);
    app.top=child(L"BatecPanel",0);app.bottom=child(L"BatecPanel",0);
    if(!app.videoHost||!app.top||!app.bottom)return 1;
    app.layout();
    ShowWindow(root,app.measuring?SW_SHOWNOACTIVATE:SW_SHOW);
    if(!app.engine.init(root,app.videoHost)){
        if(!app.measuring)MessageBoxW(root,L"Cal libmpv-2.dll per a Windows x64 a la mateixa carpeta que Batec.exe.\nConsulta la guia d’instal·lació.",L"Batec",MB_ICONERROR);
        app.engine.close();return 2;
    }
    app.engine.observe_property(app.engine.ctx,0,"pause",MPV_FORMAT_FLAG);
    if(app.measuring){app.action(Mute);SetTimer(root,Probe,80,nullptr);}
    app.add(std::move(paths),false);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    GdiplusShutdown(token);CoUninitialize();
    return int(msg.wParam);
}
