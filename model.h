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
#include <string>
#include <vector>

using namespace std;
using S = wstring;
using Channels = array<float,16>;
using Weights = array<float,4>;
inline constexpr auto groups = array{L"Physical",L"Somatic",L"Informational",L"Subjective"};
inline constexpr auto axes = array{
    L"Position",L"Extension",L"Depth",L"Time",
    L"Sensation",L"Intensity",L"Valence",L"Persistence",
    L"Association",L"Abstraction",L"Relevance",L"Certainty",
    L"Identity",L"Intention",L"Attention",L"Awareness"};
struct V {
    float x=0,y=0,z=0;
    V operator+(V b) const {return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b) const {return {x-b.x,y-b.y,z-b.z};}
    V operator*(float k) const {return {x*k,y*k,z*k};}
    float length() const {return sqrtf(x*x+y*y+z*z);}
    V rotate(float a,float b) const {
        float d=z*cosf(a)-x*sinf(a);
        return {x*cosf(a)+z*sinf(a), y*cosf(b)-d*sinf(b), d*cosf(b)+y*sinf(b)};
    }
};
struct Node {S name,note; int group; Channels c; vector<int> links;};
struct Observer {S name; Channels gain;};
inline void check(bool ok){if(!ok) throw runtime_error("Invalid universe or failed check");}
Channels decode(S s){
    check(s.size()==16);
    Channels c{};
    for(int i=0;i<16;++i){
        auto k=S(L"0123456789abcdef").find(s[i]);
        check(k<16);
        c[i]=float(k)/15;
    }
    return c;
}
struct World {
    vector<Node> nodes;
    vector<Observer> obs;
    map<S,int> ids;
    int id(const S& name)const{return ids.at(name);}
    void load(const filesystem::path& file){
        ifstream f(file,ios::binary);
        string s((istreambuf_iterator<char>(f)),{});
        auto json=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(s));
        for(auto v:json.GetNamedArray(L"observers")){
            auto j=v.GetObject();
            obs.push_back({j.GetNamedString(L"name").c_str(),decode(j.GetNamedString(L"gains").c_str())});
        }
        check(obs.size()>=2);
        vector<vector<S>> links;
        for(auto v:json.GetNamedArray(L"nodes")){
            auto j=v.GetObject();
            Node n{j.GetNamedString(L"name").c_str(),j.GetNamedString(L"note").c_str(),
                int(j.GetNamedNumber(L"group")),decode(j.GetNamedString(L"coords").c_str()),{}};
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
        id(L"William");
    }
    // Each frame contributes four unit directions. The fourth is oblique.
    static V basis(int axis,int frame){
        constexpr V unit[]={{1,0,0},{0,1,0},{0,0,1},{-.68f,.46f,-.57f}};
        int offset=(axis/4-frame+4)%4;
        return unit[axis%4].rotate(offset*1.37f,offset*.81f);
    }
    V project(int i,int view,int frame,const Weights& w,float t) const {
        V sum;
        for(int k=0;k<16;k++){
            if(w[k/4]==0) continue;
            float v=nodes[i].c[k]-.5f;
            // A deterministic illustrative history, independent of wall time.
            float phase=i*1.73f+k*2.3f;
            v+=.15f*(sinf(phase+t*6.283185f)-sinf(phase));
            float gain=obs[view].gain[k]*w[k/4]*(k/4==frame?1.55f:1);
            sum=sum+basis(k,frame)*(v*gain);
        }
        return sum;
    }
};
struct State {
    int focus=0,view=0,second=2,frame=0;
    bool compare=false;
    Weights weight={1,.8f,1,.75f};
    float time=0,yaw=.55f,pitch=.31f,zoom=1;
    V eye;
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
    vector<int> neighbors(const World& world) const {
        vector<int> out;
        for(int i:world.nodes[focus].links) if(visible(world,i)) out.push_back(i);
        return out;
    }
    V point(const World& world,int i,int observer,float t)const{
        V p=world.project(i,observer,frame,weight,t)-world.project(focus,observer,frame,weight,t);
        float d=p.length();
        if(d>.0001f) p=p*((.58f+.53f*tanhf(d))/d);
        return p.rotate(yaw,pitch)-eye;
    }
};
void testWorld(World world){
    State s;
    s.focus=world.id(L"William");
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
    s.setWeight(world,0,0);
    V old=pos(0,0);
    world.nodes[p].c[0]+=5;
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
