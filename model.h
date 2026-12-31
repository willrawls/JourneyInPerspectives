#pragma once
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <source_location>
#include <string>
#include <vector>

using namespace std;
using S = wstring;
using Channels = vector<float>;
using Weights = array<float,4>;
inline constexpr auto groups = array{L"Physical",L"Somatic",L"Informational",L"Subjective"};
inline constexpr auto axes = array{
L"Position",L"Extension",L"Depth",L"Time",L"Scale",
L"Mass",L"Density",L"Texture",L"Friction",L"Rigidity",
L"Velocity",L"Force",L"Energy",L"Momentum",L"Spin",
L"Heat",L"Light",L"Opacity",L"Contrast",L"Hue",
L"Distance",L"Curvature",L"Symmetry",L"Volume",L"Boundary",
L"Sensation",L"Intensity",L"Valence",L"Persistence",L"Location",
L"Warmth",L"Pressure",L"Touch",L"Vibration",L"Pain",
L"Tension",L"Release",L"Balance",L"Posture",L"Effort",
L"Breath",L"Pulse",L"Rhythm",L"Flow",L"Fatigue",
L"Ease",L"Comfort",L"Arousal",L"Hunger",L"Stillness",
L"Association",L"Abstraction",L"Relevance",L"Certainty",L"Meaning",
L"Novelty",L"Entropy",L"Structure",L"Detail",L"Noise",
L"Context",L"Similarity",L"Difference",L"Affinity",L"Causality",
L"Sequence",L"Frequency",L"Recency",L"Duration",L"Latency",
L"Evidence",L"Coherence",L"Ambiguity",L"Salience",L"Fidelity",
L"Identity",L"Intention",L"Attention",L"Awareness",L"Agency",
L"Emotion",L"Trust",L"Interest",L"Curiosity",L"Surprise",
L"Memory",L"Familiarity",L"Empathy",L"Belonging",L"Desire",
L"Purpose",L"Value",L"Preference",L"Expectation",L"Choice",
L"Reflection",L"Insight",L"Imagination",L"Continuity",L"Presence"
};
static_assert(axes.size()==100);
struct V {
    float x=0,y=0,z=0;
    V operator+(V b) const {return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b) const {return {x-b.x,y-b.y,z-b.z};}
    V operator*(float k) const {return {x*k,y*k,z*k};}
    float length() const {return sqrtf(x*x+y*y+z*z);}
    V around(V axis,float a)const{
        axis=axis*(1.f/max(.00001f,axis.length()));
        V cross{axis.y*z-axis.z*y,axis.z*x-axis.x*z,axis.x*y-axis.y*x};
        float dot=axis.x*x+axis.y*y+axis.z*z;
        return *this*cosf(a)+cross*sinf(a)+axis*(dot*(1-cosf(a)));
    }
    V rotate(float a,float b) const {
        float d=z*cosf(a)-x*sinf(a);
        return {x*cosf(a)+z*sinf(a), y*cosf(b)-d*sinf(b), d*cosf(b)+y*sinf(b)};
    }
};
struct Node {S name,note,inside; int group; Channels c; vector<int> links; int art=-1;};
struct Observer {S name; Channels gain; V tint{1,1,1}; float turn=0; vector<int> subjects,emphasis;
    // The original key stays stable for saved journeys and descendant observers.
    int customBase=-1;
    bool removed=false;
    S caption;
    const S& display()const{return caption.empty()?name:caption;}
    bool editable()const{return customBase>=0&&!removed;}
};
struct CheckFailure:runtime_error{
    unsigned line;
    explicit CheckFailure(unsigned n):runtime_error("Invalid universe or failed check"),line(n){}
};
inline void check(bool ok,source_location at=source_location::current()){
    if(!ok)throw CheckFailure(at.line());
}
Channels decode(S s){
    check(s.size()==100||s.size()==16);
    bool legacy=s.size()==16;
    Channels c(100);
    for(int i=0;i<int(s.size());++i){
        auto k=S(L"0123456789abcdef").find(s[i]);
        check(k<16);
        c[legacy?i/4*25+i%4:i]=float(k)/15;
    }
    return c;
}
struct World {
    vector<S> dimensions{axes.begin(),axes.end()};
    int count()const{return int(dimensions.size());}
    static int group(int k){return k<100?k/25:2;}
    vector<Node> nodes;
    int originalCount=0;
    vector<Observer> obs;
    map<S,int> ids;
    map<S,pair<S,int>> aiAxes;
    map<S,S> aiViews,viewParents;
    map<S,map<S,S>> axisReasons;
    struct Term {
        S source,word;
        int count=0;
        map<int,float> affinity;
        map<S,float> readings,nearby;
        bool active=true;
    };
    map<int,Term> terms;
    map<pair<S,S>,int> termIds;
    // Display names stay local. Existing journals and bookmarks can still
    // reference the original explorer key, independent of the current name.
    S explorer=L"You";
    static S keyName(const S& name){return name==L"William"?L"You":name;}
    S title(int i)const{
        if(nodes[i].name==L"You")return explorer;
        if(nodes[i].name==L"AI")return L"The Intelligence";
        return terms.contains(i)?terms.at(i).word:nodes[i].name;
    }
    S observerTitle(int i)const{return obs[i].name==L"You"?explorer:obs[i].display();}
    int dimension(int i)const{
        auto it=aiAxes.find(nodes[i].name);
        return it==aiAxes.end()?-1:it->second.second;
    }
    struct Reading {S name,owner,body,evidence;int view=-1,point=-1;};
    vector<Reading> readings;
    void remember(Reading reading){
        for(auto& r:readings)if(r.name==reading.name&&r.view==reading.view){r=move(reading);return;}
        readings.push_back(move(reading));
    }
    map<S,vector<pair<int,int>>> aiEdges;
    int id(const S& name)const{return ids.at(keyName(name));}
    void load(const filesystem::path& file){
        ifstream f(file,ios::binary);
        string s((istreambuf_iterator<char>(f)),{});
        auto json=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(s));

        vector<vector<S>> links;
        for(auto v:json.GetNamedArray(L"nodes")){
            auto j=v.GetObject();
            Node n{j.GetNamedString(L"name").c_str(),j.GetNamedString(L"note").c_str(),
                j.GetNamedString(L"inside",j.GetNamedString(L"note")).c_str(),
                int(j.GetNamedNumber(L"group")),decode(j.GetNamedString(L"coords").c_str()),{}};
            n.art=int(j.GetNamedNumber(L"art",-1));
            check(n.group>=0 && n.group<4 && !n.name.empty());
            check(ids.emplace(n.name,int(nodes.size())).second);
            nodes.push_back(n);
            links.emplace_back();
            for(auto link:j.GetNamedArray(L"links")) links.back().push_back(link.GetString().c_str());
        }
        for(size_t i=0;i<links.size();++i){
            for(auto& name:links[i]) nodes[i].links.push_back(id(name));
            check(!nodes[i].links.empty());
        }
        for(auto v:json.GetNamedArray(L"observers")){
            auto j=v.GetObject();
            Observer o;
            o.name=j.GetNamedString(L"name").c_str();
            o.gain=decode(j.GetNamedString(L"gains").c_str());
            if(j.HasKey(L"subjects"))for(auto key:j.GetNamedArray(L"subjects"))
                o.subjects.push_back(id(key.GetString().c_str()));
            if(j.HasKey(L"tint")){
                auto tint=j.GetNamedArray(L"tint");
                o.tint={float(tint.GetNumberAt(0)),float(tint.GetNumberAt(1)),float(tint.GetNumberAt(2))};
            }
            o.turn=float(j.GetNamedNumber(L"turn",0));
            obs.push_back(o);
        }
        originalCount=int(nodes.size());
        check(obs.size()>=2);
        id(L"You");
    }
    // Start from an existing observer, then emphasize the chosen subject matter.
    void addObserver(S name,int parent,vector<int> subjects,const vector<int>& emphasis={}){
        check(!name.empty()&&(!subjects.empty()||!emphasis.empty()));
        auto o=obs.at(parent);
        o.customBase=-1;o.caption.clear();o.removed=false;
        o.name=name;o.subjects=subjects;
        o.emphasis=emphasis;
        V color{};
        constexpr V hue[]={{.75f,.93f,1.32f},{1.3f,.81f,.72f},{.7f,1.2f,1.16f},{1.29f,1.02f,.66f}};
        float unit=1.f/float(subjects.size()+emphasis.size());
        for(int k:emphasis)color=color+hue[group(k)]*unit;
        for(auto i:subjects)color=color+hue[nodes.at(i).group]*unit;
        o.tint=o.tint*.3f+color*.7f;
        o.turn=.45f*o.turn+.5f*sinf(float((subjects.empty()?emphasis.front():subjects.front())+1));
        for(int k=0;k<count();k++){
            float sum=0;
            for(int i:subjects)sum+=nodes[i].c[k]*unit;
            o.gain[k]=.45f*o.gain[k]+.55f*sum;
        }
        for(int k:emphasis)o.gain.at(k)=1.f;
        obs.push_back(o);
    }
    // Four groups of 25 channels, five labeled axes per page.
    static V basis(int axis,int page){
        constexpr V unit[]={{1,0,0},{0,1,0},{0,0,1},{-.68f,.46f,-.57f},{.52f,.77f,-.37f}};
        int offset=axis<100?(axis/5-page+20)%20:axis/5-page+20;
        return unit[axis%5].rotate(offset*1.37f,offset*.81f);
    }
    Channels coordinates(int i,int view,int page,const Weights& w,float t,const map<int,float>& pivots) const {
        Channels values(count());
        for(int k=0;k<count();k++){
            if(w[group(k)]==0) continue;
            float v=nodes[i].c[k]-.5f;
            // A deterministic illustrative history, independent of wall time.
            float phase=i*1.73f+k*2.3f;
            v+=.15f*(sinf(phase+t*6.283185f)-sinf(phase));
            float gain=obs[view].gain[k]*w[group(k)]*(k/5==page?1.55f:.33f);
            values[k]=v*gain;
        }
        // Rotate within a coordinate plane before projecting into the scene.
        for(auto [k,angle]:pivots){
            int j=k<100?k/25*25+(k+1)%25:50+(k-100)%25;
            float a=values[k],b=values[j],c=cosf(angle),sn=sinf(angle);
            values[k]=a*c-b*sn;
            values[j]=a*sn+b*c;
        }
        return values;
    }
    V project(int i,int view,int page,const Weights& w,float t,const map<int,float>& pivots) const {
        auto values=coordinates(i,view,page,w,t,pivots);
        V sum;
        for(int k=0;k<count();++k){
            sum=sum+basis(k,page)*values[k];
        }
        return sum;
    }
};
struct State {
    int focus=0,view=0,second=2,frame=0;
    bool compare=false,inside=false,sourceOnly=false;
    int bank=0;
    int page()const{return 5*frame+bank;}
    Weights weight={1,.8f,1,.75f};
    float time=0,yaw=.55f,pitch=.31f,zoom=1;
    map<int,float> pivots;
    int attention=-1;
    V eye;
    Channels live(const World& world,int selected,int observer)const{
        return world.coordinates(selected,observer,page(),weight,time,pivots);
    }
    vector<int> prominent(const Channels& values,int active)const{
        vector<int> result;
        // Rank the original and source dimensions separately so the active
        // projection page cannot crowd out a book's subtler distinctions.
        for(int first:{0,100}){
            vector<int> candidates;
            int end=first?int(values.size()):100;
            for(int k=first;k<end;++k)if(weight[World::group(k)])candidates.push_back(k);
            stable_sort(candidates.begin(),candidates.end(),[&](int a,int b){
                if(a==active||b==active)return a==active&&a!=b;
                return fabsf(values[a])>fabsf(values[b]);
            });
            if(candidates.size()>(first?8u:5u))candidates.resize(first?8:5);
            sort(candidates.begin(),candidates.end());
            result.insert(result.end(),candidates.begin(),candidates.end());
        }
        return result;
    }
    bool visible(const World& world,int i)const{return weight[world.nodes[i].group]>0;}
    void setWeight(const World& world,int g,float value){
        auto next=weight;
        next[g]=clamp(value,0.f,1.f);
        auto a=max_element(next.begin(),next.end());
        if(*a==0) return;
        weight=next;
        if(!weight[frame]) frame=int(a-next.begin());
        if(!visible(world,focus)){
            for(int i:world.nodes[focus].links) if(visible(world,i)){focus=i;return;}
            for(int i=0;i<int(world.nodes.size());i++) if(visible(world,i)){focus=i;return;}
        }
    }
    int axis(const World& w)const{
        if(attention>=0&&attention<w.count()&&weight[World::group(attention)])return attention;
        return w.dimension(focus);
    }
    V orbit(V v)const{
        for(auto [k,a]:pivots)if(weight[World::group(k)])v=v.around(World::basis(k,page()),a);
        return v;
    }
    // Weight is an association, never the selection highlight. An explicit
    // term-to-axis score takes precedence over inferred shared dimensions.
    float axisWeight(const World& w,int node,int axis,int observer)const{
        float gain=w.obs[observer].gain[axis]*weight[World::group(axis)];
        float value=fabsf(w.nodes[node].c[axis]-.5f)*2;
        return clamp(value*gain,0.f,1.f);
    }
    static float stroke(float value){return .65f+4.35f*clamp(value,0.f,1.f);}
    pair<float,float> linkWidths(const World& w,int a,int b,int observer)const{
        int da=w.dimension(a),db=w.dimension(b);
        auto gain=[&](int d){return d<0?1.f:clamp(w.obs[observer].gain[d]*weight[World::group(d)],0.f,1.f);};
        auto affinity=[&](int term,int axis){
            if(axis<0||!w.terms.contains(term))return -1.f;
            auto& scores=w.terms.at(term).affinity;
            return scores.contains(axis)?scores.at(axis):-1.f;
        };
        float strength=max(affinity(a,db),affinity(b,da));
        if(strength<0&&w.terms.contains(a)&&w.terms.contains(b)){
            auto& one=w.terms.at(a);auto& two=w.terms.at(b);
            if(one.nearby.contains(two.word))strength=one.nearby.at(two.word);
            if(two.nearby.contains(one.word))strength=max(strength,two.nearby.at(one.word));
        }
        if(strength<0){
            // Explicit analysis links often all have the same stored coordinate.
            // Use the overlap in their other observer-weighted signals too.
            float shared=0,total=0;
            for(int d=0;d<w.count();d++)if(d!=da&&d!=db){
                float x=axisWeight(w,a,d,observer),y=axisWeight(w,b,d,observer);
                shared+=min(x,y);total+=max(x,y);
            }
            strength=total>0?shared/total:0;
            float direct=max(da<0?0.f:2*fabsf(w.nodes[b].c[da]-.5f),
                             db<0?0.f:2*fabsf(w.nodes[a].c[db]-.5f));
            if(direct>0)strength=(strength+direct)*.5f;
        }
        return {stroke(strength*gain(da<0?db:da)),stroke(strength*gain(db<0?da:db))};
    }
    float relevance(const World& w,int id,int observer)const{
        const auto& o=w.obs[observer];
        auto& t=w.terms.at(id);
        int k=axis(w);
        float score=.07f*log1pf(float(t.count));
        if(w.terms.contains(focus)){
            auto& here=w.terms.at(focus);
            if(here.source==t.source&&here.nearby.contains(t.word))
                score+=8.f*sqrtf(here.nearby.at(t.word));
        }
        if(t.readings.contains(o.name))score+=2.8f*t.readings.at(o.name);
        if(k>=0){
            if(k<100)score+=3.f*w.nodes[id].c[k]*o.gain[k];
            else if(t.affinity.contains(k))score+=7*t.affinity.at(k);
        }
        for(auto [d,a]:t.affinity){
            score+=a*(.22f*o.gain[d]+max(0.f,w.nodes[focus].c[d]-.5f)*.9f);
            for(int subject:o.subjects)if(visible(w,subject))
                score+=.28f*a*max(0.f,w.nodes[subject].c[d]-.5f);
        }
        for(int subject:o.subjects){
            if(subject==id)score+=7.f;
            else if(w.terms.contains(subject)){
                auto& pin=w.terms.at(subject);
                if(pin.source==t.source&&pin.nearby.contains(t.word))
                    score+=5.f*sqrtf(pin.nearby.at(t.word));
            }
        }
        return score;
    }
    vector<int> neighbors(const World& world,int observer=-1)const{
        if(observer<0)observer=view;
        vector<int> out;
        for(int i:world.nodes[focus].links){
            if(sourceOnly&&i<world.originalCount&&i!=world.id(L"You")&&i!=world.id(L"AI"))continue;
            if(visible(world,i))out.push_back(i);
        }
        // A reading can be reached from the explorer even if its analysis
        // did not create a direct link, including books with no term index.
        if(sourceOnly&&weight[2]&&attention>=100&&attention<world.count()
            &&world.ids.contains(world.dimensions[attention])){
            int target=world.id(world.dimensions[attention]);
            if(target!=focus&&find(out.begin(),out.end(),target)==out.end())out.insert(out.begin(),target);
        }
        if(world.terms.empty()||!weight[2])return out;
        int k=axis(world);
        bool source=world.dimension(focus)>=0||world.terms.contains(focus)||k>=100;
        if(!source&&k<0&&!world.aiViews.contains(world.obs[observer].name))return out;
        S owner;
        if(k>=100&&world.aiAxes.contains(world.dimensions[k]))owner=world.aiAxes.at(world.dimensions[k]).first;
        else if(world.terms.contains(focus))owner=world.terms.at(focus).source;
        vector<pair<float,int>> candidates;
        for(auto& [id,term]:world.terms){
            if(id==focus||!term.active||(!owner.empty()&&owner!=term.source))continue;
            candidates.emplace_back(relevance(world,id,observer),id);
        }
        if(candidates.empty())return out;
        sort(candidates.rbegin(),candidates.rend());
        vector<int> result;
        for(auto [score,id]:candidates){
            result.push_back(id);
            if(result.size()==7)break;
        }
        if(k>=100&&world.ids.contains(world.dimensions[k])){
            int target=world.id(world.dimensions[k]);
            if(target!=focus)result.push_back(target);
        }
        // Reserve the two-way conversation even when ranked terms fill the room.
        int person=world.id(L"You"),ai=world.id(L"AI");
        if(focus==ai||focus==person||find(out.begin(),out.end(),ai)!=out.end()){
            int peer=focus==ai?person:ai;
            if(visible(world,peer)&&find(result.begin(),result.end(),peer)==result.end())result.push_back(peer);
        }
        stable_sort(out.begin(),out.end(),[&](int a,int b){
            return world.dimension(a)>world.dimension(b);
        });
        for(int i:out)if(find(result.begin(),result.end(),i)==result.end()){
            result.push_back(i);
            if(result.size()>=10)break;
        }
        return result;
    }
    int theme(const World& world,int observer)const{
        const auto& o=world.obs[observer];
        float best=-1;
        int pick=focus;
        auto visiblePoints=neighbors(world,observer);
        if(!visiblePoints.empty()&&world.terms.contains(visiblePoints.front()))return visiblePoints.front();
        for(int i:visiblePoints){
            auto& n=world.nodes[i];
            float score=0;
            for(int k=0;k<world.count();k++)score+=o.gain[k]*weight[World::group(k)]*n.c[k]*(.9f/world.count());
            for(int j=0;j<int(o.subjects.size());j++){
                int subject=o.subjects[j];
                if(!visible(world,subject))continue;
                if(i==subject)score+=100.f+float(o.subjects.size()-j);
                else if(find(n.links.begin(),n.links.end(),subject)!=n.links.end())
                    score+=1.f/(1.f+.2f*j);
            }
            if(score>best){best=score;pick=i;}
        }
        return pick;
    }
    V direction(const World& world,int i,int observer,float t,int slot=-1)const{
        V delta=world.project(i,observer,page(),weight,t,pivots)-world.project(focus,observer,page(),weight,t,pivots);
        auto& links=world.nodes[focus].links;
        int j=int(find(links.begin(),links.end(),i)-links.begin());
        float az=j*6.2831853f/max(1.f,float(links.size()))+world.obs[observer].turn*.84f;
        float el=.72f*sinf(j*2.4f);
        float distance=2.7f;
        if(world.terms.contains(i)){
            // A stable spread keeps words with similar profiles individually reachable.
            auto& term=world.terms.at(i);
            float strength=relevance(world,i,observer);
            V meaning;
            for(auto [d,a]:term.affinity)
                meaning=meaning+World::basis(d,page())*(a*(.2f+world.obs[observer].gain[d]));
            if(slot<0){
                auto ids=neighbors(world,observer);
                slot=int(find(ids.begin(),ids.end(),i)-ids.begin());
            }
            constexpr float longitude[]={-.72f,.81f,-.36f,1.12f,-1.13f,.39f,2.66f};
            constexpr float latitude[]={.03f,-.33f,-.62f,.29f,.61f,-.75f,.05f};
            az=longitude[slot%7]+.27f*tanhf(meaning.x)+world.obs[observer].turn*.55f;
            el=latitude[slot%7]+.2f*tanhf(meaning.y);
            distance=4.1f-min(1.85f,.19f*strength);
        }else if(j==int(links.size()))az=i*2.4f;
        V base{sinf(az)*cosf(el),sinf(el),cosf(az)*cosf(el)};
        return orbit(base*distance+delta*(1.65f/(.7f+delta.length())));
    }
    V camera(V v)const{return (v-eye).rotate(-yaw,-pitch);}
    void face(V target){
        V v=target-eye;
        yaw=atan2f(v.x,v.z);
        pitch=-atan2f(v.y,hypotf(v.x,v.z));
    }
    void arrive(int i){
        focus=i;inside=true;eye={};yaw=pitch=0;zoom=1;
    }
    V point(const World& world,int i,int observer,float t)const{
        V p=world.project(i,observer,page(),weight,t,pivots)-world.project(focus,observer,page(),weight,t,pivots);
        float d=p.length();
        if(d>.0001f) p=p*((.58f+.53f*tanhf(d))/d);
        return p.rotate(yaw,pitch)-eye;
    }
};
void testWorld(World world){
    State s;
    s.focus=world.id(L"You");
    set<int> reached;
    vector<int> todo{s.focus};
    while(!todo.empty()){
        int i=todo.back();todo.pop_back();
        if(!reached.insert(i).second) continue;
        for(int j:world.nodes[i].links) todo.push_back(j);
    }
    check(reached.size()==world.nodes.size());
    int p=world.id(L"Drawing");
    auto pos=[&](int v,float t){return s.point(world,p,v,t);};
    check((pos(0,0)-pos(1,0)).length()>.001f);
    check((pos(0,0)-pos(0,.25f)).length()>.001f);
    check((pos(0,0)-pos(0,1)).length()<.001f);
    for(int k=0;k<100;k++){
        auto before=pos(0,0);
        auto original=world.nodes[p].c[k];
        world.nodes[p].c[k]+=.1f;
        check((before-pos(0,0)).length()>.00001f);
        world.nodes[p].c[k]=original;
    }
    for(auto& n:world.nodes)check(!n.inside.empty());
    State room=s;room.arrive(s.focus);
    for(int i:room.neighbors(world)){
        auto ray=room.direction(world,i,0,0);
        room.face(ray);
        V front=room.camera(ray);
        check(front.z>0 && hypotf(front.x,front.y)<.001f);
        room.yaw+=3.14159265f;room.pitch=-room.pitch;check(room.camera(ray).z<0);
        room.yaw+=3.14159265f;room.pitch=-room.pitch;check((room.camera(ray)-front).length()<.001f);
    }
    s.setWeight(world,0,0);
    V old=pos(0,0);
    for(int k=0;k<25;k++)world.nodes[p].c[k]+=5;
    check((old-pos(0,0)).length()==0);
    for(int i:s.neighbors(world)) check(world.nodes[i].group!=0);
    s.focus=world.id(L"Paper");
    s.setWeight(world,0,1);
    s.setWeight(world,1,0);s.setWeight(world,2,0);s.setWeight(world,3,0);
    check(s.neighbors(world).size()==3);
    s.focus=world.id(L"World");
    check(s.neighbors(world).size()==1);
    world.nodes[s.focus].links={world.id(L"Memory")};
    check(s.neighbors(world).empty());
    for(int mask=1;mask<16;mask++){
        s=State{};
        for(int g=0;g<4;g++) if(!(mask&(1<<g))) s.setWeight(world,g,0);
        check(s.weight[s.frame]>0 && s.visible(world,s.focus));
        for(int i:s.neighbors(world)) check(s.visible(world,i));
    }
}
