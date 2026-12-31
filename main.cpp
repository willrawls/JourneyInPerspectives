#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include "perspectives.h"
#include "art.h"
#include "connections.h"
#include <functional>
#include <sstream>
#include "dialog_theme.h"
#include "journeys.h"
#include "guide.h"
#include "prompt.h"
#include "tours.h"
#include <winrt/Windows.UI.Shell.h>

static filesystem::path supportProgram(const filesystem::path& dir){
    auto packaged=dir/L"JourneySupport.exe";
    return filesystem::exists(packaged)?packaged:filesystem::path(L"pythonw.exe");
}

#include "pictures.h"

static winrt::fire_and_forget requestPin(HWND window){
    using namespace winrt::Windows::UI::Shell;
    try{
        if(winrt::try_get_activation_factory<TaskbarManager,ITaskbarManagerDesktopAppSupportStatics>()){
            auto manager=TaskbarManager::GetDefault();
            if(co_await manager.IsCurrentAppPinnedAsync())co_return;
            if(manager.IsPinningAllowed()){
                co_await manager.RequestPinCurrentAppAsync();
                co_return;
            }
        }
    }catch(const winrt::hresult_error&){}
    if(IsWindow(window))Panels::notify(window,L"To pin Journey in Perspectives, right-click its running icon on the Windows taskbar and choose Pin to taskbar if available.",L"Taskbar shortcut",MB_OK|MB_ICONINFORMATION);
}

enum Action {Prompt,Collections,ExportPack,ImportPack,InterpretView,Investigate,Story,HelpTopic,ControlsTable,GuidePdf,ForwardVisit,RecordJourney,BrowseJourneys,PauseReplay,EndReplay,StayHere,Drift,RenameExplorer,EditProfile,DeleteProfile,SelectionPage,ConfirmEntry,RandomCount,ChoiceMode,ToggleChoice,AxisHit,NodeHit,Enter,Previous,Start,ObserverA,ObserverB,Choose,Compare,Frame,Weight,
             Timeline,Play,Trails,Help,Save,Restore,Reset,Close,Rate,Hide,Bank,Full,Detail,MapView,Create,Follow};
struct Hit {R rect; Action action; int index;};
struct App: Connections {
    Art art;
    Pictures pictures;
    void toggleCard(){detail=!detail;pictures.save(detail);dirty=true;}
    filesystem::path personal;
    bool artOnly=false,ambient=true;
    float idleFrame=0,zoomGoal=0;
    struct Background {
        int focus=-1,view=-1,second=-1;
        bool inside=false,compare=false,generated=false;
        bool operator==(const Background&)const=default;
    } shown;
    int portalTarget=-1;
    bool blendChanges=true;
    HWND hwnd{};
    bool full=false,detail=true;
    WINDOWPLACEMENT saved{sizeof(WINDOWPLACEMENT)};
    void fullscreen(){
        DWORD style=DWORD(GetWindowLongPtr(hwnd,GWL_STYLE));
        if(!full){
            GetWindowPlacement(hwnd,&saved);
            MONITORINFO info{sizeof(MONITORINFO)};
            if(!GetMonitorInfo(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&info))return;
            auto r=info.rcMonitor;
            SetWindowLongPtr(hwnd,GWL_STYLE,(style&~WS_OVERLAPPEDWINDOW)|WS_POPUP);
            SetWindowPos(hwnd,GetForegroundWindow()==hwnd?HWND_TOPMOST:HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
        }else{
            SetWindowLongPtr(hwnd,GWL_STYLE,(style&~WS_POPUP)|WS_OVERLAPPEDWINDOW);
            SetWindowPlacement(hwnd,&saved);
            SetWindowPos(hwnd,HWND_NOTOPMOST,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE);
        }
        full=!full;dirty=true;
    }
    World world;
    State s;
    vector<Visit> history,forwardVisits;
    vector<State> marks;
    Visit visit()const{return {s,selected,bankStart,lastAxis,cruising,detail,clean,artOnly};}
    void restoreVisit(const Visit& v){
        s=v.state;selected=v.selected;bankStart=v.bank;lastAxis=v.axis;
        cruising=v.cruise;clean=v.clean;artOnly=v.artOnly;
        zoomGoal=0;flight={};arrival=1;arrived=0;dirty=true;
    }
    void remember(){history.push_back(visit());forwardVisits.clear();}
    filesystem::path file;
    vector<Hit> hits;
    int selected=0,menu=0;
    bool playing=false,trails=true,looking=false,clean=false,dirty=true;
    float speed=1,arrival=1;
    P mouse{};
    Hit drag{{},Close,0};
    ULONGLONG last=0;
    const Node& node(int i) const{return world.nodes[i];}
    Journeys journeys;
    Moment beforeReplay;
    bool wasPlaying=false;
    Moment moment()const{
        return {visit(),flight,ambientTime,arrival,ambient,art.procedural,art.useSketch,trails};
    }
    void showMoment(const Moment& m){
        restoreVisit(m.v);flight=m.flight;ambientTime=m.clock;arrival=m.arrival;
        ambient=m.drift;art.procedural=m.generated;art.useSketch=m.sketch;trails=m.trails;
    }
    void exitReplay(bool stay=false){
        journeys.in.close();journeys.in.clear();
        if(stay){
            repairView(s);
            history.push_back(beforeReplay.v);forwardVisits.clear();
        }else{showMoment(beforeReplay);playing=wasPlaying;}
        dirty=true;
    }
    void replayTick(ULONGLONG ms){
        try{
            Moment m;
            if(journeys.advance(ms,m))showMoment(m);
        }catch(...){
            exitReplay();
            Panels::notify(hwnd,L"The journey is incomplete or damaged.",L"Replay",MB_ICONWARNING);
        }
    }
    void replay(const filesystem::path& path){
        beforeReplay=moment();wasPlaying=playing;
        try{
            journeys.open(path,world);
            menu=0;playing=false;looking=false;drag.action=Close;replayTick(0);
        }catch(...){
            if(journeys.replaying())journeys.in.close();
            journeys.in.clear();
            Panels::notify(hwnd,L"This journey is damaged or needs its original source library.",L"Replay",MB_ICONWARNING);
        }
    }
    filesystem::path recordingDir()const{
        return journeyFolder(personal.parent_path(),activeCollection);
    }
    void ensureTours(int extra=0,int minutes=0){
        if(extra||(!activeCollection.empty()&&collections.contains(activeCollection)))
            generateTours(world,recordingDir(),activeCollection,extra,minutes);
    }
    void recycleJourney(const filesystem::path& targetPath){
        check(targetPath.extension()==L".jip"&&filesystem::is_regular_file(targetPath)&&!filesystem::is_symlink(targetPath));
        winrt::com_ptr<IFileOperation> op;
        winrt::check_hresult(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(op.put())));
        winrt::check_hresult(op->SetOwnerWindow(hwnd));
        winrt::check_hresult(op->SetOperationFlags(FOFX_RECYCLEONDELETE|FOF_ALLOWUNDO|FOF_WANTNUKEWARNING|FOF_NOCONFIRMATION|FOF_SILENT|FOF_NOERRORUI));
        winrt::com_ptr<IShellItem> item;
        winrt::check_hresult(SHCreateItemFromParsingName(targetPath.c_str(),nullptr,IID_PPV_ARGS(item.put())));
        winrt::check_hresult(op->DeleteItem(item.get(),nullptr));
        winrt::check_hresult(op->PerformOperations());
        check(!filesystem::exists(targetPath));
    }
    void recordError(){
        if(journeys.recording())journeys.out.close();
        journeys.out.clear();
        Panels::notify(hwnd,L"Could not save this journey. Check available space and write access to the Journeys folder.",L"Recording",MB_ICONWARNING);
    }
    void record(){
        dirty=true;
        try{
            if(journeys.recording())journeys.finish(world,moment());
            else{
                check(!personal.empty());
                journeys.begin(recordingDir(),moment());
            }
        }catch(...){recordError();}
    }
    bool browsing=false;
    void browse(){
        if(journeys.recording()||journeys.replaying()||browsing)return;
        browsing=true;
        try{
            check(!personal.empty());
            journeys.earlier=false;
            journeys.collection=activeCollection;
            journeys.canGenerate=activeCollection.empty()||collections.contains(activeCollection);
            bool seed=true;
            for(;;){
                auto earlier=journeys.earlier;
                if(seed){
                    try{ensureTours();}
                    catch(...){Panels::notify(hwnd,L"Could not generate the starter journeys. Check the collection and available disk space.",L"Journeys",MB_ICONWARNING);}
                    seed=false;
                }
                journeys.list(earlier?personal.parent_path()/L"Journeys":recordingDir(),world);
                auto choice=DialogBoxParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(102),hwnd,Journeys::dialog,LPARAM(&journeys));
                check(choice!=-1);
                if(earlier!=journeys.earlier)continue;
                if(journeys.requested){
                    auto oldPointer=SetCursor(LoadCursor(nullptr,IDC_WAIT));
                    try{ensureTours(journeys.requested,journeys.minutes);}
                    catch(...){Panels::notify(hwnd,L"Could not finish generating journeys. Check available disk space.",L"Journeys",MB_ICONWARNING);}
                    SetCursor(oldPointer);
                    continue;
                }
                if(journeys.removeIndex>=0){
                    try{recycleJourney(journeys.files.at(journeys.removeIndex));}
                    catch(...){Panels::notify(hwnd,L"Could not move the recording to the Recycle Bin.",L"Journeys",MB_ICONWARNING);}
                    continue;
                }
                if(choice==-2)record();
                if(choice<=-3){
                    try{launchPdf(recordedReading(journeys.files.at(size_t(-choice-3))));}
                    catch(...){Panels::notify(hwnd,L"This journey is damaged or needs its original source library.",L"Interpret",MB_ICONWARNING);}
                }
                if(choice>0)replay(journeys.files.at(size_t(choice-1)));
                break;
            }
        }catch(...){Panels::notify(hwnd,L"Could not open saved journeys.",L"Journeys",MB_ICONWARNING);}
        browsing=false;dirty=true;
    }
    void replayControl(Action a){
        if(a==EndReplay)exitReplay();
        else if(a==StayHere)exitReplay(true);
        else if(a==PauseReplay&&!journeys.ended())journeys.paused=!journeys.paused;
        dirty=true;
    }
    void journeyControls(){
        if(journeys.replaying()){
            hits.clear();
            if(!clean)box({0,0,W,59},0x0b1422);
            float x=(W-500)/2;
            if(!clean){
                label(world.observerTitle(s.view),{18,8,x-6,51},17,gold,true);
                label(world.title(s.focus),{x+505,8,W-110,51},15,sky,true);
            }
            box({x,8,x+500,54},0x0b1422,8);
            label((journeys.ended()?S(L"End   "):S(L"Replay   "))+Journeys::timeLabel(journeys.stamp)+L" / "+Journeys::timeLabel(journeys.duration),
                {x+12,12,x+176,50},13,sky,true);
            button({W-106,13,W-12,47},L"Interpret",InterpretView,true);
            if(!journeys.ended())button({x+178,14,x+268,48},journeys.paused?L"Resume":L"Pause",PauseReplay);
            button({x+275,14,x+384,48},L"Explore here",StayHere,true);
            button({x+391,14,x+492,48},L"Exit   Esc",EndReplay);
        }else if(journeys.recording()){
            button({50,13,238,47},L"Stop recording   "+Journeys::timeLabel(journeys.stamp),RecordJourney,true);
        }else if(!clean){
            button({50,13,135,47},L"Record",RecordJourney);
            button({141,13,243,47},L"Journeys",BrowseJourneys);
        }
    }
    void reset(){
        cruising=false;lastAxis=-1;bankStart=0;
        zoomGoal=0;flight={};s=State{};s.focus=world.id(L"You");s.second=min(2,int(world.obs.size())-1);
        selected=s.focus;history.clear();forwardVisits.clear();menu=0;playing=false;arrival=1;
    }
    void bookmarks(bool save){
        if(file.empty())return;
        if(save){
            ofstream out(file);
            for(auto& m:marks){
                out<<winrt::to_string(node(m.focus).name)<<'\n'<<m.view<<' '<<m.second<<' '<<m.compare<<' '<<m.frame;
                for(auto w:m.weight)out<<' '<<w;
                out<<' '<<m.time<<' '<<m.yaw<<' '<<m.pitch<<' '<<m.zoom<<' '<<m.eye.x<<' '<<m.eye.y<<' '<<m.eye.z<<' '<<m.bank<<' '<<m.inside;
                if(m.attention>=0)out<<" -1 "<<m.attention;
                for(auto [k,v]:m.pivots)out<<' '<<k<<' '<<v;
                out<<'\n';
            }
            out.flush();
            if(!out)Panels::notify(hwnd,L"Could not save local bookmarks.",L"Journey",MB_OK);
        }else{
            ifstream in(file);string name,row;
            while(getline(in,name)&&getline(in,row)&&marks.size()<8){
                State m;istringstream stream(row);
                stream>>m.view>>m.second>>m.compare>>m.frame;
                for(auto& w:m.weight)stream>>w;
                if(!(stream>>m.time>>m.yaw>>m.pitch>>m.zoom>>m.eye.x>>m.eye.y>>m.eye.z))continue;
                if(stream>>m.bank){if(!(stream>>m.inside)||m.bank<0||m.bank>=5)continue;}
                int k;float angle;
                while(stream>>k>>angle)if(isfinite(angle)){
                    if(k>=0&&k<world.count())m.pivots[k]=angle;
                    if(k==-1&&angle>=0&&angle<world.count())m.attention=int(angle);
                }
                auto it=world.ids.find(World::keyName(winrt::to_hstring(name).c_str()));
                if(it==world.ids.end()||m.view<0||m.second<0||max(m.view,m.second)>=int(world.obs.size())||
                   m.frame<0||m.frame>3||m.weight[m.frame]<=0||m.zoom<=0)continue;
                m.focus=it->second;repairView(m);
                if(m.visible(world,m.focus))marks.push_back(m);
            }
        }
    }
    void enter(int i){
        flight={};
        menu=0;
        if(i!=s.focus){
            remember();
            s.arrive(i);arrival=0;
            if(world.dimension(i)>=0)lastAxis=s.attention=world.dimension(i);
        }
        zoomGoal=0;selected=i;s.eye={};s.zoom=1;
    }
    void previous(bool forward=false){
        auto& from=forward?forwardVisits:history;
        auto& to=forward?history:forwardVisits;
        flight={};zoomGoal=0;
        dirty=true;
        if(from.empty()){selected=s.focus;return;}
        to.push_back(visit());restoreVisit(from.back());from.pop_back();
    }
    void home(){
        reset();artOnly=clean=false;
        if(latest.point>=0){
            s.arrive(s.focus);s.sourceOnly=true;chooseAxis(latest.dimension);
            s.face(s.direction(world,latest.point,s.view,s.time));
        }
    }
    void hit(R r,Action a,int i=0){hits.push_back({r,a,i});}
    void button(R r,const S& title,Action a,bool active=false,int i=0){
        bool hover=inside(r,mouse);
        box(r,active?0x204555:hover?0x213246:card,6);
        outline(r,active?0x398294:hover?0x486077:edge,6);
        label(title,r,13,active?sky:white,true,true);
        hit(r,a,i);
    }
    void change(Hit h,P p){
        float f=clamp((p.x-h.rect.left)/(h.rect.right-h.rect.left),0.f,1.f);
        if(h.action==Timeline){s.time=f;playing=false;}
        if(h.action==Weight){
            setInfluence(h.index,f<.025f?0:f>.975f?1:f);
        }
    }
    void setInfluence(int g,float value){
        int focus=s.focus;
        auto before=visit();s.setWeight(world,g,value);
        if(focus!=s.focus){history.push_back(before);forwardVisits.clear();flight={};}
        if(focus!=s.focus||!s.visible(world,selected))selected=s.focus;
    }
    Hit pendingClick{{},Close,0};
    bool leftPending=false,pendingDouble=false;
    void pointerDown(P p,bool left,bool twice=false){
        if(menu||journeys.replaying()){
            if(left)click(p,twice);
            return;
        }
        if(left){
            auto it=find_if(hits.rbegin(),hits.rend(),[&](auto h){return inside(h.rect,p);});
            if(it!=hits.rend()&&(it->action==Weight||it->action==Timeline)){click(p,twice);return;}
            pendingClick=it==hits.rend()?Hit{{},Close,0}:*it;
        }
        mouse=p;looking=true;leftPending=left;pendingDouble=twice;
        SetCapture(hwnd);
    }
    void pointerMove(P p){
        if(looking){
            float dx=p.x-mouse.x,dy=p.y-mouse.y;
            if(leftPending&&dx*dx+dy*dy<16)return;
            leftPending=false;
            s.yaw+=dx*.008f;
            s.pitch=clamp(s.pitch+dy*.008f,-1.5707963f,1.5707963f);
        }
        if(drag.action!=Close)change(drag,p);
        mouse=p;dirty=true;
    }
    void pointerUp(P p,bool left){
        if(looking)pointerMove(p);
        bool activate=left&&leftPending&&looking&&!menu&&!journeys.replaying();
        leftPending=looking=false;
        ReleaseCapture();
        if(activate){
            dirty=true;
            if(pendingDouble&&(pendingClick.action==Investigate||pendingClick.action==InterpretView||pendingClick.action==Story||
                pendingClick.action==RecordJourney||pendingClick.action==BrowseJourneys))return;
            applyAction(pendingClick,p,pendingDouble);
        }
    }
    void click(P p,bool twice){
        dirty=true;
        if(menu==6){
            float size=min(W-340,H-70),x=(W-size-292)/2,y=(H-size)/2,l=x+size+32;
            for(int i=0;i<4;i++){
                float t=y+104+i*44.f;
                P pin{x+pins[i].x*size,y+pins[i].y*size};
                if(inside({l,t,l+250,t+38},p)||hypotf(pin.x-p.x,pin.y-p.y)<26){
                    key('1'+i);return;
                }
            }
            menu=0;return;
        }
        auto it=find_if(hits.rbegin(),hits.rend(),[&](auto h){return inside(h.rect,p);});
        if(menu==5||menu==9){
            if(it==hits.rend()||twice)return;
            auto h=*it;
            if(h.action==ConfirmEntry)key(VK_RETURN);
            else if(menu==5){
                if(h.action==RandomCount){randomAxes(world,h.index);selectionPage=0;}
                if(h.action==SelectionPage)selectionPage=h.index;
                if(h.action==ChoiceMode){
                    axisMode=h.index!=0;
                    auto& choices=axisMode?chosenAxes:topics;
                    cursor=choices.empty()?0:choices.front();
                }
                if(h.action==ToggleChoice){
                    axisMode=h.index<0;cursor=axisMode?-1-h.index:h.index;toggleChoice(cursor);
                }
            }
            return;
        }
        if(it==hits.rend()){menu=0;return;}
        if(twice&&(it->action==Investigate||it->action==InterpretView||it->action==Story))return;
        if(journeys.replaying()&&it->action!=InterpretView){replayControl(it->action);return;}
        if(twice&&(it->action==RecordJourney||it->action==BrowseJourneys))return;
        applyAction(*it,p,twice);
    }
    void applyAction(Hit h,P p,bool twice=false){
        int i=h.index,old=menu;menu=0;
        if(h.action==Weight||h.action==Restore)flight={};
        switch(h.action){
        case RecordJourney:record();break;
        case BrowseJourneys:browse();break;
        case PauseReplay:case StayHere:case EndReplay:replayControl(h.action);break;
        case RenameExplorer:beginName();break;
        case EditProfile:beginObserver(i,old==2);break;
        case DeleteProfile:deleteProfile(i,old);break;
        case SelectionPage:case ConfirmEntry:case RandomCount:case ChoiceMode:case ToggleChoice:break;
        case AxisHit:
            if(twice&&i>=100&&world.ids.contains(world.dimensions[i]))enter(world.id(world.dimensions[i]));
            chooseAxis(i);pictures.preview=i;break;
        case NodeHit:
            if(twice&&i!=selected)break;
            if(twice||selected==i||clean)enter(i);
            else{selected=i;if(s.inside)s.face(s.direction(world,i,s.view,s.time));}
            break;
        case Enter: enter(selected);break;
        case ForwardVisit:previous(true);break;
        case Previous: previous();break;
        case Start:home();break;
        case Reset:enter(s.focus);s.yaw=s.inside?0.f:.55f;s.pitch=s.inside?0.f:.31f;break;
        case ObserverA:menu=old;openMenu(1);break;
        case ObserverB:menu=old;openMenu(2);break;
        case Choose:(old==2?s.second:s.view)=i;selected=s.focus;break;
        case Compare:s.compare=!s.compare;
            repairView(s);break;
        case Frame:s.frame=i;if(!s.weight[i])s.weight[i]=1;break;
        case Weight:case Timeline:drag=h;SetCapture(hwnd);change(h,p);break;
        case Play:playing=!playing;break;
        case Rate:speed=speed==1?2.f:speed==2?-1.f:1.f;break;
        case Drift:ambient=!ambient;break;
        case Trails:trails=!trails;break;
        case Help:helpIndex=0;menu=old==3?0:3;break;
        case GuidePdf:menu=3;launchPdf(guideData());break;
        case ControlsTable:menu=3;showControls();break;
        case HelpTopic:helpIndex=i;menu=3;break;
        case Prompt:previewPrompt();break;
        case Collections:library();break;
        case ExportPack:sharing(true);break;
        case ImportPack:sharing(false);break;
        case InterpretView:interpretView();break;
        case Investigate:investigate();break;
        case Story:story();break;
        case Follow:enter(i);break;
        case Create:beginObserver();break;
        case MapView:toggleMap();break;
        case Full:fullscreen();break;
        case Detail:toggleCard();break;
        case Bank:s.bank=(s.bank+1)%5;break;
        case Hide:clean=!clean;break;
        case Save:menu=old;openMenu(4);break;
        case Restore:
            if(i<0){
                marks.insert(marks.begin(),s);if(marks.size()>8)marks.pop_back();
                bookmarks(true);menu=4;
            }else{if(s.focus!=marks[i].focus)remember();zoomGoal=0;s=marks[i];lastAxis=s.attention;selected=s.focus;playing=false;}
            break;
        default:break;
        }
    }
    void toggleMap(){
        zoomGoal=0;flight={};selected=s.focus;
        if(!s.inside){s.arrive(s.focus);}
        else{s.inside=false;s.yaw=.55f;s.pitch=.31f;s.eye={};s.zoom=1;}
    }
    int rowIndex=0;
    vector<int> availableObservers()const{
        vector<int> result;
        for(int i=0;i<int(world.obs.size());i++)if(!world.obs[i].removed)result.push_back(i);
        return result;
    }
    int rowCount() const {return menu==4?int(marks.size()+1):int(availableObservers().size());}
    void repairView(State& state)const{
        if(world.obs[state.view].removed)state.view=0;
        if(world.obs[state.second].removed)state.second=0;
        if(state.compare&&state.view==state.second){
            do{state.second=(state.second+1)%int(world.obs.size());}while(world.obs[state.second].removed);
        }
    }
    void deleteProfile(int id,int old){
        menu=old;
        if(!world.obs.at(id).editable())return;
        S question=L"Delete "+world.observerTitle(id)+L" from your perspectives?\n\nPrevious recordings can still replay it. Its definition remains in the library history.";
        if(Panels::notify(hwnd,question.c_str(),L"Delete perspective",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
        if(!removeObserver(world,id,personal)){
            Panels::notify(hwnd,message.c_str(),L"Delete perspective",MB_ICONWARNING);return;
        }
        repairView(s);
        for(auto& m:marks)repairView(m);
        for(auto& v:history)repairView(v.state);
        for(auto& v:forwardVisits)repairView(v.state);
        rowIndex=min(rowIndex,rowCount()-1);hits.clear();dirty=true;
    }
    void openMenu(int which){
        menu=menu==which?0:which;
        rowIndex=0;
        if(menu==1||menu==2){
            auto ids=availableObservers();
            auto it=find(ids.begin(),ids.end(),menu==1?s.view:s.second);
            if(it!=ids.end())rowIndex=int(it-ids.begin());
        }
    }
    bool readName(const filesystem::path& path){
        ifstream in(path,ios::binary);
        string line;
        if(!getline(in,line)||line.size()>128)return false;
        try{
            S name=sources::trim(winrt::to_hstring(line).c_str());
            if(name.empty()||name.size()>24)return false;
            world.explorer=name;
            return true;
        }catch(const winrt::hresult_error&){return false;}
    }
    bool selectName=false;
    void beginName(){
        hits.clear();selectName=false;menu=9;draft.clear();message.clear();dirty=true;
    }
    void saveName(const filesystem::path& path){
        S name=sources::trim(draft);
        if(name.empty())name=world.explorer;
        if(path.empty()||personal.empty()){message=L"Local profile storage is unavailable.";return;}
        auto temp=path;temp+=L".tmp";
        ofstream out(temp,ios::binary);
        out<<winrt::to_string(name);out.close();
        if(!out||!MoveFileEx(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING)){
            message=L"Could not save your name. Clear it and press Enter to keep the current name.";return;
        }
        world.explorer=name;menu=0;dirty=true;
    }
    void nameDialog(){
        float x=(W-500)/2,y=(H-286)/2;
        box({0,0,W,H},0x020509,0,.78f);
        box({x,y,x+500,y+286},card,14);outline({x,y,x+500,y+286},edge,14);
        auto row=[&](float top,float height){return R{x+26,y+top,x+474,y+top+height};};
        label(L"What should we call you?",row(16,42),23,white,true);
        label(L"Your starting point and perspective will share this name.",row(60,30),14,dim);
        box(row(99,44),0x060e19,6);outline(row(99,44),sky,6);
        if(selectName)box(row(99,44),0x205884,6);
        label(L"    "+(draft.empty()?world.explorer:draft+L"│"),row(99,44),17,draft.empty()?dim:white);
        label(message.empty()?L"Saved on this Windows account. Change it with Ctrl+N.":message,
              row(153,32),14,message.empty()?dim:gold);
        button({x+218,y+210,x+474,y+252},draft.empty()?L"Keep current name    Enter":L"Save name    Enter",ConfirmEntry,true);
    }
    void beginObserver(int id=-1,bool secondary=false){
        hits.clear();menu=5;draft.clear();message.clear();cursor=selected;topics={cursor};
        chosenAxes.clear();axisMode=false;dirty=true;
        editing=id;editSecond=secondary;selectionPage=0;selectName=false;
        if(id>=0){
            const auto& o=world.obs.at(id);
            check(o.editable());
            draft=o.display();topics=o.subjects;chosenAxes=o.emphasis;
            axisMode=topics.empty();
            cursor=axisMode?chosenAxes.front():topics.front();
        }
    }
    int choiceCount()const{return axisMode?world.count():int(world.nodes.size());}
    void editor(){
        float x=(W-696)/2,y=(H-508)/2;
        auto rect=[&](float l,float t,float w,float h){return R{x+l,y+t,x+l+w,y+t+h};};
        box({0,0,W,H},0x01040b,0,.79f);
        box(rect(0,0,696,508),card,12);outline(rect(0,0,696,508),edge,12);
        label(editing<0?L"New perspective":L"Edit perspective",rect(22,12,290,36),22,white,true);
        label(L"Based on "+world.observerTitle(editing<0?s.view:world.obs[editing].customBase),rect(318,14,352,32),14,dim);
        box(rect(22,56,652,38),0x060e19,6);outline(rect(22,56,652,38),sky,6);
        if(selectName)box(rect(22,56,652,38),0x205884,6);
        label(draft.empty()?L"Type a name":draft+L"│",rect(34,56,628,38),16,draft.empty()?dim:white);
        label(L"Random:",rect(22,106,90,34),15,sky,true);
        for(int n=5;n<=12;n++)button(rect(114+71.f*(n-5),106,63,34),to_wstring(n),RandomCount,
            topics.empty()&&chosenAxes.size()==size_t(n),n);
        label(L"Replace the selection with this many random axes.",rect(22,144,650,24),13,dim);
        button(rect(22,180,148,30),L"Subjects",ChoiceMode,!axisMode,0);
        button(rect(176,180,148,30),L"Axes",ChoiceMode,axisMode,1);
        label(L"Selected   "+to_wstring(chosenAxes.size())+L" axes   /   "+to_wstring(topics.size())+L" subjects",
              rect(354,180,320,30),14,gold,true);
        auto& choices=axisMode?chosenAxes:topics;
        int count=choiceCount();
        for(int j=-3;j<=3;j++){
            int id=(cursor+j+count)%count;
            auto r=rect(22,307+29.f*j,302,28);
            bool on=find(choices.begin(),choices.end(),id)!=choices.end();
            if(!j||inside(r,mouse))box(r,0x203751,4);
            label((on?L"   ✓   ":L"   ·    ")+(axisMode?world.dimensions[id]:world.title(id)),r,14,on?gold:white,!j);
            hit(r,ToggleChoice,axisMode?-1-id:id);
        }
        int total=int(chosenAxes.size()+topics.size());
        selectionPage=min(selectionPage,max(0,(total-1)/12));
        for(int line=0;line<12;line++){
            int pos=selectionPage*12+line;
            if(pos>=total)break;
            bool axis=pos<int(chosenAxes.size());
            int id=axis?chosenAxes[pos]:topics[pos-chosenAxes.size()];
            auto r=rect(354,214+18.f*line,320,18);
            label((axis?L"Axis   ":L"Point   ")+(axis?world.dimensions[id]:world.title(id)),r,13,axis?gold:white);
            hit(r,ToggleChoice,axis?-1-id:id);
        }
        if(total>12){
            if(selectionPage)button(rect(354,430,86,21),L"Previous",SelectionPage,false,selectionPage-1);
            if((selectionPage+1)*12<total)button(rect(584,430,90,21),L"Next",SelectionPage,false,selectionPage+1);
        }
        label(L"↑ ↓   Browse       Tab or click   Toggle",rect(22,421,324,25),13,sky);
        label(message.empty()?L"Ctrl+A selects the name. Blank + Enter exits.":message,
              rect(22,454,420,35),14,message.empty()?dim:gold);
        button(rect(452,454,222,35),sources::trim(draft).empty()?L"Close    Enter":editing<0?L"Save and switch    Enter":L"Save changes    Enter",ConfirmEntry,true);
    }
    void character(wchar_t c){
        if((menu==5||menu==9)&&selectName&&c>=32&&c!=127){draft.clear();selectName=false;}
        if(menu==9){
            if(c>=32&&c!=127&&draft.size()<24)draft.push_back(c);
            dirty=true;
        }else if(menu==5){
            if(c>=32&&draft.size()<20)draft.push_back(c);
            dirty=true;
        }else if(!menu&&(c=='y'||c=='Y')){beginObserver();dirty=true;}
    }
    filesystem::path chooseFile(bool picture){
        wchar_t path[32768]{};
        OPENFILENAME picker{sizeof(picker)};
        wchar_t exe[32768]{};
        GetModuleFileName(nullptr,exe,32768);
        auto folder=filesystem::path(exe).parent_path();
        if(!picture)picker.lpstrInitialDir=folder.c_str();
        picker.hwndOwner=hwnd;picker.lpstrFile=path;picker.nMaxFile=32768;
        picker.lpstrFilter=picture?L"Sketch\0*.jpg;*.jpeg;*.png\0":L"UTF-8 observations\0*.txt;*.md\0";
        picker.lpstrTitle=picture?L"Choose your original sketch":L"Add a source — one observation per line";
        picker.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
        return GetOpenFileName(&picker)?filesystem::path(path):filesystem::path{};
    }
    void addSource(){
        auto path=chooseFile(false);
        if(path.empty())return;
        try{
            check(!personal.empty()&&filesystem::file_size(path)<=524288);
            ifstream in(path,ios::binary);
            string bytes((istreambuf_iterator<char>(in)),{});
            check(bytes.find('\0')==string::npos&&MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),nullptr,0)>0);
            S text=winrt::to_hstring(bytes).c_str();
            auto j=sources::record(text,world.obs[s.view].name,node(s.focus).name);
            World next=world;
            int first=sources::apply(next,j);
            int count=int(next.nodes.size())-first;
            S prompt=L"Add "+to_wstring(count)+L" points, dimensions and perspectives each?\n\nLinked to "+world.title(s.focus)+
                L" through "+world.observerTitle(s.view)+L". A copy of the text will be saved on this computer.";
            if(Panels::notify(hwnd,prompt.c_str(),L"Add source",MB_OKCANCEL)!=IDOK)return;
            auto folder=personal.parent_path()/L"PerspectiveSources"/path.stem()/L"Originals";
            filesystem::create_directories(folder);
            auto destination=folder/path.filename();
            for(int suffix=2;filesystem::exists(destination)&&!filesystem::equivalent(destination,path);++suffix)
                destination=folder/(path.stem().wstring()+L" ("+to_wstring(suffix)+L")"+path.extension().wstring());
            if(!filesystem::exists(destination))filesystem::copy_file(path,destination);
            ofstream out(personal,ios::app);
            out<<winrt::to_string(j.Stringify())<<'\n';out.flush();check(bool(out));
            int view=int(world.obs.size());
            bankStart=100+(world.count()-100)/16*16;
            world=move(next);enter(first);s.view=view;s.weight[2]=1;
            cruising=true;clean=artOnly=false;lastAxis=world.count()-count;
        }catch(...){
            Panels::notify(hwnd,L"Could not load or save the source. Use UTF-8 text up to 512 KiB, with 1–128 nonempty lines of up to 2048 characters. Use Title | Observation or plain sentences.",L"Add source",MB_ICONWARNING);
        }
    }
    HANDLE libraryProcess=nullptr;
    filesystem::path session;
    int helpIndex=0;
    winrt::Windows::Data::Json::JsonObject reportPoint(int id)const{
        using namespace winrt::Windows::Data::Json;
        JsonObject item;
        bool person=id==world.id(L"You");
        item.SetNamedValue(L"name",JsonValue::CreateStringValue(person?S(L"You"):world.title(id)));
        if(person)return item;
        auto& n=node(id);
        if(world.terms.contains(id)){
            item.SetNamedValue(L"source",JsonValue::CreateStringValue(n.note));
            item.SetNamedValue(L"excerpt",JsonValue::CreateStringValue(n.inside.substr(0,800)));
        }else{
            item.SetNamedValue(L"meaning",JsonValue::CreateStringValue(n.inside.substr(0,800)));
            if(world.dimension(id)>=0)
                item.SetNamedValue(L"source",JsonValue::CreateStringValue(world.aiAxes.at(n.name).first));
        }
        return item;
    }
    winrt::Windows::Data::Json::JsonObject recordedReading(const filesystem::path& path)const{
        using namespace winrt::Windows::Data::Json;
        Journeys reader;
        reader.open(path,world);
        JsonObject data;
        data.SetNamedValue(L"kind",JsonValue::CreateStringValue(L"journey"));
        data.SetNamedValue(L"localTitle",JsonValue::CreateStringValue(path.stem().wstring()));
        JsonArray stops;
        JsonObject stop;
        int focus=-1,observer=-1,partner=-1;
        map<int,float> previousPivots;
        auto title=[&](int i){return i==world.id(L"You")?S(L"You"):world.title(i);};
        auto append=[&](const wchar_t* field,const S& text){
            auto values=stop.GetNamedArray(field);
            if(values.Size()<12&&(!values.Size()||values.GetStringAt(values.Size()-1)!=text))
                values.Append(JsonValue::CreateStringValue(text));
        };
        auto finish=[&](ULONGLONG ms){
            if(focus<0)return;
            stop.SetNamedValue(L"endMs",JsonValue::CreateNumberValue(double(ms)));
            stops.Append(stop);
        };
        Moment lastFrame;
        reader.advance(reader.duration,lastFrame,[&](ULONGLONG ms,const Moment& frame){
            const State& state=frame.v.state;
            int second=state.compare?state.second:-1;
            if(focus!=state.focus||observer!=state.view||partner!=second){
                finish(ms);
                int departure=focus;
                focus=state.focus;observer=state.view;partner=second;
                stop=reportPoint(focus);
                if(world.dimension(focus)>=0){
                    for(auto& r:world.readings)if(r.point==focus&&!r.evidence.empty()){
                        stop.SetNamedValue(L"support",JsonValue::CreateStringValue(r.evidence.substr(0,600)));
                        break;
                    }
                }
                if(departure>=0&&departure!=focus){
                    for(auto [a,b]:{pair{departure,focus},pair{focus,departure}}){
                        auto reasons=world.axisReasons.find(node(a).name);
                        if(reasons!=world.axisReasons.end()&&reasons->second.contains(node(b).name)){
                            S reason=title(a)+L" -> "+title(b)+L"  "+reasons->second.at(node(b).name);
                            stop.SetNamedValue(L"linkReason",JsonValue::CreateStringValue(reason));
                            break;
                        }
                        if(world.terms.contains(a)&&world.terms.at(a).affinity.contains(world.dimension(b))){
                            stop.SetNamedValue(L"termAssociation",JsonValue::CreateNumberValue(
                                world.terms.at(a).affinity.at(world.dimension(b))));
                        }
                    }
                }
                stop.SetNamedValue(L"startMs",JsonValue::CreateNumberValue(double(ms)));
                stop.SetNamedValue(L"observer",JsonValue::CreateStringValue(world.obs[observer].display()));
                if(partner>=0)stop.SetNamedValue(L"comparedWith",JsonValue::CreateStringValue(world.obs[partner].display()));
                for(auto name:{L"subjects",L"axes",L"pivots",L"approached",L"selected"})
                    stop.SetNamedValue(name,JsonArray());
                for(int id:world.obs[observer].subjects)append(L"subjects",title(id));
                for(auto& r:world.readings)if(r.view==observer){
                    stop.SetNamedValue(L"observerReading",JsonValue::CreateStringValue(r.body.substr(0,450)));
                    break;
                }
            }
            int axis=state.axis(world);
            if(axis>=0)append(L"axes",world.dimensions[axis]);
            for(auto [k,value]:state.pivots)
                if(value!=previousPivots[k])append(L"pivots",world.dimensions[k]);
            previousPivots=state.pivots;
            if(frame.flight.active())append(L"approached",title(frame.flight.target));
            else if(frame.v.selected!=focus)append(L"selected",title(frame.v.selected));
        });
        finish(reader.duration);
        check(stops.Size()>0);
        data.SetNamedValue(L"stops",stops);
        return data;
    }
    winrt::Windows::Data::Json::JsonObject currentReading()const{
        using namespace winrt::Windows::Data::Json;
        int target=flight.active()?flight.target:selected;
        int from=s.focus;
        if(target==s.focus){
            from=journeys.replaying()?journeys.previousFocus:-1;
            if(!journeys.replaying())for(auto it=history.rbegin();it!=history.rend();++it){
                if(it->state.focus!=target){from=it->state.focus;break;}
            }
        }
        JsonObject data;
        data.SetNamedValue(L"kind",JsonValue::CreateStringValue(L"view"));
        S path=from<0?L"":world.title(from)+L" → ";
        data.SetNamedValue(L"localTitle",JsonValue::CreateStringValue(path+world.title(target)));
        if(from>=0)data.SetNamedValue(L"from",reportPoint(from));
        data.SetNamedValue(L"target",reportPoint(target));
        data.SetNamedValue(L"stage",JsonValue::CreateStringValue(flight.active()?L"approaching":
            target!=s.focus?L"selected":s.inside?L"inside":L"map"));
        int axis=s.axis(world);
        if(axis>=0)data.SetNamedValue(L"activeAxis",JsonValue::CreateStringValue(world.dimensions[axis]));
        JsonArray lenses;
        auto lens=[&](int view){
            JsonObject info;
            info.SetNamedValue(L"observer",JsonValue::CreateStringValue(world.obs[view].display()));
            auto values=s.live(world,target,view);
            auto ranks=s.prominent(values,axis);
            stable_sort(ranks.begin(),ranks.end(),[&](int a,int b){return fabsf(values[a])>fabsf(values[b]);});
            JsonArray prominent;
            for(int k:ranks){
                if(fabsf(values[k])<.0001f)break;
                prominent.Append(JsonValue::CreateStringValue(world.dimensions[k]));
                if(prominent.Size()==3)break;
            }
            info.SetNamedValue(L"strongestProjectedAxes",prominent);
            lenses.Append(info);
        };
        lens(s.view);if(s.compare)lens(s.second);
        data.SetNamedValue(L"lenses",lenses);
        return data;
    }
    // Find indirect connections that are easy to miss in the visible neighborhood.
    winrt::Windows::Data::Json::JsonObject investigation()const{
        using namespace winrt::Windows::Data::Json;
        auto data=currentReading();
        data.SetNamedValue(L"kind",JsonValue::CreateStringValue(L"research"));
        int target=flight.active()?flight.target:selected;
        map<int,set<int>> graph;
        auto connect=[&](int a,int b){graph[a].insert(b);graph[b].insert(a);};
        for(auto& [owner,edges]:world.aiEdges)for(auto [a,b]:edges)connect(a,b);
        for(auto& [id,term]:world.terms)if(term.active)
            for(int axis:node(id).links)connect(id,axis);
        for(int id=0;id<world.originalCount;id++)
            for(int other:node(id).links)if(other<world.originalCount)connect(id,other);
        map<int,vector<int>> paths;
        for(int via:graph[target])for(int end:graph[via])
            if(end!=target&&end!=s.focus&&!graph[target].contains(end))paths[end].push_back(via);
        vector<pair<float,int>> ranked;
        for(auto& [end,via]:paths){
            // Discount ubiquitous hubs. Multiple independent paths count more.
            float score=0;
            for(int id:via)score+=1.f/sqrtf(float(graph[id].size()));
            if(world.dimension(end)>=0||world.terms.contains(end))score*=2;
            ranked.emplace_back(score,end);
        }
        sort(ranked.rbegin(),ranked.rend());
        JsonArray candidates;
        for(auto [score,end]:ranked){
            JsonObject item;
            item.SetNamedValue(L"destination",reportPoint(end));
            JsonArray bridges;
            for(int id:paths[end]){
                bridges.Append(reportPoint(id));
                if(bridges.Size()==2)break;
            }
            item.SetNamedValue(L"via",bridges);
            candidates.Append(item);
            if(candidates.Size()==3)break;
        }
        data.SetNamedValue(L"indirectPaths",candidates);
        return data;
    }
    void investigate(){
        if(journeys.replaying()){journeys.paused=true;dirty=true;}
        launchPdf(investigation());
    }
    void interpretView(){
        if(journeys.replaying()){journeys.paused=true;dirty=true;}
        launchPdf(currentReading());
    }
    void previewPrompt(){
        if(browsing)return;
        if(journeys.replaying())journeys.paused=true;
        browsing=true;
        try{
            PromptPreview preview{spacePrompt(world,s,activeCollection,false),spacePrompt(world,s,activeCollection,true)};
            check(DialogBoxParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(103),hwnd,PromptPreview::dialog,LPARAM(&preview))!=-1);
        }catch(...){Panels::notify(hwnd,L"Could not build the prompt.",L"Journey",MB_ICONWARNING);}
        browsing=false;dirty=true;
    }
    void story(){
        if(latest.point<0){
            Panels::notify(hwnd,L"Apply a reading in the F6 library first.",L"Story",MB_ICONINFORMATION);return;
        }
        using namespace winrt::Windows::Data::Json;
        JsonObject data;
        auto field=[&](const wchar_t* key,const S& value){data.SetNamedValue(key,JsonValue::CreateStringValue(value));};
        int axis=s.axis(world);
        S owner;
        if(world.terms.contains(s.focus))owner=world.terms.at(s.focus).source;
        else if(world.dimension(s.focus)>=0)owner=world.aiAxes.at(node(s.focus).name).first;
        else if(axis>=100&&world.aiAxes.contains(world.dimensions[axis]))owner=world.aiAxes.at(world.dimensions[axis]).first;
        else if(world.aiViews.contains(world.obs[s.view].name))owner=world.aiViews.at(world.obs[s.view].name);
        if(owner.empty()&&collections.contains(activeCollection))owner=activeCollection;
        field(L"collection",owner);
        field(L"observer",world.obs[s.view].display());
        field(L"point",s.focus==world.id(L"You")?L"You":world.title(s.focus));
        field(L"axis",axis>=0?world.dimensions[axis]:L"");
        launchPdf(data);
    }
    void launchPdf(const winrt::Windows::Data::Json::JsonObject& data){
        if(personal.empty()){Panels::notify(hwnd,L"Local storage is unavailable.",L"PDF",MB_ICONWARNING);return;}
        wchar_t exe[32768]{};GetModuleFileName(nullptr,exe,32768);
        auto helper=filesystem::path(exe).parent_path()/L"story.py";
        auto dataPath=personal.parent_path()/(L"story-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(GetTickCount64())+L".json");
        ofstream out(dataPath,ios::binary);out<<winrt::to_string(data.Stringify());out.close();
        S args=L"\""+helper.wstring()+L"\" \""+dataPath.wstring()+L"\"";
        if(!out||INT_PTR(ShellExecute(hwnd,L"open",supportProgram(helper.parent_path()).c_str(),args.c_str(),nullptr,SW_SHOWNORMAL))<=32){
            error_code ec;filesystem::remove(dataPath,ec);
            Panels::notify(hwnd,L"Could not launch the PDF writer. Check the installation and write access.",L"PDF",MB_ICONWARNING);
        }
    }
    void sharing(bool exporting){
        if(personal.empty())return;
        try{
            wchar_t exe[32768]{};GetModuleFileName(nullptr,exe,32768);
            auto dir=filesystem::path(exe).parent_path();
            auto info=personal.parent_path()/(L"share-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(GetTickCount64())+L".json");
            using namespace winrt::Windows::Data::Json;
            JsonArray observations;
            JsonObject sessionInfo,names;
            if(exporting){
                sessionInfo.SetNamedValue(L"activeCollection",JsonValue::CreateStringValue(activeCollection));
                ensureTours();
                if(!activeCollection.empty())
                    sessionInfo.SetNamedValue(L"journeyFolder",JsonValue::CreateStringValue(recordingDir().filename().wstring()));
                World graph;graph.load(dir/L"universe.json");
                auto prior=latest;
                try{loadObservers(graph,personal,true,&observations);}
                catch(...){latest=prior;throw;}
                latest=prior;
                JsonArray nodes,observers,dimensions;
                for(auto& n:graph.nodes)nodes.Append(JsonValue::CreateStringValue(n.name));
                for(auto& o:graph.obs)observers.Append(JsonValue::CreateStringValue(o.name));
                for(auto& d:graph.dimensions)dimensions.Append(JsonValue::CreateStringValue(d));
                names.SetNamedValue(L"nodes",nodes);
                names.SetNamedValue(L"observers",observers);
                names.SetNamedValue(L"dimensions",dimensions);
            }
            sessionInfo.SetNamedValue(L"names",names);
            sessionInfo.SetNamedValue(L"observations",observations);
            ofstream out(info,ios::binary);
            out<<winrt::to_string(sessionInfo.Stringify());out.close();check(bool(out));
            S args=L"\""+(dir/L"sharing.py").wstring()+L"\" "+(exporting?L"export":L"import")+L" \""+info.wstring()+L"\"";
            check(INT_PTR(ShellExecute(hwnd,L"open",supportProgram(dir).c_str(),args.c_str(),dir.c_str(),SW_SHOWNORMAL))>32);
        }catch(...){
            Panels::notify(hwnd,L"Could not start sharing. Check the applied readings and Python installation.",L"Share",MB_ICONWARNING);
        }
    }
    void library(){
        if(libraryProcess||personal.empty())return;
        wchar_t exe[32768]{};
        GetModuleFileName(nullptr,exe,32768);
        auto dir=filesystem::path(exe).parent_path();
        session=personal.parent_path()/(L"network-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(GetTickCount64())+L".json");
        ofstream out(session);
        auto catalog=analysis::catalog(world);
        catalog.SetNamedValue(L"activeCollection",winrt::Windows::Data::Json::JsonValue::CreateStringValue(activeCollection));
        out<<winrt::to_string(catalog.Stringify());out.close();
        SHELLEXECUTEINFO info{sizeof(info)};
        S params=L"\""+(dir/L"library.pyw").wstring()+L"\" \""+session.wstring()+L"\"";
        info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_FLAG_NO_UI;
        auto program=supportProgram(dir);
        info.lpFile=program.c_str();info.lpParameters=params.c_str();
        info.lpDirectory=dir.c_str();info.nShow=SW_SHOWNORMAL;
        if(out&&ShellExecuteEx(&info)&&info.hProcess)libraryProcess=info.hProcess;
        else Panels::notify(hwnd,L"Check your installation or Python environment.",L"Source library",MB_ICONWARNING);
    }
    void chooseAxis(int axis){
        bankStart=axis<100?axis/16*16:100+(axis-100)/16*16;
        lastAxis=s.attention=axis;
        selected=s.focus;cruising=true;clean=false;menu=0;
    }
    void openReading(analysis::Entry entry){
        if(entry.point<0)return;
        auto [point,axis,view]=entry;
        menu=0;enter(point);s.arrive(point);s.sourceOnly=true;s.view=view;s.weight[2]=1;
        chooseAxis(axis);
        cruising=dirty=true;artOnly=clean=false;
    }
    void selectCollection(const S& name,analysis::Entry entry){
        if(entry.point>=0)activateCollection(name,entry);
        else{activeCollection=name;latest=entry;}
        ofstream out(personal.parent_path()/L"selected-collection.txt",ios::binary);
        out<<winrt::to_string(name);
        if(entry.point>=0)openReading(entry);
        else{home();dirty=true;}
    }
    bool emptyCollection(const S& name)const{
        return !name.empty()&&name!=L"."&&name!=L".."&&name.find_first_of(L"/\\:")==S::npos&&
            filesystem::is_directory(personal.parent_path()/L"PerspectiveSources"/name/L"Originals");
    }
    void checkLibrary(){
        if(menu==5||menu==9||browsing||journeys.replaying()||!libraryProcess||WaitForSingleObject(libraryProcess,0)!=WAIT_OBJECT_0)return;
        DWORD code=0;GetExitCodeProcess(libraryProcess,&code);
        CloseHandle(libraryProcess);libraryProcess=nullptr;pictures.revision=-1;
        error_code ec;filesystem::remove(session,ec);
        session.replace_extension(L".result");
        if(code){Panels::notify(hwnd,L"Could not open the source library. Check Python, Tk and library.pyw.",L"Journey",MB_ICONWARNING);return;}
        if(!filesystem::exists(session,ec))return;
        try{
            ifstream in(session,ios::binary);
            string data((istreambuf_iterator<char>(in)),{});in.close();
            auto record=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(data));
            if(record.HasKey(L"exploreCollection")){
                S name=record.GetNamedString(L"exploreCollection").c_str();
                filesystem::remove(session,ec);
                if(!collections.contains(name)&&emptyCollection(name)){
                    selectCollection(name,{-1,-1,-1});return;
                }
                if(!collections.contains(name)){
                    Panels::notify(hwnd,L"Reopen Journey to load this collection's saved reading.",L"Collections",MB_ICONINFORMATION);
                    return;
                }
                selectCollection(name,collections.at(name));
                return;
            }
            World next=world;
            auto entry=analysis::apply(next,record);
            // Leave the current journal intact if staging or installing the pass fails.
            auto staged=session;
            staged.replace_extension(L".journal");
            try{
                if(filesystem::exists(personal))filesystem::copy_file(personal,staged);
                ofstream out(staged,ios::app);
                out<<winrt::to_string(record.Stringify())<<'\n';out.close();check(bool(out));
                check(MoveFileExW(staged.c_str(),personal.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0);
            }catch(...){
                filesystem::remove(staged,ec);
                throw;
            }
            world=move(next);selectCollection(record.GetNamedString(L"collection").c_str(),entry);
            filesystem::remove(session,ec);
        }catch(...){
            ofstream(personal.parent_path()/L"analysis.log",ios::app)<<time(nullptr)<<" ERROR native analysis import failed\n";
            Panels::notify(hwnd,L"Could not apply those links. The proposed pass remains in PerspectiveSources.",L"Journey",MB_ICONWARNING);
        }
    }
    int reading=0;
    void readingCard(){
        auto& r=world.readings[reading];
        float x=(W-760)/2,y=(H-570)/2;
        box({0,0,W,H},0x020509,0,.78f);
        box({x,y,x+760,y+570},card,16);outline({x,y,x+760,y+570},edge,16);
        auto row=[&](float top,float height){return R{x+32,y+top,x+728,y+top+height};};
        label(r.owner+(r.view>=0?L"    /    PERSPECTIVE":world.terms.contains(r.point)?L"    /    SOURCE TERM":L"    /    DIMENSION")+
            L"     ·     "+to_wstring(reading+1)+L" / "+to_wstring(world.readings.size()),row(18,26),14,sky,true);
        label(r.name,row(47,52),28,white,true);
        label(r.body,row(109,275),16,white,false,false,true);
        label(r.evidence,row(390,108),17,gold,false,false,true);
        label(L"←  →   Browse       Enter   "+S(r.view>=0?L"Use perspective":L"Enter point")+
            L"       F8   Close       F6   Full reading",row(510,40),14,sky,true);
    }
    void openConnections(){
        collectPairs(world);
        menu=10;dirty=true;
    }
    winrt::Windows::Data::Json::JsonObject guideData()const{
        using namespace winrt::Windows::Data::Json;
        JsonObject data;
        data.SetNamedValue(L"kind",JsonValue::CreateStringValue(L"guide"));
        data.SetNamedValue(L"collection",JsonValue::CreateStringValue(activeCollection));
        JsonArray sections,summary;
        for(auto& topic:guide){
            JsonArray fields;
            for(auto text:{topic.title,topic.purpose,topic.controls,topic.tryIt})
                fields.Append(JsonValue::CreateStringValue(text));
            sections.Append(fields);
        }
        for(auto text:shortcuts)summary.Append(JsonValue::CreateStringValue(text));
        data.SetNamedValue(L"topics",sections);
        data.SetNamedValue(L"shortcuts",summary);
        return data;
    }
    void showControls(){
        wchar_t exe[32768]{};GetModuleFileName(nullptr,exe,32768);
        auto page=filesystem::path(exe).parent_path()/L"Controls.html";
        if(INT_PTR(ShellExecute(hwnd,L"open",page.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            Panels::notify(hwnd,L"Could not open Controls.html. Check the installation and default browser.",L"Controls",MB_ICONWARNING);
    }
    void key(WPARAM k,bool repeat=false,bool ctrl=false,bool shift=false){
        dirty=true;
        if(!menu&&!ctrl&&k=='N'){if(!repeat)toggleCard();return;}
        if(!menu&&ctrl&&k=='M'){
            pictures.configure(world,activeCollection,art);
            if(!repeat&&DialogBoxParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(105),hwnd,Pictures::dialog,
                                       reinterpret_cast<LPARAM>(&pictures))==IDOK)pictures.save(detail);
            return;
        }
        if(!menu&&ctrl&&shift&&k=='P'){if(!repeat)previewPrompt();return;}
        if(!menu&&ctrl&&k=='Q'){if(!repeat)investigate();return;}
        if(!menu&&ctrl&&k=='I'){if(!repeat)interpretView();return;}
        if(journeys.replaying()){
            if(!repeat)replayControl(k==VK_ESCAPE?EndReplay:k==VK_RETURN?StayHere:k==VK_SPACE?PauseReplay:Close);
            return;
        }
        if(menu==3){
            if(k==VK_F12&&!repeat){showControls();return;}
            int count=int(size(guide));
            if(k==VK_UP||k==VK_PRIOR)helpIndex=(helpIndex+count-1)%count;
            if(k==VK_DOWN||k==VK_NEXT||k==VK_TAB)helpIndex=(helpIndex+1)%count;
            if(k==VK_HOME)helpIndex=0;
            if(k==VK_END)helpIndex=count-1;
            if(k==VK_ESCAPE||k==VK_RETURN||k==VK_F1||k=='V'||k==VK_OEM_2)menu=0;
            return;
        }
        // Ctrl opens tools. Never pass an unrecognized chord through as movement.
        if(!menu&&ctrl){
            if(repeat)return;
            switch(k){
            case '1':case '2':case '3':case '4':applyAction({{},Frame,int(k-'1')},{});return;
            case VK_OEM_4:case VK_OEM_6:break;
            case 'E':sharing(true);return;
            case 'O':sharing(false);return;
            case 'S':story();return;
            case 'P':beginObserver();return;
            case 'J':k=VK_F10;break;
            case 'C':case 'L':k=VK_F6;break;
            case 'T':k=VK_F3;break;
            case 'K':k=VK_F4;break;
            case 'A':k=VK_F9;break;
            case 'F':k=VK_F8;break;
            case 'N':case 'B':case 'G':case 'D':case 'R':case VK_SPACE:break;
            default:return;
            }
        }
        if((menu==5||menu==9)&&ctrl&&k=='A'){selectName=!draft.empty();return;}
        if(menu&&ctrl&&!(menu==10&&k=='B')&&!(menu==8&&k=='A')&&!(menu==7&&k=='F'))return;
        if(ctrl&&menu==8&&k=='A')k=VK_F9;
        if(ctrl&&menu==7&&k=='F')k=VK_F8;
        if(!menu&&k==VK_F10){if(!repeat&&!journeys.recording())browse();return;}
        if(!menu&&ctrl&&k=='R'){if(!repeat)record();return;}
        if(menu==5||menu==9){
            if(k==VK_BACK&&!draft.empty()){if(selectName)draft.clear();else draft.pop_back();selectName=false;message.clear();}
            else if(k==VK_RETURN&&!repeat){
                draft=sources::trim(draft);
                if(draft.empty())menu=0;
                else if(menu==9)saveName(personal.parent_path()/L"explorer.txt");
                else if(createObserver(world,s.view,personal)){
                    (editSecond?s.second:s.view)=editing>=0?editing:int(world.obs.size())-1;
                    editing=-1;menu=0;
                }
                if(!menu){editing=-1;hits.clear();}
            }else if(menu==5){
                int count=choiceCount();
                if(k==VK_UP||k==VK_DOWN)cursor=(cursor+count+(k==VK_UP?-1:1))%count;
                else if(k==VK_TAB&&!repeat)toggleChoice(cursor);
            }
            return;
        }
        if(k=='N'&&ctrl&&menu!=5){if(!repeat)beginName();return;}
        if(k=='B'&&ctrl&&menu!=5){
            if(!repeat){if(menu==10)menu=0;else openConnections();}
            return;
        }
        if(menu==10){
            if(k==VK_ESCAPE)menu=0;
            if(k==VK_TAB){kind=(kind+1)%3;index=0;}
            if(k==VK_LEFT||k==VK_RIGHT)side=int(k==VK_RIGHT);
            int count=int(pairs[kind].size());
            if(!count)return;
            if(k==VK_UP||k==VK_DOWN)index=(index+count+(k==VK_UP?-1:1))%count;
            if(k==VK_RETURN&&!repeat){
                const auto& pair=pairs[kind][index];
                const auto& item=side?pair.right:pair.left;
                menu=0;
                if(item.view>=0){
                    s.view=item.view;
                    s.second=side?pair.left.view:pair.right.view;
                    s.compare=true;selected=s.focus;
                }else{
                    int point=item.point;
                    int axis=world.dimension(point);
                    if(world.terms.contains(point))axis=world.dimension(node(point).links.front());
                    s.weight[2]=1;enter(point);s.arrive(point);chooseAxis(axis);
                    s.compare=false;
                }
            }
            return;
        }
        if(!menu&&ctrl&&k=='G'){
            if(!repeat&&world.nodes.size()>size_t(world.originalCount)){s.sourceOnly=!s.sourceOnly;flight={};selected=s.focus;}
            return;
        }
        if(!menu&&ctrl&&(k==VK_SPACE||k=='D')){
            if(!repeat){
                if(k==VK_SPACE)ambient=!ambient;
                else art.procedural=!art.procedural;
            }
            return;
        }
        if(k==VK_F9&&menu!=5){
            if(!repeat){
                menu=menu==8?0:8;
                axisCursor=lastAxis>=0?lastAxis:bankStart;
            }
            return;
        }
        if(menu==8){
            int step=rows()*columns();
            if(k==VK_ESCAPE)menu=0;
            if(k==VK_UP)--axisCursor;
            if(k==VK_DOWN)++axisCursor;
            if(k==VK_LEFT)axisCursor-=columnStride(world.count());
            if(k==VK_RIGHT)axisCursor+=columnStride(world.count());
            if(k==VK_PRIOR)axisCursor-=step;
            if(k==VK_NEXT)axisCursor+=step;
            if(k==VK_HOME)axisCursor=0;
            if(k==VK_END)axisCursor=world.count()-1;
            axisCursor=clamp(axisCursor,0,world.count()-1);
            if(k==VK_RETURN&&!repeat){
                chooseAxis(axisCursor);pictures.preview=axisCursor;
            }
            return;
        }
        if(k==VK_F8&&menu!=5&&!repeat){
            if(menu==7){menu=0;return;}
            if(world.terms.contains(s.focus)){
                auto& t=world.terms.at(s.focus);
                auto& n=node(s.focus);
                S body=n.note+L"\n\nRelative association with source axes";
                vector<pair<float,int>> ranks;
                for(auto [dimension,a]:t.affinity)ranks.emplace_back(a,dimension);
                sort(ranks.rbegin(),ranks.rend());
                for(int j=0;j<min(6,int(ranks.size()));j++)
                    body+=L"\n"+world.dimensions[ranks[j].second]+L"    "+to_wstring(lround(ranks[j].first*100))+L"%";
                if(!t.nearby.empty()){
                    body+=L"\n\nIn the same sentences   ";
                    for(auto& [word,score]:t.nearby)body+=word+L"   ";
                }
                body+=L"\n\nClose and press Ctrl+P to build your own perspective from this term.";
                world.remember({t.word,t.source,body,n.inside,-1,s.focus});
                for(int i=0;i<int(world.readings.size());i++)if(world.readings[i].point==s.focus)reading=i;
                menu=7;return;
            }
            if(world.readings.empty()){library();return;}
            reading=0;
            for(int i=0;i<int(world.readings.size());++i){
                auto& r=world.readings[i];
                if(r.point==s.focus)reading=i;
                if(r.view==s.view){reading=i;break;}
            }
            menu=7;return;
        }
        if(menu==7&&k!=VK_F6&&k!=VK_F7){
            int count=int(world.readings.size());
            if(k==VK_ESCAPE)menu=0;
            if(k==VK_RIGHT||k==VK_DOWN)reading=(reading+1)%count;
            if(k==VK_LEFT||k==VK_UP)reading=(reading+count-1)%count;
            if(k==VK_RETURN&&!repeat){
                auto& r=world.readings[reading];menu=0;
                if(r.view>=0){s.view=r.view;selected=s.focus;}
                else{s.weight[2]=1;enter(r.point);s.arrive(r.point);}
            }
            return;
        }
        if(k==VK_F7&&menu!=5){if(!repeat)openReading(latest);return;}
        if(k==VK_F6&&menu!=5){if(!repeat){menu=0;library();}return;}
        if(menu==6){
            if(repeat)return;
            if(k==VK_ESCAPE||k==VK_F2)menu=0;
            if(k==VK_UP||k==VK_LEFT)hub=(hub+3)%4;
            if(k==VK_DOWN||k==VK_RIGHT)hub=(hub+1)%4;
            if(k==VK_RETURN||(k>='1'&&k<='4')){
                if(k!=VK_RETURN)hub=int(k-'1');
                int i=world.id(hubs[hub]);
                enter(i);s.sourceOnly=false;s.weight[node(i).group]=1;s.arrive(i);artOnly=false;
            }
            if(k==VK_F3){menu=0;addSource();}
            if(k==VK_F4){menu=0;cruising=true;clean=false;}
            return;
        }
        if(k=='G'||k==VK_F11){if(!repeat)fullscreen();return;}
        if(k==VK_F1||k=='V'||k==VK_OEM_2){
            if(!repeat){helpIndex=0;openMenu(3);}
            return;
        }
        if(menu){
            if((menu==1||menu==2)&&(k==VK_F2||k==VK_DELETE||k==VK_END||k==VK_HOME)){
                if(repeat)return;
                if(k==VK_HOME||k==VK_END){rowIndex=k==VK_HOME?0:rowCount()-1;return;}
                int id=availableObservers().at(rowIndex);
                if(world.obs[id].editable()){
                    if(k==VK_F2)beginObserver(id,menu==2);
                    else deleteProfile(id,menu);
                }
                return;
            }
            if(k==VK_ESCAPE){menu=0;return;}
            if(k==VK_UP||k==VK_DOWN||k==VK_TAB){
                rowIndex=(rowIndex+rowCount()+(k==VK_UP?-1:1))%rowCount();
            }else if(k==VK_RETURN&&!repeat){
                applyAction({{},menu==4?Restore:Choose,menu==4?rowIndex-1:availableObservers().at(rowIndex)},{});
            }
            return;
        }
        if(k==VK_F2){
            if(repeat||personal.empty())return;
            auto path=personal.parent_path()/L"original.jpg";
            if(!photo(path)){
                auto src=chooseFile(true);
                if(src.empty())return;
                error_code ec;
                if(!photo(src)||!filesystem::copy_file(src,path,filesystem::copy_options::skip_existing,ec)){
                    Panels::notify(hwnd,L"Could not save the local sketch.",L"Sketch",MB_ICONWARNING);return;
                }
            }
            if(!art.sheets.contains(-1))art.loadPhoto(device.Get(),path);
            menu=6;return;
        }
        if(k==VK_F5){if(!repeat)art.useSketch=!art.useSketch;return;}
        if(k==VK_F3){if(!repeat)addSource();return;}
        if(k==VK_F4){if(!repeat){cruising=!cruising;clean=false;}return;}
        // A consistent camera layer is available even when the axis bank owns the number row.
        if(shift){
            switch(k){
            case VK_LEFT:k='J';break;
            case VK_RIGHT:k='L';break;
            case VK_UP:k='I';break;
            case VK_DOWN:k='K';break;
            case VK_PRIOR:k=VK_ADD;break;
            case VK_NEXT:k=VK_SUBTRACT;break;
            case VK_HOME:if(!repeat&&s.inside&&!flight.active()){s.yaw+=3.14159265f;s.pitch=0;}return;
            }
        }
        if(k==VK_END){if(!repeat&&s.inside&&!flight.active())enter(s.theme(world,s.view));return;}
        if(cruising&&!ctrl){
            if(k=='Z'||k=='X'){if(!repeat)pageCruise(world.count(),k=='X');return;}
            if(k=='R')s.pivots.clear();
            for(int i=0;i<16;i++)if(k==WPARAM(keys[i])){
                if(!repeat&&bankStart+i<nextBank(world.count())&&s.weight[World::group(bankStart+i)]){
                    if(!flight.active()&&s.attention!=bankStart+i)selected=s.focus;
                    pivot(s,bankStart+i,shift?-.06f:.06f);pictures.preview=bankStart+i;
                }
                return;
            }
        }
        // Remote clients may deliver a complete tap between timer frames.
        if(!repeat&&!flight.active()){
            V step{float((k=='D')-(k=='A')),float((k=='E')-(k=='Q')),float((k=='W')-(k=='S'))};
            if(step.length()>0){
                moveBy(step,.045f);
                return;
            }
        }
        if(repeat){
            switch(k){
            case VK_LEFT:case VK_RIGHT:case VK_UP:case VK_DOWN:case VK_PRIOR:case VK_NEXT:
            case 'I':case 'J':case 'K':case 'L':case VK_OEM_4:case VK_OEM_6:
            case VK_OEM_COMMA:case VK_OEM_PERIOD:case VK_ADD:case VK_SUBTRACT:
            case VK_OEM_PLUS:case VK_OEM_MINUS:break;
            default:return;
            }
        }
        if(k==VK_UP||k==VK_PRIOR||k==VK_DOWN||k==VK_NEXT){
            bool inward=k==VK_UP||k==VK_PRIOR;
            // A held key completes a passage without drifting past its endpoint.
            if(repeat&&!flight.active())return;
            travel(selected,inward?1.f:-1.f);
            return;
        }
        if(k>='1'&&k<='4'){
            applyAction({{},Frame,int(k-'1')},{});
            return;
        }
        if(k==VK_OEM_4||k==VK_OEM_6){
            flight={};
            float next=roundf((s.weight[s.frame]+(k==VK_OEM_4?-.1f:.1f))*100)/100;
            if(!repeat||next>0)setInfluence(s.frame,next);
            return;
        }
        switch(k){
        case 'I':case 'K':s.pitch=clamp(s.pitch+(k=='I'?-.075f:.075f),-1.5707963f,1.5707963f);return;
        case 'J':case 'L':s.yaw+=k=='J'?-.085f:.085f;return;
        case VK_ADD:case VK_OEM_PLUS:case VK_SUBTRACT:case VK_OEM_MINUS:
            if(!flight.active())magnifyBy((k==VK_ADD||k==VK_OEM_PLUS)?1.12f:1/1.12f);
            return;
        case 'U':artOnly=!artOnly;return;
        case '0':if(s.inside&&!flight.active()){s.yaw+=3.14159265f;s.pitch=0;}return;
        case '9':if(s.inside&&!flight.active())enter(s.theme(world,s.view));return;
        case 'M':toggleMap();return;
        case 'X':s.bank=(s.bank+1)%5;return;
        case 'Z':s.bank=(s.bank+4)%5;return;
        case 'O':openMenu(1);return;
        case 'P':s.compare=true;openMenu(2);return;
        case 'B':openMenu(4);return;
        case VK_OEM_COMMA:case VK_OEM_PERIOD:
            playing=false;s.time=clamp(s.time+(k==VK_OEM_COMMA?-.02f:.02f),0.f,1.f);return;
        case 'T':trails=!trails;return;
        case 'F':applyAction({{},Rate,0},{});return;
        }
        if(flight.active()&&(k==VK_LEFT||k==VK_RIGHT||k==VK_ESCAPE)){
            flight={};selected=s.focus;return;
        }
        switch(k){
        case VK_ESCAPE:if(clean)clean=false;else previous();break;
        case VK_HOME:home();break;
        case VK_BROWSER_FORWARD:previous(true);break;
        case VK_BROWSER_BACK:case VK_BACK:previous(shift);break;
        case VK_RETURN:
            if(cruising&&shift&&s.axis(world)>=100&&world.ids.contains(world.dimensions[s.axis(world)]))
                enter(world.id(world.dimensions[s.axis(world)]));
            else enter(selected);
            break;
        case VK_TAB:do{s.frame=(s.frame+1)%4;}while(!s.weight[s.frame]);break;
        case VK_SPACE:playing=!playing;break;
        case 'C':s.compare=!s.compare;
            repairView(s);break;
        case 'R':enter(s.focus);s.yaw=s.inside?0.f:.55f;s.pitch=s.inside?0.f:.31f;break;
        case 'H':clean=!clean;menu=0;break;

        case VK_LEFT:case VK_RIGHT:{
            auto n=s.neighbors(world);
            if(find(n.begin(),n.end(),selected)==n.end())selected=s.focus;
            n.insert(n.begin(),s.focus);
            int j=int(find(n.begin(),n.end(),selected)-n.begin());
            selected=n[(j+n.size()+(k==VK_LEFT?-1:1))%n.size()];
            if(s.inside&&selected!=s.focus)s.face(s.direction(world,selected,s.view,s.time));
        }break;
        }
    }
    void moveBy(V v,float distance){
        if(s.inside){
            s.eye=s.eye+v.rotate(0,s.pitch).rotate(s.yaw,0)*(distance/s.zoom);
            if(s.eye.length()>1.1f)s.eye=s.eye*(1.1f/s.eye.length());
        }else{
            s.eye=s.eye+v*(distance/s.zoom);
            s.eye.z=clamp(s.eye.z,-4.f,2.4f);
        }
        dirty=true;
    }
    void magnifyBy(float factor){
        zoomGoal=clamp((zoomGoal>0?zoomGoal:s.zoom)*factor,.22f,7.f);
    }
    void backgroundTick(float dt){
        if(zoomGoal>0){
            s.zoom+=(zoomGoal-s.zoom)*(1-expf(-dt*13));
            if(fabsf(zoomGoal-s.zoom)<.0005f){s.zoom=zoomGoal;zoomGoal=0;}
            dirty=true;
        }
        if(art.fade<1){art.advance(dt);dirty=true;}
        if(!ambient||menu)return;
        ambientTime+=dt;
        idleFrame+=dt;
        // Limit idle redraws for remote sessions. Input still draws immediately.
        if(idleFrame>=1.f/24){dirty=true;idleFrame=fmodf(idleFrame,1.f/24);}
    }
    void tick(){
        auto now=GetTickCount64();
        auto elapsed=now-last;
        float dt=min(.08f,elapsed*.001f);last=now;
        if(journeys.recording()){
            auto second=journeys.stamp/1000;
            try{journeys.capture(moment());}catch(...){recordError();}
            if(second!=journeys.stamp/1000)dirty=true;
        }
        if(GetForegroundWindow()!=hwnd||IsIconic(hwnd))return;
        pictures.configure(world,activeCollection,art);
        if(pictures.update(art,world,s,device,dt,flight.active()?flight.target:-1,selected))dirty=true;
        if(journeys.replaying()){
            if(!journeys.paused){
                art.advance(dt);
                replayTick(elapsed);
            }
            return;
        }
        backgroundTick(dt);
        advance(dt);
        if(arrival<1){arrival=min(1.f,arrival+dt*2.6f);dirty=true;}
        if(playing){s.time=fmodf(s.time+1+speed*dt/36,1);dirty=true;}
        auto down=[](int key){return int(GetKeyState(key)<0);};
        if(down(VK_CONTROL))return;
        if(cruising&&!menu)for(int k=bankStart;k<nextBank(world.count());k++){
            if(down(keys[k-bankStart])){pivot(s,k,dt*(down(VK_SHIFT)?-1.15f:1.15f));dirty=true;}
        }
        V v{float(down('D')-down('A')),float(down('E')-down('Q')),float(down('W')-down('S'))};
        if(!menu&&!flight.active()&&v.length()>0){
            moveBy(v,dt*.75f);
        }
    }
    void compass(R r){
        P o{r.left+105,r.bottom-78};
        box({r.left+9,r.bottom-152,r.left+209,r.bottom-6},0x081222,9,.86f);
        vector<R> captions;
        for(int j=0;j<5;j++){
            int k=s.page()*5+j;
            V v=World::basis(k,s.page()).rotate(s.inside?-s.yaw:s.yaw,s.inside?-s.pitch:s.pitch);
            P end{o.x+v.x*55,o.y-v.y*47};
            C c=j==3?gold:colors[s.frame];
            line(o,end,c,.85f,1.4f);dot(end,2.4f,c);
            float x=end.x+(v.x>=0?6:-83),y=end.y+(v.y>0?-12:12);
            x=clamp(x,r.left+12,r.left+128);
            R tag{};
            for(int i=0;i<16;i++){
                float cy=clamp(y+(i%2?-1:1)*((i+1)/2)*17.f,o.y-62,o.y+60);
                tag={x,cy-8,x+82,cy+8};
                if(none_of(captions.begin(),captions.end(),[&](R a){
                    return a.left<tag.right&&a.right>tag.left&&a.top<tag.bottom&&a.bottom>tag.top;
                }))break;
            }
            captions.push_back(tag);
            label(S(1,L"XYZWU"[j])+L"  "+axes[k],tag,11,c,true);
        }
        dot(o,3,white);
    }
    Passage flight;
    ULONGLONG arrived=0;
    void wheel(P p,float ticks){
        if(menu==1||menu==2||menu==4){
            rowIndex=clamp(rowIndex+(ticks>0?-1:1),0,rowCount()-1);dirty=true;return;
        }
        if(menu==5){
            cursor=(cursor+choiceCount()+(ticks>0?-1:1))%choiceCount();dirty=true;return;
        }
        if(journeys.replaying()||menu||drag.action!=Close)return;
        float x=clean?W:W-274;
        if(!inside({0,clean?0.f:60.f,x,clean?H:H-98},p))return;
        if(ticks>0&&GetTickCount64()-arrived<350&&(zoomGoal>0?zoomGoal:s.zoom)>=1)return;
        dirty=true;
        int target=-1;
        for(auto it=hits.rbegin();it!=hits.rend();++it){
            if(inside(it->rect,p)){
                if(it->action!=NodeHit){
                    if(!flight.active()&&ticks>0&&(zoomGoal>0?zoomGoal:s.zoom)>=1)return;
                    break;
                }
                target=it->index;break;
            }
        }
        if(target<0&&selected!=s.focus)target=selected;
        travel(target,ticks);
    }
    void travel(int target,float ticks){
        if(target==s.focus)target=-1;
        // Retrace local zoom before starting a passage under the cursor.
        if(!flight.active()&&ticks>0&&(zoomGoal>0?zoomGoal:s.zoom)<.9999f){
            magnifyBy(powf(1.12f,ticks));zoomGoal=min(zoomGoal,1.f);return;
        }
        if(flight.active()||(ticks>0&&target>=0)){
            zoomGoal=0;flight.scroll(target,ticks);
            selected=flight.target;
            return;
        }
        magnifyBy(powf(1.12f,ticks));
    }
    void advance(float dt){
        if(!flight.active())return;
        dirty=true;
        if(flight.step(dt)){
            int i=flight.target;
            enter(i);arrival=1;arrived=GetTickCount64();
        }
    }
    struct Portal {P target,destination;float radius;};
    Portal geometry(R r,int view){
        float w=r.right-r.left,h=r.bottom-r.top,u=min(w,h);
        P center{r.left+w*.5f,r.top+h*.47f};
        float depth=flight.depth;
        auto anchor=[&](V v){
            float f=u*.41f*s.zoom*3.5f/max(.45f,3.5f+v.z);
            return P{center.x+v.x*f,center.y-v.y*f};
        };
        P target=center;
        if(flight.active())target=s.inside?anchorFor(world,s,r,view,flight.target):anchor(s.point(world,flight.target,view,s.time));
        P destination=lerp2(target,center,ramp(depth*1.6f));
        return {target,destination,12+u*.59f*depth*depth+.56f*max(w,h)*powf(depth,5)};
    }
    void backdrop(R r,int view){
        art.paint(world,s,view,r,centerOf(r),0,scale,ambientTime);
        if(flight.active()&&flight.depth>0){
            auto g=geometry(r,view);
            State incoming=s;
            incoming.arrive(flight.target);
            if(world.dimension(flight.target)>=0)incoming.attention=world.dimension(flight.target);
            art.paint(world,incoming,view,r,g.destination,g.radius,scale,ambientTime);
        }
    }
    void scene(R r,int view){
        rt->PushAxisAlignedClip(r,D2D1_ANTIALIAS_MODE_ALIASED);
        float w=r.right-r.left,h=r.bottom-r.top,u=min(w,h);
        P center=centerOf(r);
        float depth=flight.depth,curl=ramp(depth);
        auto [target,destination,radius]=geometry(r,view);
        if(depth<.96f){
            if(depth>0)rt->PushLayer(LayerParameters(InfiniteRect(),nullptr,D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                Matrix3x2F::Identity(),1-ramp(depth*1.8f)),nullptr);
            mapScene(r,view,center,target,destination,curl);
            if(depth>0)rt->PopLayer();
        }
        if(flight.active()&&depth>0){
            // Clip a second, live projection to the expanding glass boundary.
            // Both observers use the same destination ID, with distinct coordinates.

            C tint=colors[node(flight.target).group];
            ComPtr<ID2D1EllipseGeometry> clip;
            ok(factory->CreateEllipseGeometry(Ellipse(destination,radius,radius),&clip));
            rt->PushLayer(LayerParameters(InfiniteRect(),clip.Get()),nullptr);

            auto old=s;
            s.arrive(flight.target);
            if(world.dimension(flight.target)>=0)s.attention=world.dimension(flight.target);
            float scaleIn=min(1.f,2*radius/u);
            auto xf=Matrix3x2F::Translation(-center.x,-center.y)*
                Matrix3x2F::Scale(scaleIn,scaleIn)*
                Matrix3x2F::Translation(destination.x,destination.y);
            rt->SetTransform(xf);
            mapScene(r,view,center,center,center,0);
            rt->SetTransform(Matrix3x2F::Identity());
            s=old;
            rt->PopLayer();
            lens(destination,radius,tint,1-ramp((depth-.78f)*5));
            if(!clean){
                S msg=world.title(flight.target)+L"    ·    Scroll in to enter   /   out to return";
                R boxR{center.x-min(174.f,w*.49f),r.bottom-44,center.x+min(174.f,w*.49f),r.bottom-12};
                box(boxR,0x081222,12,.92f);label(msg,boxR,12,tint,true,true);
            }
        }
        if(!clean&&!flight.active()){
            if(cruising&&!s.inside)axisWheel(world,s,selected,view,r);
            else if(!s.inside)compass(r);
        }
        label(world.observerTitle(view)+L"   /   "+(s.axis(world)>=0?world.dimensions[s.axis(world)]:S(groups[s.frame])),{r.left+18,r.top+7,r.right-10,r.top+36},15,white,true);
        rt->PopAxisAlignedClip();
    }
    void roomAxes(R r,int view,vector<R>& used){
        P o=centerOf(r);
        int active=s.axis(world);
        auto axesHere=s.prominent(s.live(world,s.focus,view),active);
        stable_sort(axesHere.begin(),axesHere.end(),[&](int a,int b){
            auto priority=[&](int k){return k==active?2:int(k>=100);};
            return priority(a)>priority(b);
        });
        float w=r.right-r.left,h=r.bottom-r.top;
        struct Caption{R tag; S name; C c; bool current;};
        vector<Caption> captions;
        vector<pair<int,P>> axisEnds;
        int placed=0;
        for(int k:axesHere){
            V v=s.orbit(World::basis(k,s.page())).rotate(-s.yaw,-s.pitch);
            bool reverse=v.z<0;
            if(reverse)v=v*(-1);
            float d=hypotf(v.x,v.y);
            if(d<.001f){v.x=0;v.y=1;d=1;}
            float dx=v.x/d,dy=-v.y/d;
            float extent=min((w*.5f-22)/max(.001f,fabsf(dx)),
                             (h*.47f-42)/max(.001f,fabsf(dy)));
            bool current=k==active;
            C c=current?white:tintAxis(s,k);
            S name=(reverse?L"− ":L"+ ")+world.dimensions[k];
            float half=min(w*.43f,13+3.35f*name.size());
            R tag{};
            bool found=false;
            for(int attempt=0;attempt<72;attempt++){
                float length=extent*(.91f-.15f*(attempt%4));
                float offset=((attempt/4+1)/2)*23.f*((attempt/4)%2?1:-1);
                float x=clamp(o.x+dx*length-dy*offset,r.left+half+6,r.right-half-6);
                float y=o.y+dy*length+dx*offset;
                tag={x-half,y-11,x+half,y+11};
                if(tag.top<r.top+38||tag.bottom>r.bottom-4)continue;
                if(any_of(used.begin(),used.end(),[&](R a){
                    return tag.right+3>a.left&&tag.left-3<a.right&&tag.bottom+2>a.top&&tag.top-2<a.bottom;
                }))continue;
                found=true;break;
            }
            if(!found)continue;
            float length=extent*(.58f+.35f*d);
            P end{o.x+dx*length,o.y+dy*length};
            // Only join displayed axes when the analysis actually links them.
            auto id=world.ids.find(world.dimensions[k]);
            if(id!=world.ids.end()&&world.dimension(id->second)==k){
                int here=id->second;
                auto linked=[&](int a,int b){
                    auto& links=world.nodes[a].links;
                    return find(links.begin(),links.end(),b)!=links.end();
                };
                for(auto [other,tip]:axisEnds)if(linked(here,other)||linked(other,here)){
                    auto [wa,wb]=s.linkWidths(world,other,here,view);
                    thread(tip,end,sky,.08f,.54f,wa,wb);
                }
                axisEnds.emplace_back(here,end);
            }
            line(o,end,c,current?.92f:.55f,State::stroke(s.axisWeight(world,s.focus,k,view)));
            for(int j=1;j<=6;j++){
                P p=lerp2(o,end,j/7.f);
                line({p.x-dy*3,p.y+dx*3},{p.x+dy*3,p.y-dx*3},c,.7f);
            }
            for(float sign:{-1.f,1.f})line(end,{end.x-dx*10+sign*dy*4,end.y-dy*10-sign*dx*4},c,.85f,1.6f);
            line(end,{clamp(end.x,tag.left,tag.right),clamp(end.y,tag.top,tag.bottom)},c,.62f);
            captions.push_back({tag,name,c,current});
            hit(tag,AxisHit,k);used.push_back(tag);
            if(++placed>=(w<520?5:9))break;
        }
        for(auto& [tag,name,c,current]:captions){
            box(tag,current?0x344968:0x11172a,5,.98f);outline(tag,c,5);
            label(name,tag,12,c,true,true);
        }
        glow(o,25,gold,.8f);ring(o,8,white);dot(o,3,gold);
    }
    void drawRoom(R r,int view,P destination,float curl){
        if(artOnly)return;
        showPast=trails;
        auto points=renderSky(world,s,r,view,selected,curl,destination);
        if(flight.active())return;
        float w=r.right-r.left;
        vector<R> used;
        float top=r.top+39;
        R cardRect{};
        if(detail){
            float span=min(490.f,w-32);
            float left=(r.left+r.right-span)/2;
            R area{left,top,left+span,top+(span<385?137.f:111.f)};
            int related=s.theme(world,view);
            if(related!=s.focus)area.bottom+=33;
            cardRect=area;used.push_back(area);
        }
        for(auto [p,i,offscreen]:points){
            float radius=offscreen?12.f:clamp(.058f*min(w,r.bottom-r.top)*s.zoom*2.6f/
                (s.direction(world,i,view,s.time)-s.eye).length(),14.f,86.f);
            hit({p.x-radius,p.y-radius,p.x+radius,p.y+radius},NodeHit,i);
            used.push_back({p.x-radius,p.y-radius,p.x+radius,p.y+radius});
        }
        roomAxes(r,view,used);
        // Give visible labels priority over direction markers.
        stable_sort(points.begin(),points.end(),[](auto a,auto b){return a.offscreen<b.offscreen;});
        for(auto [p,i,offscreen]:points){
            auto& n=node(i);
            float half=min(w*.46f,max(30.f,11+4.3f*world.title(i).size()));
            float x=clamp(p.x,r.left+half+6,r.right-half-6);
            for(int j=0;j<32;j++){
                float y=p.y+(j%2?-1:1)*(29+27.f*(j/2));
                R tag{x-half,y-12,x+half,y+12};
                if(tag.top<top||tag.bottom>r.bottom-4)continue;
                if(any_of(used.begin(),used.end(),[&](R a){return tag.right>a.left&&tag.left<a.right&&tag.bottom>a.top&&tag.top<a.bottom;}))continue;
                C tint=world.terms.contains(i)?0x73f1d0:colors[n.group];
                line(p,{x,y},tint,.42f);
                box(tag,0x071321,6,.92f);outline(tag,i==selected?tint:edge,6);
                label(world.title(i),tag,13,offscreen?dim:tint,true,true);
                hit(tag,NodeHit,i);used.push_back(tag);break;
            }
        }
        if(detail){
            hit(cardRect,Detail);
            int related=s.theme(world,view);
            auto& focus=node(s.focus);
            R area=cardRect;
            float left=area.left;
            box(area,0x050e1e,12,.88f);outline(area,edge,12);
            label(world.title(s.focus),{left+16,top+5,area.right-78,top+40},21,colors[focus.group],true);
            button({area.right-73,top+9,area.right-10,top+34},L"Hide N",Detail);
            label(focus.inside,{left+16,top+43,area.right-14,area.bottom-(related!=s.focus?37.f:5.f)},14,white,false,false,true);
            if(related!=s.focus)button({cardRect.left+12,cardRect.bottom-36,cardRect.right-12,cardRect.bottom-7},
                world.observerTitle(view)+L"   →   "+world.title(related),Follow,true,related);
        }
        if(points.empty())label(L"No visible links. Raise another space.",r,15,gold,true,true);
    }
    void mapScene(R r,int view,P center,P target,P destination,float curl){
        float w=r.right-r.left,h=r.bottom-r.top,u=min(w,h);
        if(s.inside){drawRoom(r,view,destination,curl);return;}
        C tone=colors[node(s.focus).group];
        bool inner=flight.active()&&s.focus==flight.target;
        float travel=inner?flight.depth-1:curl;
        vault(r,lerp2(center,destination,curl),s,view,tone,travel);
        glow({center.x-w*.35f,center.y-h*.2f},u*.78f,0x225180,.23f);
        glow({center.x+w*.36f,center.y+h*.33f},u*.67f,0x482862,.24f);
        for(auto a:stars){
            float x=a.x-s.yaw*.06f-s.eye.x*.06f*a.z,y=a.y+s.pitch*.1f+s.eye.y*.06f*a.z;
            dot({r.left+w*(x-floorf(x)),r.top+h*(y-floorf(y))},.32f+a.z*.72f,white,.13f+.36f*a.z);
        }
        float magnify=s.zoom*(1+.55f*powf(1-arrival,3));
        auto loc=[&](int i,float t){
            auto v=s.point(world,i,view,t);
            float f=u*.41f*magnify*3.5f/max(.45f,3.5f+v.z);
            P q{center.x+f*v.x,center.y-f*v.y};
            if(!curl)return q;
            float dx=q.x-target.x,dy=q.y-target.y;
            float d=hypotf(dx,dy)/u;
            float spread=1+curl*(2.2f+1.6f/(d+.22f));
            float theta=curl*.6f/(1+d);
            return P{destination.x+spread*(dx*cosf(theta)-dy*sinf(theta)),
                     destination.y+spread*(dx*sinf(theta)+dy*cosf(theta))};
        };
        P origin=loc(s.focus,s.time);
        auto nearIds=s.neighbors(world,view);
        if(nearIds.empty())label(L"No visible links. Go back or raise another space.",
            {r.left+5,r.top+40,r.right-5,r.top+68},13,gold,true,true);
        vector<pair<int,P>> pts{{s.focus,origin}};
        for(auto i:nearIds){
            auto p=loc(i,s.time);
            pts.emplace_back(i,p);
            C c=colors[node(i).group];
            auto [wa,wb]=s.linkWidths(world,s.focus,i,view);
            for(int j=-2;j<=2;j++)
                thread(origin,p,c,(i%2?1:-1)*(.24f+j*.041f),j?.13f:i==selected?.95f:.62f,j?.7f:wa,j?.7f:wb);
            if(trails){
                P prev=p;
                for(int k=1;k<=16;k++){
                    P q=loc(i,s.time-k*.009f);
                    line(prev,q,c,.56f*(1-k/17.f),1.5f);prev=q;
                }
            }
        }
        set<pair<int,int>> drawn;
        for(auto [i,p]:pts)if(i!=s.focus)
            for(auto [j,q]:pts)if(j!=s.focus&&j!=i&&find(node(i).links.begin(),node(i).links.end(),j)!=node(i).links.end()
                                  &&drawn.insert(minmax(i,j)).second){
                auto [wa,wb]=s.linkWidths(world,i,j,view);
                thread(p,q,colors[node(i).group],.24f,.48f,wa,wb);
            }
        vector<R> taken;
        if(!clean)taken.push_back({r.left,r.bottom-153,r.left+210,r.bottom});
        for(auto [i,p]:pts){
            bool root=i==s.focus,sel=i==selected;
            C c=colors[node(i).group];
            float size=root?18.f:clamp(8.f-s.point(world,i,view,s.time).z*2,4.f,14.f);
            glow(p,size*5,c,.55f);glow(p,size*2,c,.82f);
            ring(p,size*1.33f,c,.73f);ring(p,size*1.57f,c,.22f);
            if(root)lens(p,size*1.6f,c,.88f);
            if(sel)ring(p,size*1.92f,white,.95f);
            dot(p,size*.76f,c,.6f);dot(p,size*.43f,white,.95f);
            dot({p.x-size*.22f,p.y-size*.24f},size*.17f,white);
            if(!flight.active())hit({p.x-size-5,p.y-size-5,p.x+size+5,p.y+size+5},NodeHit,i);
            taken.push_back({p.x-size-4,p.y-size-4,p.x+size+4,p.y+size+4});
        }
        for(auto [i,p]:pts){
            if(!inside(r,p)||(flight.active()&&(!inner||flight.depth<.55f)))continue;
            auto& n=node(i);bool root=i==s.focus,sel=i==selected;
            float half=min(w*.46f,max(31.f,10+4.4f*world.title(i).size())),x=clamp(p.x,r.left+half+4,r.right-half-4);
            R tag{};
            for(int j=0;j<24;j++){
                float y=p.y+(j%2?-1:1)*((root?48:30)+j/2*27.f);
                tag={x-half,y-12,x+half,y+12};
                if(tag.top<r.top+38||tag.bottom>r.bottom-4)continue;
                if(none_of(taken.begin(),taken.end(),[&](R a){return tag.right>a.left&&tag.left<a.right&&tag.bottom>a.top&&tag.top<a.bottom;}))break;
            }
            taken.push_back(tag);
            C c=colors[n.group];
            line(p,{x,(tag.top+tag.bottom)/2},c,.42f);
            box(tag,0x0a1423,6,.95f);outline(tag,sel?c:edge,6);
            label(world.title(i),tag,root?15:13,sel?white:c,true,true);if(!flight.active())hit(tag,NodeHit,i);
        }
    }
    void panel(float x){
        box({x,60,W,H},0xb1422);
        line({x,60},{x,H},edge);
        auto& n=node(selected);
        float l=x+20,b=W-20;
        auto row=[&](float y,float height=24){return R{l,y,b,y+height};};
        if(cruising){instruments(world,s,selected,l,b);return;}
        label(selected==s.focus?L"CURRENT POINT":L"SELECTED POINT",row(74),11,dim,true);
        label(world.title(selected),row(99,34),24,colors[n.group],true);
        label(n.note,row(142,65),13,white,false,false,true);
        button(row(210,33),selected==s.focus?L"Recenter camera":L"Enter "+world.title(selected)+L"    →",Enter,true);
        label(L"SPACE INFLUENCE",row(255),11,dim,true);
        for(int g=0;g<4;g++){
            float y=284+g*49.f;
            C c=colors[g];
            R title=row(y,22);
            if(g==s.frame)box({l-6,y+1,l-3,y+21},c,1);
            label(S(groups[g])+(s.frame==g?L"   ·   axes":L""),title,14,c,true);
            label(to_wstring(lround(s.weight[g]*100))+L"%",{b-42,y,b+6,y+22},13,white,false,true);
            hit(title,Frame,g);
            float end=l+(b-l)*s.weight[g];
            box(row(y+31,4),edge,2);box({l,y+31,end,y+35},c,2);
            dot({end,y+33},5,c);hit(row(y+23,21),Weight,g);
        }
        button(row(484,26),S(groups[s.frame])+L"   "+to_wstring(s.bank+1)+L"/5     Z  ‹    ›  X",Bank);
        for(int j=0;j<5;j++){
            float y=515+j*24.f;
            C c=colors[s.frame];
            int k=s.page()*5+j;
            label(S(1,L"XYZWU"[j]),row(y),13,c,true);
            label(axes[k],{l+24,y,b,y+24},13,white);
            box({b-74,y+10,b,y+13},edge,2);
            box({b-74,y+10,b-74+n.c[k]*74,y+13},c,2);
        }
        if(H>762)label(L"← →   Select     ↑ ↓   Travel\nEnter   Visit      V   All shortcuts",row(699,52),13,gold,true,false,true);
        if(H>704)label(L"F2   Sketch      F3   Text\nF4   Cruise     F6   AI library",row(643,50),12,dim,false,false,true);
    }
    void popup(){
        if(!menu)return;
        if(menu==10){compareBooks();return;}
        if(menu==9){nameDialog();return;}
        if(menu==8){directory(world,s,selected);return;}
        if(menu==7){readingCard();return;}
        if(menu==5){editor();return;}
        float x=menu==1?325:menu==2?568:W-314;
        float y=54;
        if(menu==3){
            box({0,0,W,H},0x020509,0,.65f);
            x=W/2-386;y=H/2-268;
            box({x,y,x+772,y+536},card,14);outline({x,y,x+772,y+536},edge,14);
            label(L"FIELD GUIDE",{x+24,y+8,x+180,y+48},13,sky,true);
            for(int i=0;i<int(size(guide));i++){
                float top=y+48+28*i;
                button({x+12,top,x+200,top+25},guide[i].title,HelpTopic,i==helpIndex,i);
            }
            button({x+12,y+483,x+200,y+521},L"Close    Esc",Close);
            line({x+212,y+16},{x+212,y+520},edge);
            x+=212;
            auto& topic=guide[helpIndex];
            label(topic.title,{x+25,y+8,x+308,y+58},22,white,true);
            button({x+313,y+12,x+465,y+49},L"All controls   F12",ControlsTable,true);
            button({x+473,y+12,x+539,y+49},L"PDF",GuidePdf);
            if(helpIndex){
                label(topic.purpose,{x+25,y+74,x+535,y+193},17,white,false,false,true);
                label(L"HOW TO USE IT",{x+25,y+199,x+535,y+229},13,sky,true);
                label(topic.controls,{x+25,y+234,x+535,y+365},16,white,false,false,true);
                label(L"TRY THIS",{x+25,y+374,x+535,y+404},13,gold,true);
                label(topic.tryIt,{x+25,y+409,x+535,y+520},16,white,false,false,true);
                return;
            }
            for(auto text:shortcuts){
                bool section=S(text).find(L"  ")==S::npos;
                y+=25;label(text,{x+25,y+31,x+545,y+57},section?12:13,section?sky:white,section);
            }
            return;
        }
        int count=rowCount();
        auto ids=availableObservers();
        float w=menu==4?294.f:380.f;
        x=min(x,W-w-10);
        int limit=min(count,int((H-y-88)/38));
        int first=max(0,rowIndex-limit+1);
        box({x-5,y-5,x+w+5,y+limit*38.f+5},0x060e19,9);
        for(int i=first;i<first+limit;i++,y+=38){
            R r{x,y,x+w,y+35};
            if(menu==4)button(r,i?world.title(marks[i-1].focus)+L"   /   "+world.observerTitle(marks[i-1].view)+
                L"   ·   "+to_wstring(lround(marks[i-1].time*100))+L"%":L"+   Save current view",Restore,!i,i-1);
            else{
                int id=ids.at(i);
                if(world.obs[id].editable()){
                    r.right-=132;
                    button({x+w-126,y,x+w-70,y+35},L"Edit",EditProfile,false,id);
                    button({x+w-64,y,x+w,y+35},L"Delete",DeleteProfile,false,id);
                }
                button(r,world.observerTitle(id),Choose,id==(menu==1?s.view:s.second),id);
            }
            if(i==rowIndex)outline(r,gold,6);
        }
        if(menu!=4){
            button({x,y,x+w,y+35},L"+  Perspective   Ctrl+P",Create);
            button({x,y+38,x+w,y+73},L"Your name    Ctrl+N",RenameExplorer);
        }
    }
    // Sample the composited back buffer before presentation, including D2D overlays.
    unsigned long long signature(){
        ComPtr<ID3D11Texture2D> src,read;
        ok(chain->GetBuffer(0,IID_PPV_ARGS(&src)));
        D3D11_TEXTURE2D_DESC desc{};
        src->GetDesc(&desc);
        desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=desc.MiscFlags=0;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ok(device->CreateTexture2D(&desc,nullptr,&read));
        art.ctx->CopyResource(read.Get(),src.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        ok(art.ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&map));
        unsigned long long sig=0;
        unsigned lit=0;
        for(UINT y=20;y<desc.Height-10;y+=7){
            auto row=reinterpret_cast<unsigned*>(static_cast<BYTE*>(map.pData)+y*map.RowPitch);
            for(UINT x=10;x<desc.Width-10;x+=7){
                unsigned pixel=row[x]&0xffffff;
                if(pixel>0x302020)lit++;
                sig=sig*131+pixel;
            }
        }
        art.ctx->Unmap(read.Get(),0);
        check(lit>25);
        return sig;
    }
    bool verifyPixels=false;
    unsigned long long sample=0;
    void testMouse(){
        auto original=s;int prior=selected;
        int id=s.focus==0?1:0;
        hits={{{0,0,100,100},NodeHit,id}};
        selected=id;
        pointerDown({12,12},true);pointerMove({14,13});pointerUp({42,26},true);
        check(s.focus==original.focus&&s.yaw!=original.yaw);
        auto turned=s;s=original;
        pointerDown({12,12},false);pointerUp({42,26},false);
        check(s.yaw==turned.yaw&&s.pitch==turned.pitch);
        selected=s.focus;pointerDown({12,12},true);pointerUp({12,12},true);
        check(selected==id&&s.focus==original.focus);
        hits={{{0,0,100,30},Timeline,0}};
        pointerDown({10,10},true);pointerMove({65,10});pointerUp({65,10},true);
        check(abs(s.time-.65f)<.001f);
        s=original;selected=prior;hits.clear();
    }
    void testEditors(const filesystem::path& dir){
        auto press=[&](Action action,int requested=0){
            auto it=find_if(hits.begin(),hits.end(),[&](auto h){return h.action==action&&h.index==requested;});
            check(it!=hits.end());
            auto r=it->rect;
            click({(r.left+r.right)/2,(r.top+r.bottom)/2},false);
        };
        auto original=world.explorer;
        beginName();character(L'Q');draw();
        click({W/2,H/2},false);click({2,2},false);key(VK_ESCAPE);
        check(menu==9&&draft==L"Q");
        press(ConfirmEntry);
        check(menu==0&&world.explorer==L"Q");
        world.explorer=original;filesystem::remove(dir/L"explorer.txt");

        beginObserver();draft=L"Test random axes";
        while(!uniqueName(world,draft))draft+=L"x";
        draw();click({W/2,H/2-180},false);click({2,2},false);key(VK_ESCAPE);
        check(menu==5&&!draft.empty());
        for(int n:{12,5,11,6,10,7,9,8}){
            press(RandomCount,n);draw();
            check(menu==5&&axisMode&&topics.empty()&&int(chosenAxes.size())==n);
            check(chosenAxes.front()>=0&&chosenAxes.back()<world.count());
            check(adjacent_find(chosenAxes.begin(),chosenAxes.end())==chosenAxes.end());
        }
        press(ToggleChoice,-1-cursor);check(chosenAxes.size()==7&&menu==5);
        key(VK_TAB);check(chosenAxes.size()==8);
        press(ChoiceMode,0);draw();press(ToggleChoice,cursor);
        check(!topics.empty());press(RandomCount,12);draw();
        auto expected=chosenAxes;
        int oldView=s.view;
        press(ConfirmEntry);
        check(!menu&&world.obs.back().subjects.empty()&&world.obs.back().emphasis==expected);
        int profile=s.view;
        auto before=world;before.obs.pop_back();
        Journeys prior;prior.begin(dir,moment());prior.start-=40;prior.finish(world,moment());
        key('O');draw();press(EditProfile,profile);
        check(menu==5&&editing==profile&&chosenAxes==expected&&draft==world.obs[profile].display());
        draw();press(ChoiceMode,0);draw();press(ToggleChoice,cursor);
        int subject=topics.front();
        key('A',false,true);character(L'Q');
        while(!uniqueName(world,draft))draft+=L"x";
        S renamed=draft;
        press(ConfirmEntry);
        check(!menu&&s.view==profile&&world.observerTitle(profile)==renamed);
        key('O');key(VK_F2);
        check(menu==5&&topics==vector<int>{subject}&&chosenAxes==expected&&draft==renamed);
        key('A',false,true);key(VK_BACK);key(VK_RETURN);
        World loaded=before;loadObservers(loaded,personal,true);
        check(loaded.obs.size()==before.obs.size()+1&&loaded.obs.back().emphasis==expected);
        check(loaded.observerTitle(profile)==renamed&&loaded.obs.back().subjects==vector<int>{subject});
        for(int k:expected)check(loaded.obs.back().gain[k]==1);
        check(!removeObserver(world,0,personal)&&removeObserver(world,profile,personal));
        check(availableObservers().size()==before.obs.size());
        loaded=before;loadObservers(loaded,personal,true);
        check(loaded.obs[profile].removed);
        prior.open(prior.path,loaded);Moment frame;prior.advance(prior.duration,frame);
        check(prior.ended()&&frame.v.state.view==profile);
        prior.in.close();filesystem::remove(prior.path);
        world=move(before);s.view=oldView;
        filesystem::remove(personal);
    }
    void testJourneys(int destination){
        auto dir=filesystem::temp_directory_path()/(L"JIP-test-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(GetTickCount64()));
        check(filesystem::create_directory(dir));
        auto original=personal;personal=dir/L"test.jsonl";
        home();testMouse();testEditors(dir);home();draw();
        key(VK_F1);
        for(int i=0;i<int(size(guide));i++){
            check(menu==3&&helpIndex==i);draw();
            check(any_of(hits.begin(),hits.end(),[](auto h){return h.action==GuidePdf;}));
            key(VK_DOWN);
        }
        auto booklet=guideData();
        check(booklet.GetNamedArray(L"topics").Size()==size(guide));
        check(booklet.GetNamedArray(L"shortcuts").Size()==size(shortcuts));
        key(VK_ESCAPE);draw();
        int root=s.focus;
        for(Action cmd:{Prompt,Collections,Investigate})check(any_of(hits.begin(),hits.end(),[&](auto h){return h.action==cmd;}));
        auto snapshot=s;snapshot.compare=true;snapshot.weight[0]=0;snapshot.pivots[2]=.125f;
        S prompt=spacePrompt(world,snapshot,activeCollection,true);
        PromptPreview preview{spacePrompt(world,snapshot,activeCollection,false),prompt};
        HWND box=CreateDialogParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(103),hwnd,PromptPreview::dialog,LPARAM(&preview));
        check(box!=nullptr);
        check(GetWindowTextLength(GetDlgItem(box,1101))>=int(preview.brief.size()));
        SendDlgItemMessage(box,1102,BM_CLICK,0,0);
        check(GetWindowTextLength(GetDlgItem(box,1101))>=int(prompt.size()));
        DestroyWindow(box);
        check(prompt.find(L"Physical=0")!=S::npos&&prompt.find(L"3 toward 4 = 0.125")!=S::npos);
        for(auto& d:world.dimensions)check(prompt.find(d)!=S::npos);
        for(auto& o:world.obs)if(!o.removed)check(prompt.find(o.display())!=S::npos);
        for(auto& [id,t]:world.terms)if(t.active)check(prompt.find(world.nodes[id].name)!=S::npos);
        check(!currentReading().HasKey(L"from"));
        for(Action command:{ExportPack,ImportPack})
            check(any_of(hits.begin(),hits.end(),[&](auto h){return h.action==command&&h.rect.left>W/2&&h.rect.top<60;}));
        check(any_of(hits.begin(),hits.end(),[&](auto h){return h.action==InterpretView&&h.rect.left>W/2;}));
        selected=destination;
        auto query=investigation();
        check(query.GetNamedString(L"kind")==L"research"&&query.GetNamedArray(L"indirectPaths").Size()<=3);
        check(!query.HasKey(L"localQuery"));
        auto readingNow=currentReading();
        check(readingNow.GetNamedObject(L"from").GetNamedString(L"name")==L"You");
        check(S(readingNow.GetNamedObject(L"target").GetNamedString(L"name").c_str())==world.title(destination));
        s.compare=true;check(currentReading().GetNamedArray(L"lenses").Size()==2);s.compare=false;
        selected=root;
        if(latest.point>=0){
            check(s.sourceOnly&&s.inside&&s.view==0&&history.empty());
            auto points=s.neighbors(world);
            check(find(points.begin(),points.end(),destination)!=points.end());
            int ai=world.id(L"AI");
            check(find(points.begin(),points.end(),ai)!=points.end());
            State other=s;other.arrive(ai);
            auto peers=other.neighbors(world);check(find(peers.begin(),peers.end(),root)!=peers.end());
            for(int i:points)check(i>=world.originalCount||i==ai);
            for(auto& h:hits)if(h.action==NodeHit)check(h.index>=world.originalCount||h.index==ai);
            key('G',false,true);check(!s.sourceOnly);key('G',false,true);
        }
        // A retreat and immediate reversal over a live point must stay local.
        auto hitPoint=find_if(hits.begin(),hits.end(),[&](auto h){return h.action==NodeHit&&h.index==destination;});
        if(latest.point>=0){
            check(hitPoint!=hits.end());
            auto r=hitPoint->rect;P pointer{(r.left+r.right)/2,(r.top+r.bottom)/2};
            arrived=GetTickCount64();wheel(pointer,-1);check(zoomGoal<1&&zoomGoal>0);
            wheel(pointer,1);check(zoomGoal==1&&!flight.active()&&s.focus==root&&history.empty());
            travel(destination,5);for(int j=0;j<100;j++)advance(.016f);
            check(s.focus==destination&&s.inside);
            check(currentReading().GetNamedString(L"localTitle")==readingNow.GetNamedString(L"localTitle"));
            wheel(pointer,-1);check(s.focus==destination&&zoomGoal<1&&history.size()==1);
            key(VK_BACK);check(s.focus==root&&s.inside&&selected==destination);
            key(VK_BROWSER_FORWARD);check(s.focus==destination);home();
        }
        key('R',false,true);check(journeys.recording());draw();
        selected=destination;travel(destination,2);advance(.08f);
        journeys.start-=100;journeys.capture(moment(),true);
        auto midpoint=journeys.stamp;
        journeys.start-=500;enter(destination);
        s.view=2;s.compare=true;s.second=1;s.yaw=.76f;s.zoom=1.2f;s.pivots[2]=.34f;
        key('R',false,true);check(!journeys.recording());
        journeys.list(recordingDir(),world);check(journeys.files.size()==1);
        HWND dlg=CreateDialogParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(102),hwnd,Journeys::dialog,LPARAM(&journeys));
        check(dlg&&SendDlgItemMessage(dlg,1001,LB_GETCOUNT,0,0)==1);
        check(IsWindowEnabled(GetDlgItem(dlg,1004)));
        check(IsWindowEnabled(GetDlgItem(dlg,1005))&&IsWindowEnabled(GetDlgItem(dlg,1006)));
        HWND countDialog=CreateDialog(GetModuleHandle(nullptr),MAKEINTRESOURCE(104),hwnd,Journeys::quantity);
        check(countDialog&&GetDlgItemInt(countDialog,1104,nullptr,FALSE)==4);
        check(GetDlgItemInt(countDialog,1105,nullptr,FALSE)==3);
        DestroyWindow(countDialog);
        Pictures config;
        HWND options=CreateDialogParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(105),hwnd,Pictures::dialog,LPARAM(&config));
        check(options&&GetDlgItemInt(options,1104,nullptr,FALSE)==12);
        SendDlgItemMessage(options,1103,BM_CLICK,0,0);
        check(IsDlgButtonChecked(options,1103)==BST_CHECKED&&!IsDlgButtonChecked(options,1101));
        DestroyWindow(options);
        DestroyWindow(dlg);
        auto stops=recordedReading(journeys.files.front()).GetNamedArray(L"stops");
        check(stops.Size()==2&&stops.GetObjectAt(0).GetNamedString(L"observer")==L"You");
        check(stops.GetObjectAt(0).GetNamedArray(L"approached").Size()==1);
        check(stops.GetObjectAt(1).GetNamedString(L"observer")==L"Echo");
        check(stops.GetObjectAt(1).GetNamedString(L"comparedWith")==L"Atlas");
        check(stops.GetObjectAt(1).GetNamedArray(L"pivots").Size()==1);
        home();replay(journeys.files.front());check(journeys.replaying()&&s.focus==root);
        replayTick(midpoint);draw();check(flight.active()&&flight.target==destination&&flight.depth>0);
        key(VK_SPACE);check(journeys.paused);key(VK_SPACE);
        replayTick(journeys.duration);draw();
        check(journeys.ended()&&s.focus==destination&&s.view==2&&s.compare&&s.pivots[2]==.34f&&s.yaw==.76f&&s.zoom==1.2f);
        check(currentReading().GetNamedString(L"localTitle")==readingNow.GetNamedString(L"localTitle"));
        key(VK_ESCAPE);check(!journeys.replaying()&&s.focus==root);
        replay(journeys.path);replayTick(journeys.duration);key(VK_RETURN);
        check(!journeys.replaying()&&s.focus==destination);key(VK_BACK);check(s.focus==root);
        filesystem::remove(journeys.path);filesystem::remove(recordingDir());filesystem::remove(dir/L"Journeys");filesystem::remove(dir);
        personal=original;home();
    }
    void testBackground(int id){
        reset();artOnly=clean=true;
        s.arrive(id);selected=id;draw();
        auto still=sample;
        backgroundTick(2.f);draw();
        check(sample!=still&&s.time==0&&!playing);
        still=sample;key(VK_SPACE,false,true);check(!ambient&&!playing);
        key('D',false,true);check(!art.procedural);key('D',false,true);check(art.procedural);
        backgroundTick(2.f);draw();check(sample==still);
        magnifyBy(1.5f);backgroundTick(.04f);check(s.zoom>1&&s.zoom<1.5f);
        for(int i=0;i<25;i++)backgroundTick(.04f);
        check(s.zoom==1.5f);
        draw();still=sample;
        blendChanges=true;
        enter(id+1);draw();check(art.fade==0);
        backgroundTick(.45f);draw();check(sample!=still&&art.fade>0&&art.fade<1);
        enter(id+2);draw();check(art.fade==0);
        backgroundTick(1.3f);draw();check(art.fade==1);
        still=sample;draw();check(sample==still);
        flight={id+3,.9999f,1};draw();advance(.016f);draw();
        check(s.focus==id+3&&art.fade==1);
        blendChanges=false;
        s.arrive(0);selected=0;draw();still=sample;
        ambient=true;backgroundTick(2.f);draw();check(sample==still);
        reset();
    }
    void renderTests(){
        blendChanges=false;verifyPixels=true;beginName();draw();key(VK_RETURN);artOnly=true;clean=true;
        set<unsigned long long> images;
        for(int i=0;i<int(world.nodes.size());i++){
            s.arrive(i);selected=i;draw();
            check(images.insert(sample).second);
        }
        s.arrive(world.id(L"World"));s.view=1;draw();auto first=sample;
        art.picture=art.sheets.begin()->second.texture;art.pictureNode=s.focus;
        art.opacity=.9f;draw();check(sample!=first);
        art.opacity=0;draw();check(sample==first);art.picture.Reset();
        art.paintings[s.focus]={art.sheets.begin()->second.texture,.9f};
        draw();check(sample!=first);art.paintings.clear();
        check(art.memoryMural.Get()!=nullptr);
        {
            // An in-flight request must not block a cached approach or cause
            // an image from an abandoned destination to appear in this room.
            Pictures queue;
            queue.paint=true;queue.used=queue.limit;
            promise<int> busy;queue.generating=busy.get_future();
            int memory=world.id(L"Memory"),signal=world.id(L"Signal");
            queue.update(art,world,s,device,1,memory,s.focus);
            check(queue.lastTarget==memory&&art.paintings.contains(memory));
            queue.update(art,world,s,device,1,signal,s.focus);
            check(queue.lastTarget==signal&&queue.generating.valid());
            auto axisState=s;
            axisState.attention=0;
            auto key=Pictures::motif(world.dimensions[0]);
            queue.resident[key]=art.memoryMural;
            queue.update(art,world,axisState,device,1,-1,s.focus);
            check(art.paintings.contains(s.focus)&&queue.displayed.at(s.focus)==key);
            draw();check(sample!=first);
            busy.set_value(0);
            queue.transparency=100;queue.paint=false;queue.update(art,world,s,device,1,-1,s.focus);
            check(art.paintings.empty());
        }
        s.view=2;draw();check(first!=sample);
        s.yaw=3.14159265f;draw();check(first!=sample);
        s.compare=true;artOnly=false;clean=false;draw();
        flight={world.id(L"Signal"),.6f,.6f};draw();
        flight={};key(VK_F4);draw();first=sample;key('1');draw();check(first!=sample);
        if(filesystem::exists(personal.parent_path()/L"original.jpg")){
            check(art.sheets.contains(-1));
            s.arrive(world.id(L"Drawing"));selected=s.focus;clean=artOnly=true;draw();first=sample;
            key(VK_F5);draw();check(first!=sample);key(VK_F5);
            key(VK_F2);check(menu==6&&sketch);draw();first=sample;
            key(VK_DOWN);draw();check(first!=sample);
            key(VK_RETURN);check(s.inside&&s.focus==world.id(L"Paper"));
        }
    }
    void draw(){
        if(!rt||IsIconic(hwnd))return;
        dirty=false;hits.clear();
        float x=clean?W:W-274,y=clean?0.f:60.f,t=clean?H:H-98;
        Background next{s.focus,s.view,s.compare?s.second:-1,s.inside,s.compare,art.procedural};
        if(blendChanges&&shown.focus>=0&&!(shown==next)&&portalTarget!=s.focus)
            art.transition();
        shown=next;
        portalTarget=flight.depth>.95f?flight.target:-1;
        art.begin(*this);
        if(s.compare){backdrop({0,y,x/2,t},s.view);backdrop({x/2,y,x,t},s.second);}
        else backdrop({0,y,x,t},s.view);
        art.end();
        rt->BeginDraw();
        if(s.compare){
            scene({0,y,x/2,t},s.view);scene({x/2,y,x,t},s.second);
            line({x/2,y},{x/2,t},edge);
        }else scene({0,y,x,t},s.view);
        if(!clean){
            box({0,0,W,60},0x0b1422);line({0,59},{W,59},edge);
            ring({27,30},12,gold);ring({32,30},8,sky);dot({26,30},3,white);

            button({253,13,315,47},L"Home",Start);
            button({325,13,458,47},world.observerTitle(s.view)+L"    ▾",ObserverA);
            button({464,13,min(554.f,W-338),47},L"Compare",Compare,s.compare);
            float right=s.compare?696.f:558.f;
            float toolEdge=W-338,lower=15;
            auto tool=[&](float width,const S& text,Action action,bool active=false){
                if(toolEdge-width>=right+6){
                    button({toolEdge-width,13,toolEdge,47},text,action,active);
                    toolEdge-=width+6;
                }else{
                    button({lower,t-39,lower+width,t-7},text,action,active);
                    lower+=width+6;
                }
            };
            if(s.compare){
                if(W<1034)tool(128,world.observerTitle(s.second)+L"    ▾",ObserverB);
                else button({568,13,696,47},world.observerTitle(s.second)+L"    ▾",ObserverB);
            }
            tool(100,L"Investigate",Investigate);
            tool(109,L"Collections",Collections);
            tool(77,L"Prompt",Prompt);
            tool(65,L"Story",Story);
            tool(99,L"Bookmarks",Save,menu==4);
            tool(53,L"Hide",Hide);
            button({W-332,13,W-242,47},L"Interpret",InterpretView,true);
            button({W-236,13,W-162,47},L"Export",ExportPack);
            button({W-156,13,W-82,47},L"Import",ImportPack);
            button({W-76,13,W-16,47},L"Help",Help);
            panel(x);
            box({0,t,x,H},0x0b1422);line({0,t},{x,t},edge);
            button({15,t+9,80,t+39},L"‹  Back",Previous);
            float left=92;
            if(!forwardVisits.empty()){
                button({85,t+9,167,t+39},L"Forward  ›",ForwardVisit);
                left=175;
            }
            S path;
            for(size_t i=history.size()>3?history.size()-3:0;i<history.size();i++)
                path+=world.title(history[i].state.focus)+L"   /   ";
            if(pictures.catalog.empty())label(path+world.title(s.focus),{left,t+9,x-311,t+39},13,white,true);
            else{
                label(path+world.title(s.focus),{left,t+4,x-311,t+24},13,white,true);
                S mode=pictures.paused?L"Paused":pictures.blocked?L"Check settings":
                    pictures.generating.valid()?L"Painting":pictures.used>=pictures.limit?L"Limit reached":
                    pictures.paint?L"Queue on":L"Local";
                label(pictures.progress()+L"   /   Ctrl+M   /   "+mode,{left,t+25,x-311,t+45},12,sky);
            }
            button({x-304,t+9,x-245,t+39},s.inside?L"Map M":L"In M",MapView);
            button({x-239,t+9,x-175,t+39},L"Text N",Detail,s.inside&&detail);
            button({x-169,t+9,x-109,t+39},full?L"Win G":L"Full G",Full);
            button({x-103,t+9,x-15,t+39},L"Recenter",Reset);
            button({15,t+52,80,t+84},playing?L"Pause":L"Play",Play,playing);
            button({88,t+52,140,t+84},speed==1?L"1×":speed==2?L"2×":L"−1×",Rate);
            button({148,t+52,243,t+84},ambient?L"Drift on":L"Drift off",Drift,ambient);
            float a=255,b=x-151;
            box({a,t+66,b,t+70},edge,2);box({a,t+66,a+(b-a)*s.time,t+70},gold,2);
            dot({a+(b-a)*s.time,t+68},6,gold);hit({a,t+52,b,t+84},Timeline);
            label(to_wstring(lround(s.time*100))+L"%",{b+11,t+52,b+79,t+84},12,gold);
            button({x-76,t+52,x-15,t+84},L"Trails",Trails,trails);
        }else button({W-112,10,W-10,42},L"Controls   H",Hide);
        journeyControls();
        if(menu){hits.clear();if(menu==6){photo(personal.parent_path()/L"original.jpg");notebook();}else popup();}
        HRESULT result=rt->EndDraw();
        if(result==D2DERR_RECREATE_TARGET){resize(hwnd);dirty=true;return;}
        ok(result);if(verifyPixels)sample=signature();else ok(chain->Present(1,0));
    }
};

App app;
LRESULT CALLBACK windowProc(HWND h,UINT msg,WPARAM wp,LPARAM lp)try{
    App& a=app;
    P p{short(LOWORD(lp))/a.scale,short(HIWORD(lp))/a.scale};
    switch(msg){
    case WM_APP+17:
        if(a.libraryProcess||a.journeys.recording()||a.journeys.replaying()||a.browsing||a.menu||!IsWindowEnabled(h))return 0;
        PostMessage(h,WM_CLOSE,0,0);
        return 1;
    case WM_ACTIVATE:
        if(a.full)SetWindowPos(h,LOWORD(wp)==WA_INACTIVE?HWND_NOTOPMOST:HWND_TOPMOST,
            0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        break;
    case WM_GETMINMAXINFO:reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={880,620};return 0;
    case WM_SIZE:if(wp!=SIZE_MINIMIZED){a.resize(h);a.dirty=true;}return 0;
    case WM_DPICHANGED:{
        RECT* r=reinterpret_cast<RECT*>(lp);
        SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);
        return 0;}
    case WM_PAINT:{PAINTSTRUCT ps;BeginPaint(h,&ps);EndPaint(h,&ps);a.dirty=true;return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_TIMER:a.checkLibrary();a.tick();if(a.dirty)a.draw();return 0;
    case WM_CHAR:a.character(wchar_t(wp));return 0;
    case WM_SYSKEYDOWN:if(wp!=VK_F10)break;[[fallthrough]];
    case WM_KEYDOWN:a.key(wp,(lp&(1<<30))!=0,GetKeyState(VK_CONTROL)<0,GetKeyState(VK_SHIFT)<0);return 0;
    case WM_XBUTTONDOWN:if(!a.menu&&!a.journeys.replaying())a.previous(HIWORD(wp)==XBUTTON2);return TRUE;
    case WM_RBUTTONDOWN:case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:
        a.pointerDown(p,msg!=WM_RBUTTONDOWN,msg==WM_LBUTTONDBLCLK);return 0;
    case WM_LBUTTONUP:case WM_RBUTTONUP:a.pointerUp(p,msg==WM_LBUTTONUP);return 0;
    case WM_CAPTURECHANGED:a.leftPending=a.looking=false;a.drag.action=Close;return 0;
    case WM_MOUSEMOVE:a.pointerMove(p);return 0;
    case WM_MOUSEWHEEL:
        {POINT pt{short(LOWORD(lp)),short(HIWORD(lp))};ScreenToClient(h,&pt);
        a.wheel({pt.x/a.scale,pt.y/a.scale},GET_WHEEL_DELTA_WPARAM(wp)/120.f);}
        return 0;
    case WM_CLOSE:if(a.journeys.recording())a.record();break;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProc(h,msg,wp,lp);
}catch(...){PostQuitMessage(2);return 0;}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int){
    S launch=args;
    bool validatePack=launch.starts_with(L"--validate-pack=");
    bool edition=validatePack||launch.starts_with(L"--edition=");
    S editionId=edition?launch.substr(launch.find(L'=')+1):L"";
    if(edition&&(editionId.size()!=32||editionId.find_first_not_of(L"0123456789abcdef")!=S::npos))return 3;
    bool tours=S(args)==L"--compose-tours"||S(args)==L"--check-tours";
    bool verifyBook=tours||S(args)==L"--check-library";
    bool render=verifyBook||S(args)==L"--render-test";
    bool testing=validatePack||render||S(args)==L"--test"||S(args)==L"--test-analysis";
    try{
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        wchar_t path[32768]{};
        GetModuleFileName(nullptr,path,32768);
        app.world.load(filesystem::path(path).parent_path()/L"universe.json");
        app.reset();
        if(testing&&!render&&!validatePack){
            testWorld(app.world);
            analysis::test(app.world);
            if(S(args)==L"--test-analysis"){
                auto folder=filesystem::path(path).parent_path();
                auto graph=app.world;
                for(auto name:{L"live.local.json",L"refine.local.json"}){
                    ifstream f(folder/name,ios::binary);
                    string data((istreambuf_iterator<char>(f)),{});
                    using namespace winrt::Windows::Data::Json;
                    JsonObject j;
                    j.SetNamedValue(L"collection",JsonValue::CreateStringValue(L"Sample"));
                    j.SetNamedValue(L"analysis",JsonObject::Parse(winrt::to_hstring(data)));
                    auto [point,axis,view]=analysis::apply(graph,j);
                    check(point>=40&&axis>=100&&view>=10);
                }
                check(graph.obs.size()==13&&graph.count()==104&&graph.nodes.size()==44);
                return 0;
            }
            set<int> images;
            for(auto& n:app.world.nodes){
                check(n.art>=0&&images.insert(n.art).second);
                check(filesystem::exists(filesystem::path(path).parent_path()/L"art"/(L"scene-"+to_wstring(n.art/4)+L".png")));
            }
            State test;
            test.arrive(app.world.id(L"World"));
            check(test.theme(app.world,1)==app.world.id(L"Pattern"));
            check(test.theme(app.world,2)==app.world.id(L"Signal"));
            for(int i=0;i<int(app.world.nodes.size());i++){
                test.arrive(i);
                for(int v=0;v<int(app.world.obs.size());v++){
                    auto links=test.neighbors(app.world);
                    check(find(links.begin(),links.end(),test.theme(app.world,v))!=links.end());
                }
            }
            auto temp=filesystem::temp_directory_path()/(L"Journey-test-"+to_wstring(GetCurrentProcessId())+L".jsonl");
            check(!filesystem::exists(temp));
            auto prefs=temp.parent_path()/(L"jip-display-test-"+to_wstring(GetCurrentProcessId()));
            filesystem::create_directories(prefs);
            Pictures saved;bool visible=true;
            saved.load(prefs,{},visible);saved.enabled=true;saved.save(false);
            Pictures savedPrefs;savedPrefs.load(prefs,{},visible);
            check(!visible&&savedPrefs.enabled&&savedPrefs.transparency==10);
            saved.enabled=false;saved.paint=true;saved.limit=6;saved.save(false);
            savedPrefs.load(prefs,{},visible);
            check(savedPrefs.paint&&!savedPrefs.enabled&&savedPrefs.limit==6);
            auto shared=prefs/L"shared",one=prefs/L"one",two=prefs/L"two";
            auto bundled=filesystem::path(path).parent_path()/L"art"/L"memory.jpg";
            map<S,S> labels={{L"memory",L"Memory"},{L"memories",L"Memories"}};
            check(Pictures::scan(one,shared,bundled,labels)==set<S>{L"memory"});
            check(Pictures::scan(two,shared,{},labels)==set<S>{L"memory"});
            check(Pictures::mural(two,L"memory").filename()==L"paint-3348685368019988462.jpg");
            check(Pictures::createPainting(L"memory",two,shared,{},saved.cancel,false)==5);
            saved.catalog=labels;saved.ready={L"memory"};
            check(saved.nextJob(app.world,app.s,{app.world.id(L"Memory")})==L"memories");
            saved.force=L"memory";check(saved.nextJob(app.world,app.s,{})==L"memory");
            saved.force.clear();saved.ready.insert(L"memories");
            check(saved.nextJob(app.world,app.s,{}).empty());
            for(auto dir:{one,two,shared}){
                auto file=Pictures::mural(dir,L"memory");
                check(filesystem::file_size(file)==filesystem::file_size(bundled));
                filesystem::remove(file);filesystem::remove(dir);
            }
            check(Pictures::motif(L"Memories")!=Pictures::motif(L"Memory"));
            check(Pictures::motif(L"  MeMory ")==Pictures::motif(L"Memory"));
            check(Pictures::motif(L"Fear")!=Pictures::motif(L"Fear of failure"));
            int approaching=app.world.id(L"World");
            auto priority=Pictures::priority(app.world,app.s,approaching,app.world.id(L"Signal"));
            check(priority.front()==approaching&&priority.size()<=7);
            filesystem::remove(prefs/L"display.txt");filesystem::remove(prefs);
            app.personal=temp;
            app.beginName();app.character(L'M');app.character(L'a');app.character(L'y');app.character(L'a');
            app.saveName(temp);
            check(app.world.title(app.s.focus)==L"Maya"&&app.world.observerTitle(0)==L"Maya");
            check(app.world.title(app.world.id(L"AI"))==L"The Intelligence");
            check(app.world.id(L"William")==app.s.focus&&analysis::observer(app.world,L"William")==0);
            check(S(analysis::catalog(app.world).Stringify().c_str()).find(L"Maya")==S::npos);
            app.world.explorer=L"You";check(app.readName(temp)&&app.world.explorer==L"Maya");
            app.beginName();app.character(L'J');app.key(VK_ESCAPE);check(app.menu==9&&app.world.explorer==L"Maya");app.key(VK_BACK);app.key(VK_RETURN);check(!app.menu);
            filesystem::remove(temp);app.personal.clear();app.world.explorer=L"You";
            World custom=app.world;
            app.draft=L"Test observer";app.topics={app.world.id(L"Signal")};
            check(app.createObserver(custom,0,temp));
            check(!app.createObserver(custom,0,temp));
            custom=app.world;app.loadObservers(custom,temp);filesystem::remove(temp);
            test.arrive(custom.id(L"World"));
            check(custom.obs.size()==11&&test.theme(custom,10)==custom.id(L"Signal"));
            test.setWeight(custom,2,0);check(test.theme(custom,10)!=custom.id(L"Signal"));
            check(app.world.obs.size()==10);
            auto source=sources::record(L"Linework | Pressure on Paper changes Shading.\nShading | Light and Graphite.\nTone | Light on Paper.",L"Atlas",L"Drawing");
            World expanded=app.world;
            winrt::Windows::Data::Json::JsonArray derived;
            int firstImported=sources::apply(expanded,source,&derived);
            {
                using namespace winrt::Windows::Data::Json;
                JsonObject portable;
                portable.SetNamedValue(L"anchor",JsonValue::CreateStringValue(L"Drawing"));
                portable.SetNamedValue(L"base",JsonValue::CreateStringValue(L"Atlas"));
                portable.SetNamedValue(L"explorerKey",JsonValue::CreateStringValue(L"You"));
                for(auto item:derived.GetArrayAt(0))item.GetObject().SetNamedValue(L"description",JsonValue::CreateStringValue(L"Shared"));
                portable.SetNamedValue(L"observations",derived.GetArrayAt(0));
                World restored=app.world;
                check(sources::apply(restored,portable)==firstImported);
                check(expanded.dimensions==restored.dimensions);
                for(int i=0;i<int(expanded.nodes.size());i++){
                    check(expanded.nodes[i].links==restored.nodes[i].links);
                    check(expanded.nodes[i].c==restored.nodes[i].c);
                }
            }
            check(expanded.count()==103&&expanded.obs.size()==13&&firstImported==40);
            auto linked=[&](int a,int b){
                auto& links=expanded.nodes[a].links;
                return find(links.begin(),links.end(),b)!=links.end();
            };
            check(linked(firstImported,firstImported+1)&&linked(firstImported+1,firstImported)&&linked(firstImported,firstImported+2));
            check(linked(firstImported,expanded.id(L"Paper"))&&linked(expanded.id(L"Paper"),firstImported));
            for(auto& n:expanded.nodes)check(n.c.size()==103);
            for(auto& o:expanded.obs)check(o.gain.size()==103);
            auto more=sources::record(L"Shadow | Shading and Time",L"Tone",L"Linework");
            sources::apply(expanded,more);
            check(linked(firstImported+3,firstImported+1)&&expanded.obs.back().gain[103]==1);
            {ofstream f(temp);f<<winrt::to_string(source.Stringify())<<'\n'<<winrt::to_string(more.Stringify())<<'\n';}
            custom=app.world;app.loadObservers(custom,temp);filesystem::remove(temp);
            check(custom.dimensions==expanded.dimensions&&custom.obs.back().gain==expanded.obs.back().gain);
            State probe;
            auto values=probe.live(custom,firstImported,0);
            check(values.size()==104&&values!=probe.live(custom,firstImported,1));
            check(values!=probe.live(custom,0,0));
            probe.time=.3f;check(values!=probe.live(custom,firstImported,0));probe.time=0;
            float angle=app.viewAngle(probe,2);probe.yaw+=.4f;
            check(fabsf(angle-app.viewAngle(probe,2))>1);probe.yaw-=.4f;
            auto picks=probe.prominent(values,11);
            check(picks.size()==9&&find(picks.begin(),picks.end(),11)!=picks.end());
            auto hidden=probe;hidden.weight[2]=0;
            check(hidden.live(custom,firstImported,0)[100]==0&&hidden.prominent(values,-1).size()==5);
            V sum;
            for(int k=0;k<custom.count();k++)sum=sum+World::basis(k,probe.page())*values[k];
            check((sum-custom.project(firstImported,0,probe.page(),probe.weight,0,{})).length()<.00001f);
            auto original=probe.point(custom,firstImported,10,0);
            app.pivot(probe,100,.4f);check((probe.point(custom,firstImported,10,0)-original).length()>.001f);
            app.pivot(probe,100,-.4f);check(probe.pivots.empty());
            app.key('K',false,true);check(app.cruising);
            auto was=app.s.yaw;app.key(VK_RIGHT,false,false,true);check(app.s.yaw>was);
            app.key('A',false,true);check(app.menu==8);app.key('A',false,true);check(!app.menu);
            app.key('P',false,true);check(app.menu==5);app.key(VK_ESCAPE);check(app.menu==5);app.key(VK_RETURN);check(!app.menu);
            app.key('W',false,true);check(app.s.eye.z==0);
            app.key('2',false,true);check(app.s.frame==1&&app.s.pivots.empty());
            app.key(VK_OEM_4,false,true);check(app.s.weight[1]<.8f&&app.s.pivots.empty());
            app.key(VK_PRIOR,false,false,true);check(app.zoomGoal>1&&!app.flight.active());
            app.reset();app.key(VK_F4);check(app.cruising);
            for(int k:app.keys)app.key(k);
            check(app.s.pivots.size()==16);
            app.key('R');check(app.s.pivots.empty());
            app.key('Z');check(app.bankStart==96);app.key('X');check(app.bankStart==0);
            app.pageCruise(104,false);check(app.bankStart==100&&app.nextBank(104)==104);
            app.reset();
            app.key('M');check(app.s.inside);app.key('Z');check(app.s.bank==4);
            app.key('X');check(app.s.bank==0);
            app.key('N');check(!app.detail);app.key('M');check(!app.s.inside);app.reset();
            app.key('W');check(app.s.eye.z>0);
            float yaw=app.s.yaw;app.key('L');check(app.s.yaw>yaw);
            app.key(VK_OEM_PERIOD);check(app.s.time>0&&!app.playing);
            app.key(VK_HOME);
            app.key(VK_RIGHT);
            int first=app.selected;
            check(first!=app.s.focus);
            app.key(VK_PRIOR);app.key(VK_UP);
            check(app.flight.goal==.4f&&app.flight.target==first);
            app.key(VK_DOWN);app.key(VK_ESCAPE);
            check(!app.flight.active());
            app.key(VK_RIGHT);
            for(int i=0;i<5;i++)app.key(VK_PRIOR,i!=0);
            for(int i=0;i<100;i++)app.advance(.016f);
            check(app.s.focus==first&&app.history.size()==1&&app.s.inside&&!app.detail);
            app.key('N',true);check(!app.detail);
            app.key('N');check(app.detail);
            check(Pictures::subject(app.world,app.world.id(L"You"))==L"human silhouette horizon");
            app.key(VK_NEXT);
            for(int i=0;i<4;i++)app.key(VK_DOWN,true);
            for(int i=0;i<100;i++)app.advance(.016f);
            check(!app.flight.active()&&app.history.size()==1&&app.s.focus==first&&app.zoomGoal<1);
            app.travel(first,1);check(app.zoomGoal==1);
            app.s.yaw=.81f;app.key(VK_BACK);check(app.history.empty()&&app.selected==first);
            app.key(VK_BACK,false,false,true);check(app.s.focus==first&&app.s.yaw==.81f);
            app.key(VK_BACK);
            app.key('O');app.key(VK_DOWN);app.key(VK_RETURN);
            check(app.s.view==1&&app.menu==0);
            app.key('P');app.key(VK_UP);app.key(VK_RETURN);
            check(app.s.compare&&app.s.second==1);
            app.key('B');app.key(VK_RETURN);app.key(VK_ESCAPE);
            check(app.marks.size()==1);app.marks.clear();
            app.key('1');
            for(int i=0;i<10;i++)app.key(VK_OEM_4);
            check(!app.s.weight[0]&&app.s.frame!=0);
            app.key('1');check(app.s.weight[0]==1);
            app.key('V');app.key(VK_RIGHT);check(app.selected==app.s.focus);
            app.key(VK_ESCAPE);app.reset();
            int root=app.s.focus,child=app.world.id(L"Drawing");
            app.flight.scroll(child,2);
            for(int i=0;i<70;i++)app.advance(.016f);
            check(app.flight.target==child&&app.s.focus==root&&app.flight.depth==.4f);
            app.flight.scroll(root,-2);
            for(int i=0;i<70;i++)app.advance(.016f);
            check(!app.flight.active()&&app.history.empty());
            app.flight.scroll(child,2);app.flight.scroll(root,3);
            for(int i=0;i<100;i++)app.advance(.016f);
            check(app.s.focus==child&&app.history.size()==1&&!app.flight.active());
            app.previous();check(app.s.focus==root);
            app.enter(app.world.id(L"Drawing"));app.enter(app.world.id(L"AI"));app.previous();
            check(app.s.focus==app.world.id(L"Drawing"));app.previous();
            check(app.s.focus==app.world.id(L"You"));
            return 0;
        }
        bool askName=false;
        PWSTR local=nullptr;
        if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))){
            auto dir=filesystem::path(local)/L"JourneyInPerspectives";
            CoTaskMemFree(local);error_code ec;filesystem::create_directories(dir,ec);
            if(!testing&&!render)app.pictures.load(dir,filesystem::path(path).parent_path(),app.detail);
            askName=!app.readName(dir/L"explorer.txt");
            if(edition){
                dir=dir/L"PerspectiveSources"/L"Imports"/editionId;
                check(filesystem::is_regular_file(dir/L"observers.jsonl"));
                app.pictures.edition=dir;
                askName=false;
            }
            app.personal=dir/L"observers.jsonl";
            if(!render||verifyBook){
                app.loadObservers(app.world,app.personal,edition);
                if(edition)app.activeCollection.clear();
                if(!testing){
                    ifstream selection(dir/L"selected-collection.txt",ios::binary);
                    string name;
                    if(getline(selection,name)&&name.size()<512){
                        S picked=winrt::to_hstring(name).c_str();
                        if(!app.collections.contains(picked)&&app.emptyCollection(picked)){
                            app.activeCollection=picked;app.latest={-1,-1,-1};
                        }
                        for(auto& [owner,entry]:app.collections)
                            if(winrt::to_string(owner)==name){app.activeCollection=owner;app.latest=entry;break;}
                    }
                }
                app.file=dir/L"views.txt";app.bookmarks(false);
            }
        }
        if(validatePack){
            check(!app.personal.empty());
            auto folder=app.personal.parent_path()/L"Journeys";
            if(filesystem::exists(folder))for(auto& entry:filesystem::directory_iterator(folder)){
                Journeys reader;Moment m;
                reader.open(entry.path(),app.world);reader.advance(reader.duration,m);
                check(reader.ended());
            }
            return 0;
        }
        if(tours){
            check(!app.personal.empty());
            composeTours(app.world,app.personal.parent_path(),S(args)==L"--check-tours");
            if(S(args)==L"--compose-tours")return 0;
        }
        WNDCLASS wc{};wc.style=CS_DBLCLKS;wc.hInstance=instance;wc.lpfnWndProc=windowProc;
        wc.hIcon=LoadIcon(instance,MAKEINTRESOURCE(101));
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.lpszClassName=L"JourneyInPerspectives";
        check(RegisterClass(&wc)!=0);
        RECT area;SystemParametersInfo(SPI_GETWORKAREA,0,&area,0);
        int w=min(1560L,area.right-area.left),h=min(980L,area.bottom-area.top);
        if(render){w=980;h=720;}
        app.hwnd=CreateWindow(wc.lpszClassName,L"Journey in Perspectives   |   V for shortcuts",WS_OVERLAPPEDWINDOW,
            (area.left+area.right-w)/2,(area.top+area.bottom-h)/2,w,h,nullptr,nullptr,instance,nullptr);
        check(app.hwnd!=nullptr);
        app.init(app.hwnd);
        app.art.load(app.device.Get(),filesystem::path(path).parent_path()/L"art",app.world);
        if(!app.personal.empty())app.art.loadPhoto(app.device.Get(),app.personal.parent_path()/L"original.jpg");
        if(tours){
            app.verifyPixels=true;app.blendChanges=false;
            app.journeys.list(app.personal.parent_path()/L"Journeys",app.world);
            for(auto& file:app.journeys.files){
                if(file.stem().wstring().find(L" - ")==S::npos)continue;
                app.journeys.open(file,app.world);
                Moment m;
                while(!app.journeys.ended()){
                    app.journeys.advance(3200,m);
                    app.showMoment(m);app.draw();
                }
                app.journeys.in.close();
            }
            return 0;
        }
        if(verifyBook){
            app.blendChanges=false;
            check(app.latest.point>=0);
            check(!app.collections.empty());
            for(auto& [owner,entry]:app.collections){
                testGeneratedTours(app.world,owner);
                app.openReading(entry);
                check(app.s.focus==entry.point&&app.s.view==entry.view&&app.s.attention==entry.dimension);
            }
            app.home();
            app.verifyPixels=true;
            app.testJourneys(app.latest.point);
            app.openConnections();
            for(int category=0;category<3;category++){
                app.kind=category;app.index=0;
                app.draw();
                if(!app.pairs[category].empty()){
                    app.key(VK_DOWN);app.key(VK_RIGHT);app.draw();app.key(VK_RETURN);
                    check(app.menu==0);app.draw();app.openConnections();
                }
            }
            app.key(VK_ESCAPE);app.reset();
            app.verifyPixels=true;
            app.key(VK_F7);
            check(app.s.focus==app.latest.point&&app.s.view==app.latest.view&&app.cruising);
            app.draw();
            app.key(VK_F9);check(app.menu==8);app.draw();
            app.key(VK_END);app.draw();app.key(VK_RETURN);
            check(app.lastAxis==app.world.count()-1&&app.nextBank(app.world.count())==app.world.count());
            app.key(VK_F8);check(app.menu==7);
            for(auto& r:app.world.readings){
                check(!r.body.empty());app.draw();app.key(VK_RIGHT);
            }
            app.key(VK_F8);check(!app.menu);
            if(!app.world.terms.empty()){
                app.key(VK_F7);
                auto nearby=app.s.neighbors(app.world);
                if(!nearby.empty()&&app.world.terms.contains(nearby.front())){
                    app.key(VK_RIGHT);check(app.selected==nearby.front());
                    app.key(VK_RETURN);app.draw();
                    app.key(VK_F8);check(app.world.readings[app.reading].point==app.s.focus);app.draw();
                    app.key(VK_ESCAPE);app.key(VK_BACK);
                    app.key(VK_F7);app.key('1');app.draw();
                }
            }
            for(auto& [name,source]:app.world.aiViews){
                app.s.view=analysis::observer(app.world,name);
                app.draw();
            }
            for(auto& [name,source]:app.world.aiAxes){
                app.enter(app.world.id(name));
                app.draw();
            }
            return 0;
        }
        if(render){
            app.renderTests();
            ifstream example(filesystem::path(path).parent_path()/L"sketch.txt");
            string text((istreambuf_iterator<char>(example)),{});
            int id=sources::apply(app.world,sources::record(winrt::to_hstring(text).c_str(),L"William",L"Drawing"));
            check(app.world.count()==104&&app.world.obs.size()==14);
            app.testBackground(id);app.testJourneys(id);
            app.clean=app.artOnly=false;app.bankStart=100;
            for(int i=0;i<4;++i){
                app.s.arrive(id+i);app.selected=id+i;app.s.view=10+i;
                app.draw();app.key('1'+i);app.draw();
            }
            return 0;
        }
        app.home();ShowWindow(app.hwnd,SW_SHOW);app.fullscreen();
        if(edition){
            SetWindowText(app.hwnd,L"Journey in Perspectives   |   Imported library");
            if(app.latest.point<0&&app.world.nodes.size()>size_t(app.world.originalCount))app.enter(app.world.originalCount);
            if(filesystem::exists(app.personal.parent_path()/L"Journeys"))app.browse();
        }
        if(S(args)==L"--sketch")app.key(VK_F2);
        if(S(args)==L"--library")app.key(VK_F6);
        if(S(args)==L"--latest"||S(args)==L"--latest --play"){
            app.openReading(app.latest);
            app.playing=S(args)==L"--latest --play"&&app.latest.point>=0;
        }
        if(S(args)==L"--connections"){app.openReading(app.latest);app.openConnections();}
        if(askName)app.beginName();
        app.draw();SetTimer(app.hwnd,1,16,nullptr);
        if(launch.empty()||launch==L"--pin"){
            auto folder=filesystem::path(path).parent_path();
            auto helper=folder/L"JourneySupport.exe";
            error_code ec;
            if(filesystem::is_regular_file(helper,ec)){
                S params=L"--updates "+to_wstring(UINT_PTR(app.hwnd))+L" "+to_wstring(GetCurrentProcessId());
                ShellExecute(app.hwnd,L"open",helper.c_str(),params.c_str(),folder.c_str(),SW_SHOWNORMAL);
            }
        }
        if(launch==L"--pin")requestPin(app.hwnd);
        if(!askName&&S(args)==L"--journeys")app.browse();
        MSG msg{};
        while(GetMessage(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessage(&msg);}
        return int(msg.wParam);
    }catch(const CheckFailure& error){
        if(testing)return int(error.line);
        Panels::notify(nullptr,L"Check universe.json and Direct3D availability.",L"Journey could not start",MB_ICONERROR);
        return 1;
    }catch(...){
        if(!testing)Panels::notify(nullptr,L"Check universe.json and Direct3D availability.",L"Journey could not start",MB_ICONERROR);
        return 1;
    }
}
