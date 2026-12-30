#pragma once

#include <random>

inline void writeTour(const World& w,const filesystem::path& dir,const filesystem::path& destination,
                      int view,const vector<int>& stops,unsigned style=0,int minutes=0){
    Moment m;
    auto& v=m.v;auto& s=v.state;
    s.view=view;s.sourceOnly=!style||w.dimension(stops.front())>=0;v.cruise=true;
    Journeys j;
    float direction=style%2?-1.f:1.f;
    int defaultFrames=style?165+int(style%5)*15:250;
    s.time=style?float((style*17)%89)/90.f:0;
    float initialTime=s.time;
    ULONGLONG ms=0;
    for(size_t i=0;i<stops.size();i++){
        // Partition the requested 25 fps timeline without cumulative rounding.
        auto total=size_t(minutes)*1500;
        int frames=minutes?int(total*(i+1)/stops.size()-total*i/stops.size()):defaultFrames;
        if(minutes)s.pivots.clear();
        int here=stops[i],next=i+1<stops.size()?stops[i+1]:-1;
        s.arrive(here);v.selected=here;v.detail=true;m.flight={};
        int axis=w.dimension(here);
        if(style&&axis<0&&w.terms.contains(here)){
            auto& affinities=w.terms.at(here).affinity;
            if(!affinities.empty())axis=max_element(affinities.begin(),affinities.end(),
                [](auto& a,auto& b){return a.second<b.second;})->first;
        }
        if(axis<0&&next>=0)axis=w.dimension(next);
        if(axis<0)axis=i?w.dimension(stops[i-1]):0;
        if(style&&axis<0)axis=int((style+i*7)%100);
        s.attention=v.axis=axis;
        v.bank=axis<100?max(0,axis/16*16):100+(axis-100)/16*16;
        if(i==0)j.begin(dir,m);
        // Read, turn gently along this dimension, then follow the connection.
        for(int frame=1;frame<=frames;frame++){
            float t=float(frame)/frames;
            ms+=40;m.clock=ms*.001f;s.time=fmodf(initialTime+m.clock/90,1.f);
            if(axis>=0)s.pivots[axis]=direction*(.36f+.04f*(style%6))*sinf(3.14159265f*t);
            s.yaw=direction*.24f*sinf(t*4.f);
            if(next>=0&&t>=.56f){
                v.detail=false;v.selected=next;
                int target=w.dimension(next);
                if(target>=0)s.attention=target;
                float turn=ramp((t-.56f)/.26f);
                State aim=s;aim.face(s.direction(w,next,view,s.time));
                s.yaw+=turn*(aim.yaw-s.yaw);s.pitch=aim.pitch*turn;
                if(t>=.82f){
                    float depth=ramp((t-.82f)/.18f);
                    m.flight={next,depth,1};
                }
            }
            m.save(j.out,ms);
        }
    }
    j.finish(w,m,ms);
    check(MoveFileW(j.path.c_str(),destination.c_str())!=0);
}

// Compile local, named routes into ordinary, editable-by-exploration JIP journeys.
// Validate each step against the applied graph before publishing a recording.
inline void composeTours(const World& w,const filesystem::path& home,bool verify){
    using namespace winrt::Windows::Data::Json;
    ifstream file(home/L"tours.json",ios::binary);
    check(bool(file));
    string raw((istreambuf_iterator<char>(file)),{});
    auto routes=JsonArray::Parse(winrt::to_hstring(raw));
    auto dir=home/L"Journeys";
    for(auto route:routes){
        auto item=route.GetObject();
        S title=item.GetNamedString(L"title").c_str();
        int view=analysis::observer(w,item.GetNamedString(L"observer").c_str());
        check(view>0&&!title.empty()&&title.size()<64&&title.find_first_of(L"\\/:*?\"<>|")==S::npos);
        vector<int> stops;
        for(auto point:item.GetNamedArray(L"points")){
            int id=w.id(point.GetString().c_str());
            if(!stops.empty()){
                auto& edges=w.nodes[stops.back()].links;
                check(find(edges.begin(),edges.end(),id)!=edges.end());
            }
            stops.push_back(id);
        }
        check(stops.size()>=2);
        auto destination=dir/(w.obs[view].name+L" - "+title+L".jip");
        check(destination.parent_path()==dir);
        if(!verify){
            check(!filesystem::exists(destination));
            writeTour(w,dir,destination,view,stops);
        }
        Journeys reader;reader.open(destination,w);
        Moment frame;
        vector<int> seen;
        while(!reader.ended()){
            reader.advance(40,frame);
            check(frame.v.state.view==view&&!frame.v.state.compare);
            if(seen.empty()||seen.back()!=frame.v.state.focus)seen.push_back(frame.v.state.focus);
        }
        check(seen==stops&&reader.duration==10000*stops.size());
    }
}

// Collection names can come from imported data. Never use them as path components.
inline filesystem::path journeyFolder(const filesystem::path& home,const S& owner){
    auto root=home/L"Journeys";
    if(owner.empty())return root;
    uint64_t key=14695981039346656037ull;
    for(auto c:owner)key=(key^c)*1099511628211ull;
    return root/(L"collection-"+to_wstring(key));
}

struct TourPlanner {
    const World& w;
    vector<int> starts,views;
    map<int,set<int>> edges;
    map<int,int> lenses,visits,beginnings;
    map<pair<int,int>,int> traversals;
    set<vector<int>> routes;
    unsigned serial=0;
    void connect(int a,int b){
        if(a!=b){edges[a].insert(b);edges[b].insert(a);}
    }
    TourPlanner(const World& world,const S& owner):w(world){
        for(int i=1;i<int(w.obs.size());i++){
            if(w.obs[i].removed)continue;
            auto it=w.aiViews.find(w.obs[i].name);
            if(it==w.aiViews.end()||it->second==owner)views.push_back(i);
        }
        if(owner.empty()){
            for(int i=0;i<w.originalCount;i++){
                starts.push_back(i);
                for(int j:w.nodes[i].links)if(j<w.originalCount)connect(i,j);
            }
        }else{
            auto it=w.aiEdges.find(owner);
            if(it!=w.aiEdges.end())for(auto [a,b]:it->second){
                if(find(starts.begin(),starts.end(),a)==starts.end())starts.push_back(a);
                connect(a,b);
            }
            for(auto& [id,t]:w.terms)if(t.active&&t.source==owner)
                for(int axis:w.nodes[id].links)connect(id,axis);
        }
        check(!views.empty()&&!starts.empty());
    }
    void remember(int view,const vector<int>& route){
        ++serial;++lenses[view];++beginnings[route.front()];
        for(size_t i=0;i<route.size();i++){
            ++visits[route[i]];
            if(i)++traversals[minmax(route[i-1],route[i])];
        }
        routes.insert(route);
    }
    // Prefer an explicit link or a term strongly associated with this axis.
    float relevance(int a,int b)const{
        if(w.terms.contains(b))swap(a,b);
        if(w.terms.contains(a)){
            auto& weights=w.terms.at(a).affinity;
            int d=w.dimension(b);
            return weights.contains(d)?weights.at(d):0.f;
        }
        return w.dimension(a)>=0&&w.dimension(b)>=0?1.f:.5f;
    }
    pair<int,vector<int>> plan(int minutes=0){
        mt19937 random(3179+serial);
        auto noise=[&](){return float(random()%10000)/10000;};
        int view=views.front();
        float best=-1e9f;
        for(int i:views){
            float value=noise()+(w.aiViews.contains(w.obs[i].name)?.7f:0)-3*lenses[i];
            if(value>best){best=value;view=i;}
        }
        auto& lens=w.obs[view];
        auto affinity=[&](int id){
            float score=find(lens.subjects.begin(),lens.subjects.end(),id)!=lens.subjects.end()?.7f:0;
            int axis=w.dimension(id);
            if(axis>=0)score+=lens.gain[axis];
            if(w.terms.contains(id)){
                auto& term=w.terms.at(id);
                if(term.readings.contains(lens.name))score+=term.readings.at(lens.name);
                for(auto [d,a]:term.affinity)score+=a*lens.gain[d];
            }
            return score;
        };
        vector<int> result;
        best=-1e9f;
        for(int trial=0;trial<12;trial++){
            int first=starts.front();
            float top=-1e9f;
            for(int id:starts){
                float score=noise()*2+affinity(id)-3*beginnings[id];
                if(score>top){top=score;first=id;}
            }
            vector<int> route{first};
            int length=minutes?minutes*5:4+int((serial+trial)%4);
            map<int,int> lastSeen{{first,0}};
            map<pair<int,int>,int> walked;
            float quality=-beginnings[first]+noise();
            while(int(route.size())<length){
                int here=route.back(),choice=-1;
                float high=-1e9f;
                for(int id:edges[here]){
                    int uses=traversals[minmax(id,here)];
                    float score=affinity(id)+noise()*2-uses*2-visits[id]*.45f;
                    if(minutes){
                        // Return to a hub to reach another branch, but avoid short loops.
                        if(route.size()>1&&edges[here].size()>1&&id==route[route.size()-2])continue;
                        auto edgeKey=minmax(id,here);
                        score=affinity(id)+4*relevance(here,id)+noise()
                            -log1pf(float(uses))-.45f*log1pf(float(visits[id]))-3*walked[edgeKey];
                        if(lastSeen.contains(id))score-=16.f/(int(route.size())-lastSeen[id]);
                        if(edges[id].size()==1&&int(route.size())+1<length)score-=2;
                        if(route.size()>1&&w.terms.contains(route[route.size()-2])&&w.terms.contains(id)){
                            auto& nearby=w.terms.at(route[route.size()-2]).nearby;
                            if(nearby.contains(w.terms.at(id).word))score+=2;
                        }
                    }else{
                        if(find(route.begin(),route.end(),id)!=route.end())score-=20;
                        if(route.size()>1&&id==route[route.size()-2])score-=8;
                    }
                    if(score>high){high=score;choice=id;}
                }
                if(choice<0)break;
                bool repeated=find(route.begin(),route.end(),choice)!=route.end();
                if(!minutes&&repeated&&route.size()>=3&&edges[choice].size()==1)break;
                quality+=repeated?-1.f:1.f/(1+visits[choice]);
                if(!traversals[minmax(choice,here)])quality+=.6f;
                if(minutes){
                    quality+=relevance(here,choice)-.5f*walked[minmax(choice,here)]++;
                    lastSeen[choice]=int(route.size());
                }
                route.push_back(choice);
            }
            if(routes.contains(route))quality-=100;
            if(route.size()>=2&&quality>best){best=quality;result=move(route);}
        }
        check(result.size()>=2);
        return {view,result};
    }
};

// The compact route ledger survives deletion. It keeps the initial set from
// being regenerated and lets later batches favor less travelled connections.
inline void generateTours(const World& w,const filesystem::path& dir,const S& owner,int extra=0,int minutes=0){
    check(minutes>=0&&minutes<=30);
    auto ledger=dir/L"generated.txt";
    ifstream previous(ledger);
    TourPlanner planner(w,owner);
    string line;
    while(getline(previous,line)){
        istringstream row(line);int view,id;
        if(!(row>>view))continue;
        vector<int> stops;
        while(row>>id)stops.push_back(id);
        if(!stops.empty())planner.remember(view,stops);
    }
    previous.close();
    int count=extra?extra:max(0,8-int(planner.serial));
    if(!count)return;
    filesystem::create_directories(dir);
    ofstream log(ledger,ios::app);
    check(bool(log));
    auto safe=[](S text){
        for(auto& c:text)if(c<32||wcschr(L"\\/:*?\"<>|",c))c=L'-';
        if(text.size()>30){text.resize(30);if(IS_HIGH_SURROGATE(text.back()))text.pop_back();}
        return text;
    };
    for(int n=0;n<count;n++){
        auto [view,route]=planner.plan(minutes);
        S title=safe(w.obs[view].display())+L" - "+safe(w.title(route.front()))+L" to "+safe(w.title(route.back()));
        auto dest=dir/(L"Tour "+to_wstring(planner.serial+1)+L" - "+title+L".jip");
        check(!filesystem::exists(dest));
        writeTour(w,dir,dest,view,route,planner.serial+1,minutes);
        log<<view;
        for(int id:route)log<<' '<<id;
        log<<endl;check(bool(log));
        planner.remember(view,route);
    }
}

inline void testGeneratedTours(const World& w,const S& owner){
    auto home=filesystem::temp_directory_path()/(L"JIP-routes-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(GetTickCount64()));
    check(filesystem::create_directory(home));
    auto folder=journeyFolder(home,owner);
    check(folder!=journeyFolder(home,owner+L" other"));
    generateTours(w,folder,owner);
    Journeys listing;
    listing.list(folder,w);
    check(listing.files.size()==8);
    set<int> observers;
    set<vector<int>> paths;
    for(auto& path:listing.files){
        Journeys reader;
        reader.open(path,w);
        Moment m;
        vector<int> stops;
        reader.advance(reader.duration,m,[&](ULONGLONG,const Moment& frame){
            auto& s=frame.v.state;
            check(s.view>0&&!s.compare);
            observers.insert(s.view);
            if(stops.empty()||stops.back()!=s.focus)stops.push_back(s.focus);
        });
        check(reader.ended()&&stops.size()>=2);
        check(w.aiAxes.at(w.nodes[stops.front()].name).first==owner);
        paths.insert(stops);
    }
    check(observers.size()==8);
    if(w.aiEdges.at(owner).size()>4)check(paths.size()>1);
    auto gone=listing.files.front();
    check(filesystem::remove(gone));
    generateTours(w,folder,owner);
    listing.list(folder,w);check(listing.files.size()==7&&!filesystem::exists(gone));
    generateTours(w,folder,owner,3);
    listing.list(folder,w);check(listing.files.size()==10&&!filesystem::exists(gone));
    TourPlanner timed(w,owner);
    for(int minutes:{1,30}){
        auto [view,route]=timed.plan(minutes);
        check(int(route.size())==minutes*5);
        for(size_t i=1;i<route.size();i++){
            check(timed.edges[route[i-1]].contains(route[i]));
            if(i>1&&timed.edges[route[i-1]].size()>1)check(route[i-2]!=route[i]);
        }
        auto file=folder/L"timed.jip";
        writeTour(w,folder,file,view,route,1,minutes);
        Journeys reader;reader.open(file,w);
        check(reader.duration==60000ull*minutes);
        Moment m;reader.advance(reader.duration,m);check(reader.ended()&&m.v.state.focus==route.back());
        reader.in.close();filesystem::remove(file);
    }
    for(auto& path:listing.files)filesystem::remove(path);
    filesystem::remove(folder/L"generated.txt");
    filesystem::remove(folder);filesystem::remove(folder.parent_path());filesystem::remove(home);
}
