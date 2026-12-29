#if defined(__linux__) && defined(HAVE_X11)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
// Xlib macros collide with the C++ widget and preset headers.
#undef None
#undef Status
#undef Bool
#endif
#include "Synth.hpp"
#include "DistrhoUI.hpp"
#include "DistrhoPluginUtils.hpp"
#include "Window.hpp"
#include "extra/WebView.hpp"
#include <filesystem>
#include <deque>
#include <fstream>
#include <set>

#if defined(__linux__) && defined(HAVE_X11)
// Some Qtractor versions resize the X11 container without sending the
// resulting bounds down to the VST3 view, or shrink the CLAP parent past
// the advertised minimum. Watch the immediate parent only.
// A separate connection avoids consuming the DAW's or Pugl's event queue.
class QtractorFrame {
    ::Display* display=nullptr;
    ::Window child=0,parent=0;
    void detach(){
        if(display) XCloseDisplay(display);
        display=nullptr;
    }
public:
    ~QtractorFrame(){detach();}
    bool attach(uintptr_t handle){
        display=XOpenDisplay(nullptr);
        if(!display)return false;
        child=static_cast<::Window>(handle);
        ::Window root=0,*children=nullptr;
        unsigned count=0;
        const bool ok=XQueryTree(display,child,&root,&parent,&children,&count);
        if(children)XFree(children);
        if(!ok||!parent||parent==root){detach();return false;}
        XClassHint hint{};
        if(!XGetClassHint(display,parent,&hint)){detach();return false;}
        const bool qtractor=hint.res_class&&std::strcmp(hint.res_class,"Qtractor")==0;
        if(hint.res_name)XFree(hint.res_name);
        if(hint.res_class)XFree(hint.res_class);
        if(!qtractor){detach();return false;}
        XSelectInput(display,parent,StructureNotifyMask);
        XFlush(display);
        return true;
    }
    void idle(unsigned width,unsigned height){
        if(!display)return;
        int w=0,h=0;
        while(XPending(display)){
            XEvent event;
            XNextEvent(display,&event);
            if(event.type==DestroyNotify){detach();return;}
            if(event.type!=ConfigureNotify||event.xconfigure.window!=parent)continue;
            w=event.xconfigure.width;h=event.xconfigure.height;
        }
        // Coalesce all outstanding ConfigureNotify events. If the host has
        // already resized the child normally, no change is needed.
        if(w>1&&h>1&&(unsigned(w)!=width||unsigned(h)!=height)){
            XResizeWindow(display,child,unsigned(w),unsigned(h));
            XFlush(display);
        }
    }
};
#endif
START_NAMESPACE_DISTRHO
#ifdef __APPLE__
void closeEditorWebView(WebViewHandle);
#else
static void closeEditorWebView(WebViewHandle w){webViewDestroy(w);}
#endif
namespace fs=std::filesystem;
static fs::path editorPage(){
    fs::path file=fs::u8path(getBinaryFilename());
    fs::path page=file.parent_path().parent_path()/"Resources"/"index.html";
#ifndef __APPLE__
    if(file.extension()==".clap")page=file.parent_path()/"SINTEZ-UI"/"index.html";
#endif
    return page;
}
static Text location(){
    Text path=editorPage().generic_u8string(),url="file://";
    if(path.front()!='/')url+='/';
    for(unsigned char c:path){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||std::strchr("-_.~/:",c))url+=c;
        else{char code[4];std::snprintf(code,4,"%%%02X",c);url+=code;}
    }
    return url;
}
class View final:public UI {
#if defined(__linux__) && defined(HAVE_X11)
    QtractorFrame frame;
#endif
    Synth* synth=nullptr;
    WebViewHandle web=nullptr;
    bool started=false,ready=false;
    std::deque<Text> input;
    std::map<int,int> notes;
    Text dialogName;
    bool latch=false;
    J dialog;
    uint32_t version=0;
    uint expandedWidth=0,expandedHeight=0,foldedHeight=0;
    void keyboardSize(bool show){
        // Keep a user-sized frame intact across a hide/show pair. A DAW
        // may deny or constrain a resize, or the user may resize while folded.
        const uint w=getWidth(),h=getHeight();
        const uint compact=uint(w*890./1536.);
        if(!show){
            expandedWidth=w;expandedHeight=h;foldedHeight=std::min(h,compact);
            if(foldedHeight!=h)setSize(w,foldedHeight);
            return;
        }
        const uint regular=w==DISTRHO_UI_DEFAULT_WIDTH
            ?DISTRHO_UI_DEFAULT_HEIGHT:uint(w*(1024./1536.)+.5);
        const uint height=w==expandedWidth&&(h==foldedHeight||h==expandedHeight)
            ?expandedHeight:regular;
        expandedWidth=0;
        if(h!=height)setSize(w,height);
    }
    float last[725]{};
    Values trace;
    int previous=-1;
    std::chrono::steady_clock::time_point tick{};
    void js(const Text& s){if(web)webViewEvaluateJS(web,s.c_str());}
    void reply(int seq,const Text& data="true",const Text& error=""){
        js("pluginReply("+std::to_string(seq)+","+(error.empty()?data:"null")+","+quote(error)+")");
    }
    void send(int s,int a,int b){
        if(!synth->display.toHost.push({s,a,b,0}))synth->panic();
    }
    void library(int seq,const char* path){
        // Read once per plug-in instance on the UI thread, alongside imported banks.
        const bool opening=path!=nullptr;
        Text factory;
        if(!opening && synth->patches.empty()){
            factory=(editorPage().parent_path()/"SINTEZ Factory.sintez").u8string();
            path=factory.c_str();
        }
        int first=-1;Text errors;
        if(path&&!synth->paths.count(path)){
            formats::Library lib;
#ifdef _WIN32
            std::ifstream in(fs::u8path(path),std::ios::binary|std::ios::ate);
            auto n=in.tellg();
            if(n<0||size_t(n)>formats::maxArchive)return reply(seq,"null","Cannot open this file");
            std::vector<uint8_t> bytes(size_t(n),0);in.seekg(0);
            if(!in.read((char*)bytes.data(),n))return reply(seq,"null","Cannot read file");
            formats::decode(bytes,path,lib,0);
#else
            formats::readPath(path,lib);
#endif
            if(!lib.presets.empty()){synth->paths.insert(path);if(opening)first=int(synth->patches.size());}
            for(auto& err:lib.errors){if(errors.size())errors+=',';errors+=quote(err.error);}
            fs::path file=fs::u8path(path).filename();
            for(auto& p:lib.presets){
                Values v;Text why;formats::playableValues(p,v,why);
                if(synth->catalog.size())synth->catalog+=',';
                synth->catalog+="{\"id\":"+std::to_string(synth->patches.size())+",\"name\":"+quote(p.name)+
                    ",\"file\":"+quote(file.u8string())+",\"bank\":"+quote(p.bank.empty()?file.stem().u8string():p.bank)+
                    ",\"reason\":"+quote(why)+",\"legacy\":"+(p.declaredCount==714?"true":"false")+"}";
                synth->patches.push_back(std::move(p));
            }
        }
        reply(seq,"{\"list\":["+synth->catalog+"],\"first\":"+std::to_string(first)+",\"errors\":["+errors+"]}");
    }
    void uiFileBrowserSelected(const char* path)override{
        J d=std::move(dialog);dialog=J{};
        int seq=int(field(d,"seq").number());
        if(!path||!*path)return reply(seq,"false");
        if(field(d,"op").s=="open")return library(seq,path);
        auto file=fs::u8path(path);if(!file.has_extension())file+=".sintez";
        if(formats::suffix(file.u8string())!=".sintez")return reply(seq,"null","Choose a .sintez file");
        Text error;
        auto raw=formats::exportSintez(file.stem().u8string(),decode(d),error);
        if(raw.empty())return reply(seq,"null",error.empty()?"Cannot export":error);
#ifdef _WIN32
        auto f=_wfopen(file.c_str(),L"wbx");
#else
        auto f=std::fopen(file.c_str(),"wbx");
#endif
        if(!f)return reply(seq,"null","Choose a new, writable file");
        bool ok=std::fwrite(raw.data(),1,raw.size(),f)==raw.size();
        if(std::fclose(f)||!ok)return reply(seq,"null","Write failed");
        reply(seq,quote(file.filename().u8string()));
    }
    void handle(const Text& msg){
        J d;if(!json::Parser().parse(msg.data(),msg.size(),d))return;
        auto num=[&](const char* k){return int(field(d,k).number());};
        int seq=num("seq"),id=num("id");Text op=field(d,"op").s;
        if(op=="ready"){
            version=synth->restored.load();ready=true;
            // The editor can recognise a host's decimal display precision
            // only for fields the host actually exposes to automation.
            Text automated="[";
            for(int i:automation()){
                last[i]=synth->read(i);
                if(automated.size()>1)automated+=',';
                automated+=std::to_string(i);
            }
            return reply(seq,"{\"error\":\"\",\"check\":false,\"prefs\":"+synth->prefs+",\"midi\":1,\"automation\":"+automated+"],\"patch\":"+synth->patch()+"}");
        }
        if(op=="update"){
            auto v=decode(d);bool replace=field(d,"replace").b;
            // Do not roll back host movements that have not reached this view yet.
            for(int i:automation())if(!replace&&i<v.size()&&last[i]==v[i])v[i]=synth->read(i);
            auto why=synth->change(v,field(d,"name").s,replace);
            if(!why.empty())return reply(seq,"null",why);
            for(unsigned k=0;k<automation().size();k++){
                int i=automation()[k];if(i>=v.size()||last[i]==v[i])continue;
                last[i]=v[i];editParameter(k,true);setParameterValue(k,v[i]);editParameter(k,false);
            }
        }else if(op=="banks")return library(seq,nullptr);
        else if(op=="open"||op=="save"){
            if(dialog.get("seq"))return reply(seq,"false");
            FileBrowserOptions opts;
            opts.saving=op=="save";opts.title=opts.saving?"Save SINTEZ preset":"Open preset or bank";
            dialogName="SINTEZ - Edit.sintez";if(opts.saving)opts.defaultName=dialogName.c_str();
            dialog=d;
            if(openFileBrowser(opts))return;
            dialog=J{};return reply(seq,"null","File browser unavailable");
        }else if(op=="preset"){
            Values v;Text why;
            if(id<0||id>=synth->patches.size())return reply(seq,"null","Unknown preset");
            if(!formats::playableValues(synth->patches[id],v,why))return reply(seq,"null",why);
            return reply(seq,numbers(v));
        }else if(op=="waves"){
            auto w=std::make_unique<HarmonicWave>();Text bank="[";
            for(int i=0;i<49&&w->prepare(i);i++){
                Values cycle;for(int j=0;j<=256;j++)cycle.push_back(w->sampleRaw((j%256)*16,0));
                if(i)bank+=',';bank+=numbers(cycle);
            }
            return reply(seq,bank+"]");
        }else if(op=="measure"){
            // Plot inputs are compact display requests, never patches or host edits.
            const auto& input=field(d,"v");
            const auto n=input.items.size();
            if(input.type!=J::Array||(n!=1&&n!=4&&n!=9))return reply(seq,"[]");
            Values values;values.reserve(n);
            for(const auto& item:input.items){
                if(!item.isNumber())return reply(seq,"[]");
                const auto x=item.number();
                if(!std::isfinite(x)||x<0||x>1)return reply(seq,"[]");
                values.push_back(float(x));
            }
            return reply(seq,numbers(plots::measure(values)));
        }else if(op=="oscTrace"){
            auto v=decode(d);if(v.empty())return reply(seq,"[]");
            int osc=std::clamp(num("osc"),0,3);synth->display.tap.selected=osc;
            return reply(seq,numbers(scope::reference(v,osc)));
        }else if(op=="note"){
            if(notes.count(id)){send(128,notes[id],0);notes.erase(id);}
            if(num("velocity")>0){notes[id]=num("n");send(144,notes[id],std::min(num("velocity"),127));}
        }else if(op=="wheel"){
            int v=num("value");if(field(d,"bend").b)send(224,v&127,(v>>7)&127);else send(176,1,v&127);
        }else if(op=="panic"){notes.clear();synth->panic();}
        else if(op=="hold"){latch=field(d,"value").b;send(176,64,latch?127:0);}
        else if(op=="prefs"){
            Text data;json::dump(data,field(d,"prefs"));synth->prefs=std::move(data);
        }
        else if(op=="keyboardSize")keyboardSize(field(d,"show").b);
        else if(op=="log")std::fprintf(stderr,"SINTEZ: %s\n",field(d,"text").s.c_str());
        reply(seq);
    }
    void refresh(){
        auto& a=synth->display;
        Text script;
        if(version!=synth->restored.load()){
            version=synth->restored.load();script+="pluginPatch("+synth->patch()+");";
        }
        std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(9);
        bool changed=false;
        for(int i:automation()){
            float f=synth->read(i);if(f==last[i])continue;
            if(!changed)s<<"pluginParams([";
            changed=true;last[i]=f;s<<i<<','<<f<<',';
        }
        if(changed)s<<"]);";
        RealtimePlayer::Midi m;
        while(a.fromHost.pop(m))s<<"external("<<m.status<<','<<m.data1<<','<<m.data2<<");";
        float l=a.peaks[0].exchange(0),r=a.peaks[1].exchange(0);
        std::array<float,Display::points> spectrum;
        bool active=a.spectrum(spectrum,l>1.e-5||r>1.e-5);
        s<<"meter("<<l<<','<<r<<",0,"<<a.frame.load()<<",[";
        if(active)for(auto x:spectrum)s<<int(255*x+.5)<<',';
        s<<"],[";
        if(a.tap.ready.load()){
            auto& x=a.tap.sample;
            if(previous!=x.osc)trace.clear();
            previous=x.osc;trace=scope::trace(x,trace);
            s<<x.osc<<",[";
            for(float f:trace)s<<int(f*4096)<<',';
            s<<"],[";
            for(int i=0;i<725;i++)if(std::abs(x.offset[i])>.0001)s<<i<<','<<x.offset[i]<<',';
            s<<"]";a.tap.ready=false;
        }
        s<<"]);";js(script+s.str());
    }
    void parameterChanged(uint32_t,float)override{}
    void onResize(const ResizeEvent& e)override{
        UI::onResize(e);if(web)webViewResize(web,e.size.getWidth(),e.size.getHeight(),getScaleFactor());
    }
    void uiIdle()override{
        if(!started&&synth&&getWindow().getNativeWindowHandle()){
            started=true;
#if defined(__linux__) && defined(HAVE_X11)
            if(frame.attach(getWindow().getNativeWindowHandle()))
                setGeometryConstraints(600,347);
#endif
            WebViewOptions opts([](void* p,char* msg){if(msg)static_cast<View*>(p)->input.emplace_back(msg);},this);
            web=webViewCreate(location().c_str(),getWindow().getNativeWindowHandle(),getWidth(),getHeight(),getScaleFactor(),opts);
            synth->display.visible=web!=nullptr;
        }
        if(!web)return;
#if defined(__linux__) && defined(HAVE_X11)
        frame.idle(getWidth(),getHeight());
#endif
        webViewIdle(web);
        for(int i=0;i<48&&!input.empty();i++){
            auto msg=std::move(input.front());input.pop_front();handle(msg);
        }
        auto now=std::chrono::steady_clock::now();
        if(ready&&now-tick>=std::chrono::milliseconds(30)){tick=now;refresh();}
    }
public:
    View():UI(){
        synth=static_cast<Synth*>(getPluginInstancePointer());
        setGeometryConstraints(750,430);
    }
    ~View()override{
        if(synth&&started){
            for(auto& n:notes)send(128,n.second,0);
            if(latch)send(176,64,0);
            synth->display.visible=false;
        }
        if(web)closeEditorWebView(web);
    }
};
UI* createUI(){return new View;}
END_NAMESPACE_DISTRHO
