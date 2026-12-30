#pragma once
#include <future>
#include <atomic>

// User preferences are independent of collections and recorded camera states.
struct Pictures {
    filesystem::path root,bin;
    bool enabled=false;
    UINT transparency=10;
    using Texture=ComPtr<ID3D11ShaderResourceView>;
    atomic_bool cancel=false;
    future<Texture> pending;
    S target,requested;
    ULONGLONG since=0;
    bool attempted=false;
    ~Pictures(){cancel=true;}

    void load(filesystem::path dir,filesystem::path program,bool& showCard){
        root=dir;bin=program;
        bool on,show;UINT value;
        if((ifstream(root/L"display.txt")>>show>>on>>value)&&value<=100){
            showCard=show;enabled=on;transparency=value;
        }
    }
    void save(bool showCard){
        if(!root.empty())ofstream(root/L"display.txt")<<showCard<<' '<<enabled<<' '<<transparency<<'\n';
    }
    static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(msg==WM_INITDIALOG){
            auto& p=*reinterpret_cast<Pictures*>(l);
            SetWindowLongPtr(h,DWLP_USER,l);
            CheckDlgButton(h,1101,p.enabled?BST_CHECKED:BST_UNCHECKED);
            SetDlgItemInt(h,1102,p.transparency,FALSE);return TRUE;
        }
        if(msg!=WM_COMMAND)return FALSE;
        if(LOWORD(w)==IDOK){
            BOOL valid;
            UINT n=GetDlgItemInt(h,1102,&valid,FALSE);
            if(!valid||n>100){MessageBeep(MB_ICONWARNING);SetFocus(GetDlgItem(h,1102));return TRUE;}
            auto& p=*reinterpret_cast<Pictures*>(GetWindowLongPtr(h,DWLP_USER));
            p.enabled=IsDlgButtonChecked(h,1101)==BST_CHECKED;
            p.transparency=n;p.target.clear();p.cancel=true;
        }else if(LOWORD(w)!=IDCANCEL)return FALSE;
        EndDialog(h,LOWORD(w));return TRUE;
    }
    static S subject(const World& world,int id){
        if(world.nodes[id].name==L"You")return L"human silhouette horizon";
        if(world.nodes[id].name==L"AI")return L"neural network lights";
        int k=world.dimension(id);
        S label=k>=0?world.dimensions[k]:world.title(id);
        return label.size()<=64?label:L"";
    }
    static uint64_t labelHash(const S& label){
        uint64_t hash=14695981039346656037ull;
        for(auto c:label)hash=(hash^c)*1099511628211ull;
        return hash;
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
            S args=L"\""+supportProgram(dir).wstring()+L"\" \""+(dir/L"node_pictures.py").wstring()+L"\" \""+path.wstring()+L"\"";
            STARTUPINFO si{sizeof(si)};PROCESS_INFORMATION pi{};
            bool success=false;
            if(!stop&&CreateProcess(nullptr,args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,dir.c_str(),&si,&pi)){
                CloseHandle(pi.hThread);
                ULONGLONG deadline=GetTickCount64()+18000;
                while(WaitForSingleObject(pi.hProcess,60)==WAIT_TIMEOUT){
                    if(stop||GetTickCount64()>deadline){TerminateProcess(pi.hProcess,1);break;}
                }
                DWORD code=1;
                success=GetExitCodeProcess(pi.hProcess,&code)&&code==0;
                CloseHandle(pi.hProcess);
            }
            filesystem::remove(path);
            if(!success)return {};
            for(auto ext:{L".json",L".jpg"}){
                auto dest=cached;dest.replace_extension(ext);
                filesystem::rename(path.replace_extension(ext),dest);
            }
        }
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct Cleanup {~Cleanup(){winrt::uninit_apartment();}} cleanup;
        try{return Art::decode(gpu.Get(),cached,1024);}
        catch(...){filesystem::remove(cached);return {};}
    }
    bool update(Art& art,const World& world,const State& state,ComPtr<ID3D11Device> gpu,float dt){
        auto now=GetTickCount64();
        S label=enabled&&transparency<100&&state.inside?subject(world,state.focus):L"";
        bool redraw=false;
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
        if(!pending.valid()&&!attempted&&now-since>=600){
            attempted=true;requested=label;cancel=false;
            try{pending=async(launch::async,retrieve,label,root/L"NodePictures",bin,gpu,cref(cancel));}
            catch(...){}
        }
        return redraw;
    }
};
