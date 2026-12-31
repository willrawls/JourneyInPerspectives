// Exact label index. Match case and spacing variants, never synonyms or plurals.
// Keep the UTF-16 filename mapping in sync with sharing.painting_name.
static S motif(S name){
    for(auto& c:name)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
    wistringstream input(name);S term,key;
    while(input>>term){if(!key.empty())key+=L" ";key+=term;}
    return key;
}

static vector<int> priority(const World& w,const State& s,int approaching,int selected){
    vector<int> ids;
    auto add=[&](int id){
        if(id>=0&&id<int(w.nodes.size())&&find(ids.begin(),ids.end(),id)==ids.end())ids.push_back(id);
    };
    add(approaching);
    if(s.inside)add(s.focus);
    if(selected!=s.focus)add(selected);
    auto weights=s.live(w,s.focus,s.view);
    auto peers=s.neighbors(w);
    vector<pair<float,int>> candidates;
    for(int i:peers){
        int d=w.dimension(i);
        float score=d>=0?fabsf(weights[d]):0;
        if(w.terms.contains(i))for(auto [k,a]:w.terms.at(i).affinity)score=max(score,a*fabsf(weights[k]));
        candidates.emplace_back(score,i);
    }
    S owner;
    if(w.terms.contains(s.focus))owner=w.terms.at(s.focus).source;
    else if(w.dimension(s.focus)>=0)owner=w.aiAxes.at(w.nodes[s.focus].name).first;
    else if(s.attention>=100&&s.attention<w.count()&&w.aiAxes.contains(w.dimensions[s.attention]))
        owner=w.aiAxes.at(w.dimensions[s.attention]).first;
    for(auto& [name,axis]:w.aiAxes){
        auto& [book,d]=axis;
        if(book==owner&&fabsf(weights[d])>.001f)candidates.emplace_back(fabsf(weights[d]),w.id(name));
    }
    stable_sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.first>b.first;});
    for(auto [score,id]:candidates){
        if(ids.size()>=7)break;
        add(id);
    }
    return ids;
}

static filesystem::path mural(const filesystem::path& folder,const S& label){
    return folder/(L"paint-"+to_wstring(labelHash(label))+L".jpg");
}
// Collection files are independent copies. The shared directory is only an
// index of reusable originals. Never expose a half-written file to another window.
static void copyPainting(const filesystem::path& source,const filesystem::path& dest,bool replace=false){
    if(!replace&&filesystem::exists(dest))return;
    auto temp=dest;temp+=L"."+to_wstring(GetCurrentProcessId())+L"."+to_wstring(GetCurrentThreadId())+L".part";
    filesystem::copy_file(source,temp,filesystem::copy_options::overwrite_existing);
    if(!MoveFileExW(temp.c_str(),dest.c_str(),replace?MOVEFILE_REPLACE_EXISTING:0)){
        filesystem::remove(temp);
        check(!replace&&filesystem::is_regular_file(dest));
    }
}

static set<S> scan(filesystem::path folder,filesystem::path shared,filesystem::path bundled,map<S,S> labels){
    set<S> result;
    filesystem::create_directories(folder);
    filesystem::create_directories(shared);
    for(auto& [key,name]:labels){
        auto local=mural(folder,key),original=mural(shared,key);
        if(!filesystem::exists(local)){
            if(filesystem::is_regular_file(original))copyPainting(original,local);
            else if(key==L"memory"&&filesystem::is_regular_file(bundled))copyPainting(bundled,local);
        }
        if(filesystem::is_regular_file(local)){
            copyPainting(local,original);
            result.insert(key);
        }
    }
    return result;
}

void configure(const World& w,const S& owner,Art& art){
    if(root.empty())return;
    int count=w.count()+int(w.nodes.size());
    if(revision==count&&scope==owner)return;
    revision=count;scope=owner;nextPlan=0;indexed=false;ready.clear();force.clear();
    resident.clear();displayed.clear();art.paintings.clear();catalog.clear();failed.clear();
    preview=priorAxis=priorFocus=-1;
    auto base=root/L"PerspectiveSources";
    if(!edition.empty())base=edition;
    else if(!owner.empty()&&owner!=L"."&&owner!=L".."&&owner.find_first_of(L"/\\:")==S::npos)
        base/=owner;
    collection=base/L"Paintings";
    auto include=[&](const S& label){
        auto key=motif(label);
        if(!key.empty()&&label.size()<=128)catalog.emplace(key,label);
    };
    for(int d=0;d<w.count();++d){
        auto& name=w.dimensions[d];
        if(d>=100&&edition.empty()&&w.aiAxes.contains(name)&&w.aiAxes.at(name).first!=owner)continue;
        include(name);
    }
    for(auto& [i,t]:w.terms)if(t.active&&(!edition.empty()||t.source==owner))include(t.word);
    for(int i=0;i<w.originalCount;i++)include(subject(w,i));
    status=L"Checking cache";
}

static int createPainting(S label,filesystem::path folder,filesystem::path shared,
                          filesystem::path dir,const atomic_bool& stop,bool replace){
    // Single flight per normalized label, including separate imported windows.
    auto name=L"Local\\JourneyPainting-"+to_wstring(labelHash(label));
    HANDLE lock=CreateMutexW(nullptr,FALSE,name.c_str());
    if(!lock)return 4;
    DWORD wait;
    do{wait=WaitForSingleObject(lock,100);}while(wait==WAIT_TIMEOUT&&!stop);
    if(wait!=WAIT_OBJECT_0&&wait!=WAIT_ABANDONED){CloseHandle(lock);return 4;}
    struct Guard{HANDLE h;~Guard(){ReleaseMutex(h);CloseHandle(h);}} guard{lock};
    auto dest=mural(folder,label),original=mural(shared,label);
    if(!replace&&filesystem::is_regular_file(original)){
        copyPainting(original,dest);return 5;
    }
    if(!replace&&filesystem::is_regular_file(dest)){
        copyPainting(dest,original);return 5;
    }
    auto request=shared/(L"paint-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(labelHash(label))+L".txt");
    ofstream out(request,ios::binary);
    out<<winrt::to_string(label);out.close();
    if(!out)return 4;
    int code=run(request,dir,stop,180000);
    filesystem::remove(request);
    request.replace_extension(L".jpg");
    if(!code){
        filesystem::rename(request,original);
        copyPainting(original,dest,true);
    }else filesystem::remove(request);
    return code;
}

map<S,Texture> resident;
map<int,S> displayed;
S nextJob(const World& w,const State& state,const vector<int>& ids)const{
    if(!force.empty())return force;
    auto missing=[&](const S& key){return catalog.contains(key)&&!ready.contains(key)&&!failed.contains(key);};
    for(int id:ids){
        auto key=motif(subject(w,id));
        if(missing(key))return key;
    }
    auto weights=state.live(w,state.focus,state.view);
    S best;
    float high=-1;
    for(int d=0;d<w.count();d++){
        auto key=motif(w.dimensions[d]);
        float value=fabsf(weights[d]);
        if(value>high&&missing(key)){best=key;high=value;}
    }
    for(auto& [id,t]:w.terms)if(t.active){
        auto key=motif(t.word);
        if(!missing(key))continue;
        for(auto [d,a]:t.affinity)if(a*fabsf(weights[d])>high){
            best=key;high=a*fabsf(weights[d]);
        }
    }
    if(best.empty())for(auto& [key,name]:catalog)if(missing(key))return key;
    return best;
}
bool updatePaintings(Art& art,const World& w,const State& state,ComPtr<ID3D11Device> gpu,
                     float dt,int approaching,int selected){
    bool changed=false;
    auto shared=root/L"NodePictures";
    if(indexing.valid()&&indexing.wait_for(chrono::milliseconds(0))==future_status::ready){
        try{
            auto items=indexing.get();
            if(scope==indexScope){resident.erase(L"memory");ready=move(items);indexed=true;status=L"Ready";nextPlan=0;changed=true;}
        }catch(...){blocked=indexed=true;status=L"Cannot open painting cache.";}
    }
    if(!indexed&&!indexing.valid()&&!collection.empty()&&!generating.valid()){
        indexScope=scope;
        try{indexing=async(launch::async,scan,collection,shared,bin/L"art"/L"memory.jpg",catalog);}
        catch(...){blocked=indexed=true;status=L"Cache unavailable.";}
    }
    if(generating.valid()&&generating.wait_for(chrono::milliseconds(0))==future_status::ready){
        int code=4;
        try{code=generating.get();}catch(...){}
        if(code==5)--used;
        if((code==0||code==5)&&jobScope==scope){
            ready.insert(job);resident.erase(job);
            if(loading==job)loading.clear();
            status=L"Saved "+job;nextPlan=0;changed=true;
        }else if(code!=0&&code!=5&&paint&&!cancel){
            failed.insert(job);blocked=true;
            status=code==2?L"Check JIP_CHATGPT_TOKEN and image access.":
                   code==3?L"API limit reached. Save to retry.":L"Image unavailable. Save to retry.";
        }
    }
    if(decoding.valid()&&decoding.wait_for(chrono::milliseconds(0))==future_status::ready){
        try{
            auto t=decoding.get();
            if(t&&!loading.empty()&&loadScope==scope)resident[loading]=t;
        }catch(...){failed.insert(loading);status=L"Unreadable image. Select it to regenerate.";}
        nextPlan=0;
    }
    if(enabled||transparency==100){
        changed|=!art.paintings.empty();
        art.paintings.clear();displayed.clear();resident.clear();
        return changed;
    }
    int axis=state.axis(w);
    if(state.focus!=priorFocus)preview=-1;
    else if(axis!=priorAxis)preview=axis;
    priorFocus=state.focus;priorAxis=axis;
    auto now=GetTickCount64();
    int lead=approaching>=0?approaching:preview>=0?-2-preview:state.focus;
    if(now>=nextPlan||lead!=lastTarget){
        lastTarget=lead;nextPlan=now+350;
        auto ids=priority(w,state,approaching,selected);
        if(preview>=0&&preview<w.count())ids.insert(ids.begin()+(approaching>=0?1:0),-2-preview);
        map<int,S> visible;
        set<S> keep;
        for(int id:ids){
            auto name=motif(subject(w,id));
            if(name.empty())continue;
            int slot=id<=-2?state.focus:id;
            visible.emplace(slot,name);
            if(!keep.insert(name).second)continue;
            if(name==L"memory"&&!ready.contains(name)&&art.memoryMural)resident[name]=art.memoryMural;
            if(resident.contains(name)||failed.contains(name))continue;
            if(ready.contains(name)&&!decoding.valid()){
                loading=name;loadScope=scope;
                try{decoding=async(launch::async,decode,gpu,mural(collection,name));}catch(...){}
            }
        }
        erase_if(resident,[&](auto& item){return !keep.contains(item.first);});
        erase_if(art.paintings,[&](auto& item){
            bool remove=!visible.contains(item.first)||displayed[item.first]!=visible.at(item.first);
            if(remove)changed=true;
            return remove;
        });
        displayed=visible;
        for(auto& [id,name]:visible)if(resident.contains(name)){
            auto& p=art.paintings[id];
            if(p.texture.Get()!=resident.at(name).Get()){p.texture=resident.at(name);changed=true;}
        }
        if(indexed&&paint&&!paused&&!blocked&&used<limit&&!generating.valid()&&!pending.valid()&&(!force.empty()||ready.size()<catalog.size())){
            S next=nextJob(w,state,ids);
            if(!next.empty()){
                job=next;jobScope=scope;cancel=false;
                try{
                    generating=async(launch::async,createPainting,job,collection,shared,bin,cref(cancel),!force.empty());
                    force.clear();++used;status=L"Painting "+job;
                }catch(...){blocked=true;status=L"Worker unavailable. Save to retry.";}
            }
        }
    }
    for(auto& [id,p]:art.paintings){
        float before=p.opacity;
        p.opacity=min(1-transparency*.01f,p.opacity+dt*1.8f);
        changed|=before!=p.opacity;
    }
    return changed;
}
