#pragma once
#include <future>
#include <atomic>

// User preferences are independent of collections and recorded camera states.
struct Pictures {
    filesystem::path root,bin;
    bool enabled=false,paint=false;
    int limit=12,used=0;
    S status=L"Ready";
    set<S> failed;
    future<int> generating;
    S job,loading;
    ULONGLONG nextPlan=0;
    int lastTarget=-1;
    bool blocked=false;
    UINT transparency=10;
    using Texture=ComPtr<ID3D11ShaderResourceView>;
    atomic_bool cancel=false;
    future<Texture> pending;
    future<Texture> decoding;
    S target,requested;
    ULONGLONG since=0;
    bool attempted=false;
    ~Pictures(){cancel=true;if(generating.valid())generating.wait();}

    void load(filesystem::path dir,filesystem::path program,bool& showCard){
        root=dir;bin=program;
        bool on,show;UINT value;
        ifstream prefs(root/L"display.txt");
        if((prefs>>show>>on>>value)&&value<=100){
            showCard=show;enabled=on;transparency=value;
            int cap;
            if((prefs>>on>>cap)&&cap>0&&cap<=500){paint=on;limit=cap;}
        }
    }
    void save(bool showCard){
        if(!root.empty())ofstream(root/L"display.txt")<<showCard<<' '<<enabled<<' '<<transparency<<' '<<paint<<' '<<limit<<'\n';
    }
    static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(auto themed=Panels::theme(h,msg,w))return themed;
        if(msg==WM_INITDIALOG){
            auto& p=*reinterpret_cast<Pictures*>(l);
            SetWindowLongPtr(h,DWLP_USER,l);
            CheckDlgButton(h,1101,p.enabled?BST_CHECKED:BST_UNCHECKED);
            CheckDlgButton(h,1103,p.paint?BST_CHECKED:BST_UNCHECKED);
            SetDlgItemInt(h,1104,p.limit,FALSE);
            S text=to_wstring(p.used)+L" requests this session. "+p.status;
            SetDlgItemText(h,1105,text.c_str());
            SetDlgItemInt(h,1102,p.transparency,FALSE);return TRUE;
        }
        if(msg!=WM_COMMAND)return FALSE;
        if(LOWORD(w)==1101||LOWORD(w)==1103){
            if(IsDlgButtonChecked(h,LOWORD(w))==BST_CHECKED)
                CheckDlgButton(h,LOWORD(w)==1101?1103:1101,BST_UNCHECKED);
            return TRUE;
        }
        if(LOWORD(w)==IDOK){
            BOOL valid;
            UINT n=GetDlgItemInt(h,1102,&valid,FALSE);
            if(!valid||n>100){MessageBeep(MB_ICONWARNING);SetFocus(GetDlgItem(h,1102));return TRUE;}
            auto& p=*reinterpret_cast<Pictures*>(GetWindowLongPtr(h,DWLP_USER));
            UINT cap=GetDlgItemInt(h,1104,&valid,FALSE);
            if(!valid||cap<1||cap>500){MessageBeep(MB_ICONWARNING);SetFocus(GetDlgItem(h,1104));return TRUE;}
            p.paint=IsDlgButtonChecked(h,1103)==BST_CHECKED;
            p.limit=int(cap);p.blocked=false;p.failed.clear();p.nextPlan=0;
            p.enabled=IsDlgButtonChecked(h,1101)==BST_CHECKED;
            p.transparency=n;p.target.clear();if(p.pending.valid()||!p.paint||n==100)p.cancel=true;
        }else if(LOWORD(w)!=IDCANCEL)return FALSE;
        EndDialog(h,LOWORD(w));return TRUE;
    }
    static S subject(const World& world,int id){
        if(world.nodes[id].name==L"You")return L"human silhouette horizon";
        if(world.nodes[id].name==L"AI")return L"neural network lights";
        int k=world.dimension(id);
        S label=k>=0?world.dimensions[k]:world.title(id);
        return label.size()<=128?label:L"";
    }
    static uint64_t labelHash(const S& label){
        uint64_t hash=14695981039346656037ull;
        for(auto c:label)hash=(hash^c)*1099511628211ull;
        return hash;
    }
    static int run(const filesystem::path& path,const filesystem::path& dir,const atomic_bool& stop,int timeout){
        S args=L"\""+supportProgram(dir).wstring()+L"\" \""+(dir/L"node_pictures.py").wstring()+L"\" \""+path.wstring()+L"\"";
        STARTUPINFO si{sizeof(si)};PROCESS_INFORMATION pi{};
        int result=4;
        if(!stop&&CreateProcess(nullptr,args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,dir.c_str(),&si,&pi)){
            CloseHandle(pi.hThread);
            ULONGLONG deadline=GetTickCount64()+timeout;
            while(WaitForSingleObject(pi.hProcess,60)==WAIT_TIMEOUT){
                if(stop||GetTickCount64()>deadline){TerminateProcess(pi.hProcess,1);break;}
            }
            DWORD code=1;
            if(GetExitCodeProcess(pi.hProcess,&code))result=int(code);
            CloseHandle(pi.hProcess);
        }
        return result;
    }
    static Texture retrieve(const S& label,filesystem::path folder,filesystem::path dir,
                            ComPtr<ID3D11Device> gpu,const atomic_bool& stop){
        filesystem::create_directories(folder);
        auto hash=labelHash(label);
        auto path=folder/(L"room-"+to_wstring(hash)+L"-"+to_wstring(GetCurrentProcessId())+L".txt");
        auto cached=folder/(L"room-"+to_wstring(hash)+L".jpg");
        if(!filesystem::exists(cached)){
            ofstream out(path,ios::binary);out<<winrt::to_string(label);out.close();
            if(!out)return {};
            bool success=run(path,dir,stop,18000)==0;
            filesystem::remove(path);
            if(!success)return {};
            for(auto ext:{L".json",L".jpg"}){
                auto dest=cached;dest.replace_extension(ext);
                filesystem::rename(path.replace_extension(ext),dest);
            }
        }
        return decode(gpu,cached);
    }
    static Texture decode(ComPtr<ID3D11Device> gpu,filesystem::path cached){
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct Cleanup {~Cleanup(){winrt::uninit_apartment();}} cleanup;
        try{return Art::decode(gpu.Get(),cached,2048);}
        catch(...){filesystem::remove(cached);return {};}
    }
    #include "painting_queue.inl"
    bool update(Art& art,const World& world,const State& state,ComPtr<ID3D11Device> gpu,float dt,int approaching,int selected){
        bool changed=updatePaintings(art,world,state,gpu,dt,approaching,selected);
        auto now=GetTickCount64();
        S label=enabled&&transparency<100&&state.inside?subject(world,state.focus):L"";
        bool redraw=changed;
        if(label!=target||(label.empty()&&art.picture)){
            if(pending.valid())cancel=true;
            target=label;since=now;attempted=false;
            art.picture.Reset();art.opacity=0;redraw=true;
        }
        if(pending.valid()&&pending.wait_for(chrono::milliseconds(0))==future_status::ready){
            try{
                auto result=pending.get();
                if(requested==target&&!cancel)art.picture=result;
            }catch(...){/* Offline or malformed preview. Keep the normal artwork. */}
        }
        if(label.empty())return redraw;
        if(art.picture){
            art.pictureNode=state.focus;
            float old=art.opacity;
            art.opacity=min(1.f-transparency*.01f,old+dt);
            return redraw||old!=art.opacity;
        }
        if(!pending.valid()&&!generating.valid()&&!attempted&&now-since>=600){
            attempted=true;requested=label;cancel=false;
            try{pending=async(launch::async,retrieve,label,root/L"NodePictures",bin,gpu,cref(cancel));}
            catch(...){}
        }
        return redraw;
    }
};
