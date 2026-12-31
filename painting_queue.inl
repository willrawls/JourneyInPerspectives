// Included by Pictures. The queue is rebuilt from the current view instead of
// letting old camera positions consume the rest of the session budget.
static S motif(S name){
    for(auto& c:name)c=wchar_t(towlower(c));
    static const map<S,S> families={
        {L"memories",L"memory"},{L"remembering",L"memory"},{L"recollection",L"memory"},
        {L"recollections",L"memory"},{L"fears",L"fear"},{L"afraid",L"fear"},
        {L"fearful",L"fear"},{L"trusting",L"trust"},{L"trusts",L"trust"},
        {L"connections",L"connection"},{L"connected",L"connection"},
        {L"joyful",L"joy"},{L"happiness",L"joy"},{L"sad",L"sadness"},{L"sorrow",L"sadness"},
        {L"breathing",L"breath"},{L"breaths",L"breath"},{L"silent",L"silence"},
        {L"thinking",L"thought"},{L"thoughts",L"thought"},{L"perspectives",L"perspective"},
        {L"aware",L"awareness"},{L"attentive",L"attention"},
        {L"uncertain",L"uncertainty"},{L"choices",L"choice"},{L"decisions",L"decision"}};
    wistringstream input(name);S term,key;
    while(input>>term){
        if(term==L"the"||term==L"an"||term==L"a")continue;
        if(!key.empty())key+=L" ";
        key+=families.contains(term)?families.at(term):term;
    }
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
static int createPainting(S label,filesystem::path folder,filesystem::path dir,const atomic_bool& stop){
    filesystem::create_directories(folder);
    auto dest=mural(folder,label);
    if(filesystem::exists(dest))return 0;
    auto request=folder/(L"paint-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(labelHash(label))+L".txt");
    ofstream out(request,ios::binary);
    out<<winrt::to_string(label);out.close();
    if(!out)return 4;
    int code=run(request,dir,stop,180000);
    filesystem::remove(request);
    request.replace_extension(L".jpg");
    if(!code)filesystem::rename(request,dest);
    else filesystem::remove(request);
    return code;
}
map<S,Texture> resident;
map<int,S> displayed;
bool updatePaintings(Art& art,const World& w,const State& state,ComPtr<ID3D11Device> gpu,
                     float dt,int approaching,int selected){
    bool changed=false;
    if(generating.valid()&&generating.wait_for(chrono::milliseconds(0))==future_status::ready){
        int code=4;
        try{code=generating.get();}catch(...){}
        if(!code){status=L"Saved "+job;nextPlan=0;}
        else if(paint&&!cancel){
            failed.insert(job);
            blocked=true;
            status=code==2?L"Check JIP_CHATGPT_TOKEN and image access.":
                   code==3?L"API limit reached. Save to retry.":L"Image unavailable. Save to retry.";
        }
    }
    if(decoding.valid()&&decoding.wait_for(chrono::milliseconds(0))==future_status::ready){
        try{
            auto t=decoding.get();
            if(t)resident[loading]=t;
        }catch(...){failed.insert(loading);}
        nextPlan=0;
    }
    if(!paint||transparency==100){
        changed=!art.paintings.empty();
        art.paintings.clear();displayed.clear();resident.clear();
        return changed;
    }
    auto now=GetTickCount64();
    int lead=approaching>=0?approaching:state.focus;
    if(now>=nextPlan||lead!=lastTarget){
        lastTarget=lead;nextPlan=now+350;
        auto folder=root/L"NodePictures";
        auto ids=priority(w,state,approaching,selected);
        map<int,S> visible;
        set<S> keep;
        S next;
        for(int id:ids){
            S name=motif(subject(w,id));
            if(name.empty()||!keep.insert(name).second){
                if(!name.empty())visible[id]=name;
                continue;
            }
            visible[id]=name;
            if(name==L"memory"&&art.memoryMural)resident[name]=art.memoryMural;
            if(resident.contains(name)||failed.contains(name))continue;
            error_code ec;
            auto path=mural(folder,name);
            if(filesystem::is_regular_file(path,ec)){
                if(!decoding.valid()){
                    loading=name;
                    try{decoding=async(launch::async,decode,gpu,path);}catch(...){}
                }
            }else if(next.empty())next=name;
        }
        erase_if(resident,[&](auto& item){return !keep.contains(item.first);});
        erase_if(art.paintings,[&](auto& item){
            bool remove=!visible.contains(item.first)||displayed[item.first]!=visible.at(item.first);
            if(remove)changed=true;
            return remove;
        });
        displayed=visible;
        for(auto& [id,name]:visible)if(resident.contains(name))art.paintings[id].texture=resident.at(name);
        if(!next.empty()&&!blocked&&used<limit&&!generating.valid()&&!pending.valid()){
            job=next;cancel=false;
            try{
                generating=async(launch::async,createPainting,job,folder,bin,cref(cancel));
                ++used;status=L"Painting "+job;
            }catch(...){blocked=true;status=L"Worker unavailable. Save to retry.";}
        }
    }
    for(auto& [id,p]:art.paintings){
        float before=p.opacity;
        p.opacity=min(1-transparency*.01f,p.opacity+dt*1.8f);
        changed|=before!=p.opacity;
    }
    return changed;
}
