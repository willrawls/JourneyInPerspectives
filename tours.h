#pragma once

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
            Moment m;
            auto& v=m.v;auto& s=v.state;
            s.view=view;s.sourceOnly=true;v.cruise=true;
            Journeys j;
            ULONGLONG ms=0;
            for(size_t i=0;i<stops.size();i++){
                int here=stops[i],next=i+1<stops.size()?stops[i+1]:-1;
                s.arrive(here);v.selected=here;v.detail=true;m.flight={};
                int axis=w.dimension(here);
                if(axis<0&&next>=0)axis=w.dimension(next);
                if(axis<0)axis=i?w.dimension(stops[i-1]):0;
                s.attention=v.axis=axis;
                v.bank=axis<100?max(0,axis/16*16):100+(axis-100)/16*16;
                if(i==0)j.begin(dir,m);
                // Read, turn gently along this dimension, then follow the connection.
                for(int frame=1;frame<=250;frame++){
                    float t=frame*.004f;
                    ms+=40;m.clock=ms*.001f;s.time=fmodf(m.clock/90,1.f);
                    if(axis>=0)s.pivots[axis]=.36f*sinf(3.14159265f*t);
                    s.yaw=.24f*sinf(t*4.f);
                    if(next>=0&&frame>=140){
                        v.detail=false;v.selected=next;
                        int target=w.dimension(next);
                        if(target>=0)s.attention=target;
                        float turn=ramp((frame-140)/65.f);
                        State aim=s;aim.face(s.direction(w,next,view,s.time));
                        s.yaw+=turn*(aim.yaw-s.yaw);s.pitch=aim.pitch*turn;
                        if(frame>=205){
                            float depth=ramp((frame-205)/45.f);
                            m.flight={next,depth,1};
                        }
                    }
                    m.save(j.out,ms);
                }
            }
            j.finish(w,m,ms);
            filesystem::rename(j.path,destination);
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
