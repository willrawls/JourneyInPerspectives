#pragma once
#include <iomanip>

struct Visit {
    State state;
    int selected=0,bank=0,axis=-1;
    bool cruise=false,detail=true,clean=false,artOnly=false;
};
struct Moment {
    Visit v;
    Passage flight;
    float clock=0,arrival=1;
    bool drift=true,generated=true,sketch=true,trails=true;
    // Use the same field order for reading and writing.
    template<class F> void fields(F f){
        State& s=v.state;
        f(s.focus,s.view,s.second,s.frame,s.compare,s.inside,s.sourceOnly,s.bank,
          s.time,s.yaw,s.pitch,s.zoom,s.attention,s.eye.x,s.eye.y,s.eye.z,
          v.selected,v.bank,v.axis,v.cruise,v.detail,v.clean,v.artOnly,
          flight.target,flight.depth,flight.goal,clock,arrival,drift,generated,sketch,trails);
        for(auto& w:s.weight)f(w);
    }
    void save(ostream& out,unsigned long long ms){
        out<<ms;
        fields([&](auto... a){((out<<' '<<a),...);});
        out<<' '<<v.state.pivots.size();
        for(auto [k,a]:v.state.pivots)out<<' '<<k<<' '<<a;
        out<<'\n';
    }
    void read(istream& in,int nodes,int views,int axisCount){
        fields([&](auto&... a){(in>>...>>a);});
        auto& s=v.state;
        auto valid=[](int i,int n){return i>=0&&i<n;};
        auto axis=[&](int i){return i==-1||valid(i,axisCount);};
        check(in&&valid(s.focus,nodes)&&valid(v.selected,nodes)&&valid(s.view,views)&&valid(s.second,views)
              &&valid(s.frame,4)&&valid(s.bank,5)&&valid(v.bank,axisCount)&&axis(s.attention)&&axis(v.axis)
              &&(flight.target==-1||valid(flight.target,nodes))&&flight.depth>=0&&flight.depth<=1
              &&flight.goal>=0&&flight.goal<=1&&s.zoom>0&&s.zoom<=8&&s.time>=0&&s.time<=1
              &&abs(s.yaw)<1e7f&&abs(s.pitch)<10&&s.eye.length()<1e7f&&clock>=0&&clock<1e9f);
        for(float w:s.weight)check(w>=0&&w<=1);
        int count;check((in>>count)&&count>=0&&count<=axisCount);
        s.pivots.clear();
        for(int i=0;i<count;i++){
            int k;float a;check((in>>k>>a)&&valid(k,axisCount)&&abs(a)<1e7f);
            s.pivots[k]=a;
        }
    }
};

struct Journeys {
    using Path=filesystem::path;
    Path path;
    ofstream out;
    ifstream in;
    bool recording()const{return out.is_open();}
    bool replaying()const{return in.is_open();}
    bool paused=false;
    int previousFocus=-1,currentFocus=-1;
    int nodes=0,views=0,axisCount=0;
    ULONGLONG start=0,stamp=0,duration=0,nextAt=0;
    Moment next;
    // Appended books keep earlier IDs. Reject reordered libraries instead of
    // silently sending a recording to a different set of points.
    uint64_t identity(const World& w)const{
        check(nodes>0&&nodes<=int(w.nodes.size())&&views>0&&views<=int(w.obs.size())&&axisCount>=100&&axisCount<=w.count());
        uint64_t hash=14695981039346656037ull;
        auto add=[&](const S& name){
            for(auto c:name)hash=(hash^c)*1099511628211ull;
            hash*=1099511628211ull;
        };
        for(int i=0;i<nodes;i++)add(w.nodes[i].name);
        for(int i=0;i<views;i++)add(w.obs[i].name);
        for(int i=0;i<axisCount;i++)add(w.dimensions[i]);
        return hash;
    }
    void begin(const Path& dir,Moment m){
        filesystem::create_directories(dir);
        SYSTEMTIME t;GetLocalTime(&t);
        wchar_t name[80];
        swprintf_s(name,L"%04u-%02u-%02u   %02u-%02u-%02u-%03u",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
        path=dir/(S(name)+L".part");
        check(!filesystem::exists(path));
        out.open(path,ios::binary);out<<string(160,' ')<<'\n'<<setprecision(9);
        start=GetTickCount64();stamp=0;
        m.save(out,0);check(bool(out));
    }
    void capture(Moment m,bool force=false){
        auto ms=GetTickCount64()-start;
        if(!force&&ms-stamp<30)return;
        stamp=ms;m.save(out,stamp);check(bool(out));
    }
    void finish(const World& w,Moment m,ULONGLONG scriptedDuration=0){
        if(scriptedDuration)stamp=scriptedDuration;
        else capture(m,true);
        nodes=int(w.nodes.size());views=int(w.obs.size());axisCount=w.count();
        out.seekp(0);
        out<<"JIP1 "<<nodes<<' '<<views<<' '<<axisCount<<' '<<identity(w)<<' '<<stamp<<' '<<m.v.state.focus;
        out.close();check(bool(out));
        auto finalPath=path;finalPath.replace_extension(L".jip");
        filesystem::rename(path,finalPath);path=finalPath;
    }
    void open(const Path& file,const World& w){
        in.open(file,ios::binary);
        string tag;uint64_t id;int last;
        check((in>>tag>>nodes>>views>>axisCount>>id>>duration>>last>>nextAt)&&tag=="JIP1"&&id==identity(w)&&nextAt==0&&duration<~0ull);
        next.read(in,nodes,views,axisCount);
        stamp=0;paused=false;previousFocus=currentFocus=-1;
    }
    bool advance(ULONGLONG ms,Moment& current){
        return advance(ms,current,[](ULONGLONG,const Moment&){});
    }
    template<class Visitor>
    bool advance(ULONGLONG ms,Moment& current,Visitor visit){
        stamp=min(duration,stamp+ms);
        bool changed=false;
        while(nextAt<=stamp){
            if(next.v.state.focus!=currentFocus){
                previousFocus=currentFocus;currentFocus=next.v.state.focus;
            }
            visit(nextAt,next);
            current=next;changed=true;
            in>>ws;
            if(in.eof()){
                check(nextAt==duration);
                nextAt=~0ull;paused=true;break;
            }
            auto prior=nextAt;
            check((in>>nextAt)&&nextAt>=prior&&nextAt<=duration);
            next.read(in,nodes,views,axisCount);
        }
        return changed;
    }
    bool ended()const{return nextAt==~0ull;}
    static S timeLabel(ULONGLONG ms){
        return to_wstring(ms/60000)+L":"+(ms/1000%60<10?L"0":L"")+to_wstring(ms/1000%60);
    }
    S collection;
    bool earlier=false,canGenerate=true;
    int requested=0,minutes=3,removeIndex=-1;
    vector<Path> files;
    vector<S> descriptions;
    void list(const Path& dir,const World& w){
        files.clear();descriptions.clear();
        if(!filesystem::exists(dir))return;
        for(auto& e:filesystem::directory_iterator(dir))
            if(e.is_regular_file()&&e.path().extension()==L".jip")files.push_back(e.path());
        sort(files.rbegin(),files.rend(),[](const Path& a,const Path& b){
            return filesystem::last_write_time(a)<filesystem::last_write_time(b);
        });
        for(auto& file:files){
            ifstream f(file);string tag;int n,v,a,last;uint64_t id,ms;
            S title=file.stem().wstring();
            if((f>>tag>>n>>v>>a>>id>>ms>>last)&&tag=="JIP1"&&last>=0&&last<int(w.nodes.size()))
                title+=L"       "+timeLabel(ms)+L"       "+w.title(last);
            descriptions.push_back(title);
        }
    }
    static INT_PTR CALLBACK quantity(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        if(auto themed=Panels::theme(h,msg,wp))return themed;
        if(msg==WM_INITDIALOG){
            SetWindowLongPtr(h,DWLP_USER,lp);
            SetDlgItemInt(h,1105,3,FALSE);
            SetDlgItemInt(h,1104,4,FALSE);
            SendDlgItemMessage(h,1104,EM_SETSEL,0,-1);
            return TRUE;
        }
        if(msg!=WM_COMMAND)return FALSE;
        if(LOWORD(wp)==IDCANCEL){EndDialog(h,0);return TRUE;}
        if(LOWORD(wp)!=IDOK)return FALSE;
        BOOL valid=FALSE;
        auto n=GetDlgItemInt(h,1104,&valid,FALSE);
        if(!valid||n<1||n>32){
            Panels::notify(h,L"Enter a number from 1 to 32.",L"Journey count",MB_ICONINFORMATION);
            SetFocus(GetDlgItem(h,1104));return TRUE;
        }
        auto length=GetDlgItemInt(h,1105,&valid,FALSE);
        if(!valid||length<1||length>30){
            Panels::notify(h,L"Enter a whole number from 1 to 30.",L"Minutes per journey",MB_ICONINFORMATION);
            SetFocus(GetDlgItem(h,1105));return TRUE;
        }
        auto data=reinterpret_cast<Journeys*>(GetWindowLongPtr(h,DWLP_USER));
        if(data)data->minutes=int(length);
        EndDialog(h,n);
        return TRUE;
    }
    static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        if(auto themed=Panels::theme(h,msg,wp))return themed;
        if(msg==WM_INITDIALOG){
            auto& data=*reinterpret_cast<Journeys*>(lp);
            SetWindowLongPtr(h,DWLP_USER,lp);
            data.requested=0;data.removeIndex=-1;
            auto& items=data.descriptions;
            S title=L"Journeys";
            if(!data.collection.empty())title+=L"   /   "+(data.earlier?S(L"Earlier journeys"):data.collection);
            title+=L"   ("+to_wstring(items.size())+L")";
            SetWindowText(h,title.c_str());
            if(data.collection.empty())ShowWindow(GetDlgItem(h,1007),SW_HIDE);
            SetDlgItemText(h,1007,data.earlier?L"Back to collection":L"Earlier journeys");
            EnableWindow(GetDlgItem(h,1003),!data.earlier);
            EnableWindow(GetDlgItem(h,1005),!data.earlier&&data.canGenerate);
            EnableWindow(GetDlgItem(h,1006),!items.empty());
            SendDlgItemMessage(h,1001,LB_SETHORIZONTALEXTENT,1500,0);
            for(auto& row:items)SendDlgItemMessage(h,1001,LB_ADDSTRING,0,LPARAM(row.c_str()));
            if(items.empty()){
                SetDlgItemText(h,1002,data.earlier?L"No earlier journeys.":data.canGenerate?L"No journeys yet. Record or generate a journey.":L"Apply a reading to generate journeys for this collection.");
                EnableWindow(GetDlgItem(h,IDOK),FALSE);
                EnableWindow(GetDlgItem(h,1004),FALSE);
            }else SendDlgItemMessage(h,1001,LB_SETCURSEL,0,0);
            return TRUE;
        }
        if(msg==WM_VKEYTOITEM&&LOWORD(wp)==VK_DELETE){
            SendMessage(h,WM_COMMAND,1006,0);
            return TRUE;
        }
        if(msg!=WM_COMMAND)return FALSE;
        auto& data=*reinterpret_cast<Journeys*>(GetWindowLongPtr(h,DWLP_USER));
        if(LOWORD(wp)==1007){data.earlier=!data.earlier;EndDialog(h,0);return TRUE;}
        if(LOWORD(wp)==1005){
            auto count=DialogBoxParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(104),h,quantity,LPARAM(&data));
            if(count>0){data.requested=int(count);EndDialog(h,0);}
            return TRUE;
        }
        if(LOWORD(wp)==1006){
            int i=int(SendDlgItemMessage(h,1001,LB_GETCURSEL,0,0));
            if(i<0||i>=int(data.files.size()))return TRUE;
            S confirm=L"Move this recording to the Recycle Bin?\n\n"+data.files[i].stem().wstring();
            if(Panels::notify(h,confirm.c_str(),L"Delete journey",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES){
                data.removeIndex=i;EndDialog(h,0);
            }
            return TRUE;
        }
        if(LOWORD(wp)==IDCANCEL||LOWORD(wp)==1003){EndDialog(h,LOWORD(wp)==1003?-2:0);return TRUE;}
        if(LOWORD(wp)==1004||LOWORD(wp)==IDOK||(LOWORD(wp)==1001&&HIWORD(wp)==LBN_DBLCLK)){
            auto index=SendDlgItemMessage(h,1001,LB_GETCURSEL,0,0);
            // Positive results replay. -1 is a dialog failure and -2 starts recording.
            if(index!=LB_ERR)EndDialog(h,LOWORD(wp)==1004?-3-index:index+1);
            return TRUE;
        }
        return FALSE;
    }
};
