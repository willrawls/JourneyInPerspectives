#pragma once
#include "sources.h"

namespace analysis {
using namespace winrt::Windows::Data::Json;
inline int observer(const World& w,const S& name){
    for(int i=0;i<int(w.obs.size());i++)if(w.obs[i].name==World::keyName(name))return i;
    return -1;
}
inline JsonObject catalog(const World& w){
    JsonObject j;
    JsonArray points,dimensions,observers;
    for(auto& n:w.nodes)if(!w.terms.contains(w.id(n.name)))points.Append(JsonValue::CreateStringValue(n.name));
    for(auto& d:w.dimensions)dimensions.Append(JsonValue::CreateStringValue(d));
    for(auto& o:w.obs)if(!o.removed)observers.Append(JsonValue::CreateStringValue(o.display()));
    JsonObject links,subjects;
    auto names=[&](const vector<int>& ids){
        JsonArray result;
        for(int id:ids)if(!w.terms.contains(id))result.Append(JsonValue::CreateStringValue(w.nodes[id].name));
        return result;
    };
    for(auto& n:w.nodes)if(!w.terms.contains(w.id(n.name)))links.SetNamedValue(n.name,names(n.links));
    for(auto& o:w.obs)if(!o.removed)subjects.SetNamedValue(o.display(),names(o.subjects));
    j.SetNamedValue(L"connections",links);
    j.SetNamedValue(L"observerSubjects",subjects);
    j.SetNamedValue(L"points",points);
    j.SetNamedValue(L"dimensions",dimensions);
    j.SetNamedValue(L"observers",observers);
    return j;
}
// Keep term identities stable for saved viewpoints and subsequent readings.
inline void attachTerms(World& w,const JsonObject& record){
    if(!record.HasKey(L"terms"))return;
    S owner=record.GetNamedString(L"collection").c_str();
    for(auto& [id,t]:w.terms)if(t.source==owner)t.active=false;
    for(auto value:record.GetNamedArray(L"terms")){
        auto item=value.GetObject();
        S word=item.GetNamedString(L"term").c_str();
        World::Term t{owner,word,int(item.GetNamedNumber(L"count"))};
        check(t.count>=0);
        if(item.HasKey(L"near"))for(auto pair:item.GetNamedObject(L"near"))
            t.nearby[pair.Key().c_str()]=float(pair.Value().GetNumber());
        auto affinities=item.GetNamedObject(L"weights");
        vector<pair<float,int>> ranked;
        for(auto pair:affinities){
            S name=pair.Key().c_str();
            float a=float(pair.Value().GetNumber());
            if(!(a>0&&a<=1))continue;
            if(w.aiAxes.contains(name)){
                auto& [book,d]=w.aiAxes.at(name);
                if(book!=owner)continue;
                t.affinity[d]=a;
                ranked.emplace_back(a,w.id(name));
            }else t.readings[name]=a;
        }
        if(ranked.empty()||word.empty()||word.size()>48)continue;
        sort(ranked.rbegin(),ranked.rend());
        S name=owner+L" / "+word;
        auto [it,added]=w.termIds.emplace(make_pair(owner,word),int(w.nodes.size()));
        int id=it->second;
        if(added){
            check(w.ids.emplace(name,id).second);
            w.nodes.emplace_back();
        }
        S citation=item.GetNamedString(L"passage").c_str();
        S note=owner+L"  ·  "+to_wstring(t.count)+L" occurrences  ·  "+citation;
        S quote=item.GetNamedString(L"quote").c_str();
        Node n{name,note,quote,2,Channels(w.count(),.5f),{},w.nodes[ranked.front().second].art};
        float total=0;
        for(auto [score,axis]:ranked){
            total+=score;
            for(int k=0;k<100;k++)n.c[k]+=score*(w.nodes[axis].c[k]-.5f);
            n.c[w.dimension(axis)]=.5f+.5f*score;
            if(n.links.size()<3)n.links.push_back(axis);
        }
        for(int k=0;k<100;k++)n.c[k]=.5f+(n.c[k]-.5f)/total;
        w.nodes[id]=move(n);
        w.terms[id]=move(t);
    }
}
struct Entry{int point,dimension,view;};
inline Entry apply(World& w,const JsonObject& record){
    S owner=record.GetNamedString(L"collection").c_str();
    auto graph=record.GetNamedObject(L"analysis");
    auto fields=graph.GetNamedArray(L"axes"),views=graph.GetNamedArray(L"views");
    check(!owner.empty()&&fields.Size()&&views.Size()&&fields.Size()<=32&&views.Size()<=32);
    auto evidence=[](const JsonObject& object){
        S quote=object.GetNamedString(L"quote",L"").c_str();
        if(quote.empty())return S{};
        return L"“"+quote+L"”     ·     "+S(object.GetNamedString(L"passage",L"").c_str());
    };
    vector<pair<int,int>> ids;
    set<S> seen;
    for(auto value:fields){
        auto a=value.GetObject();
        S name=a.GetNamedString(L"name").c_str();
        check(!name.empty()&&name.size()<=64&&seen.insert(name).second);
        if(!w.aiAxes.contains(name)){
            check(!w.ids.contains(name)&&find(w.dimensions.begin(),w.dimensions.end(),name)==w.dimensions.end());
            w.aiAxes[name]={owner,w.count()};
            w.dimensions.push_back(name);
            w.ids[name]=int(w.nodes.size());
            w.nodes.push_back({name,L"",L"",2,{},{}});
        }
        auto [source,d]=w.aiAxes.at(name);
        check(source==owner);
        ids.push_back({w.id(name),d});
    }
    for(auto& n:w.nodes)n.c.resize(w.count(),.5f);
    for(auto& o:w.obs)o.gain.resize(w.count(),.15f);
    // Remove only relations created by this collection. Other sources may
    // have attached their own points to these names since the last pass.
    auto& edges=w.aiEdges[owner];
    for(auto [i,j]:edges){
        erase(w.nodes[i].links,j);
        erase(w.nodes[j].links,i);
    }
    edges.clear();
    for(auto [i,d]:ids){
        for(auto& n:w.nodes)n.c[d]=.5f;
        w.nodes[i].c[d]=1;
    }
    for(unsigned index=0;index<fields.Size();++index){
        auto [i,d]=ids[index];
        auto a=fields.GetObjectAt(index);
        auto& n=w.nodes[i];
        n.inside=a.GetNamedString(L"meaning").c_str();
        n.note=owner+L"  /  "+S(a.GetNamedString(L"related").c_str());
        S related=a.GetNamedString(L"related").c_str();
        auto it=find(w.dimensions.begin(),w.dimensions.end(),related);
        check(it!=w.dimensions.end());
        int k=int(it-w.dimensions.begin());
        auto& reasons=w.axisReasons[n.name];
        reasons.clear();
        if(w.aiAxes.contains(related))reasons[related]=L"The analysis identifies this as a related dimension.";
        S body=n.inside+L"\n";
        int primary=-1;
        for(auto link:a.GetNamedArray(L"links")){
            int j=w.id(link.GetObject().GetNamedString(L"target").c_str());
            check(i!=j);
            if(w.aiAxes.contains(w.nodes[j].name))
                reasons[w.nodes[j].name]=link.GetObject().GetNamedString(L"why",L"").c_str();
            body+=L"\n"+w.title(j)+L"    "+S(link.GetObject().GetNamedString(L"why",L"").c_str());
            if(primary<0&&!seen.contains(w.nodes[j].name))primary=j;
            if(find(n.links.begin(),n.links.end(),j)==n.links.end()){
                n.links.push_back(j);w.nodes[j].links.push_back(i);
                edges.emplace_back(i,j);
            }
            w.nodes[j].c[d]=.88f;
        }
        w.remember({n.name,owner,body,evidence(a),-1,i});
        check(primary>=0);
        auto& base=w.nodes[primary];
        n.art=base.art;
        for(int h=0;h<100;h++)n.c[h]=base.c[h];
        n.c[k]=1;
        for(auto& o:w.obs)if(find(o.emphasis.begin(),o.emphasis.end(),d)==o.emphasis.end())o.gain[d]=.2f+.65f*o.gain[k];
    }
    int first=-1;
    for(auto value:views){
        auto v=value.GetObject();
        S name=v.GetNamedString(L"name").c_str();
        check(!name.empty()&&seen.insert(name).second);
        S parentTitle=v.GetNamedString(L"base").c_str();
        int base=observer(w,parentTitle);
        for(int i=0;i<int(w.obs.size());i++)
            if(!w.obs[i].removed&&w.obs[i].display()==parentTitle){base=i;break;}
        check(base>=0);
        w.viewParents[name]=w.obs[base].name;
        vector<int> subjects;
        for(auto t:v.GetNamedArray(L"subjects"))subjects.push_back(w.id(t.GetString().c_str()));
        int id=observer(w,name);
        if(id>=0)check(w.aiViews.at(name)==owner);
        w.addObserver(name,base,subjects);
        auto& o=w.obs.back();
        for(int j:subjects){
            auto it=w.aiAxes.find(w.nodes[j].name);
            if(it!=w.aiAxes.end())o.gain[it->second.second]=1;
        }
        if(id>=0){w.obs[id]=o;w.obs.pop_back();}
        else{id=int(w.obs.size())-1;w.aiViews[name]=owner;}
        S body=v.GetNamedString(L"reading",L"").c_str();
        body+=L"\n\nThrough "+w.obs[base].name+L"     /     ";
        for(int target:subjects)body+=w.title(target)+L"   ";
        w.remember({name,owner,body,evidence(v),id,-1});
        if(first<0)first=id;
    }
    attachTerms(w,record);
    return {ids.front().first,ids.front().second,first};
}

inline void test(World w){
    auto sample=JsonObject::Parse(LR"({
        "collection":"Demo","analysis":{
        "axes":[{"name":"Afterimage","meaning":"Duration after contact","related":"Time",
                 "links":[{"target":"Paper"},{"target":"Grip"}]},
                {"name":"Grip","meaning":"Effort of holding","related":"Touch",
                 "links":[{"target":"Hand"},{"target":"Afterimage"}]}],
        "views":[{"name":"Witness","base":"Echo","subjects":["Afterimage","Paper"]}]}})");
    auto first=apply(w,sample);
    check(w.count()==102&&w.obs.size()==11&&w.obs[first.view].gain[first.dimension]==1);
    auto other=sources::record(L"Residue | Afterimage on Paper",L"Witness",L"Paper");
    sources::apply(w,other);
    auto a=sample.GetNamedObject(L"analysis").GetNamedArray(L"axes").GetObjectAt(0);
    a.GetNamedArray(L"links").GetObjectAt(0).SetNamedValue(L"target",JsonValue::CreateStringValue(L"Trace"));
    auto next=apply(w,sample);
    auto linked=[&](int i,int j){auto& list=w.nodes[i].links;return find(list.begin(),list.end(),j)!=list.end();};
    check(next.point==first.point&&first.view==next.view&&next.dimension==first.dimension);
    check(!linked(w.id(L"Paper"),first.point)&&linked(first.point,w.id(L"Trace")));
    check(linked(first.point,w.id(L"Residue"))&&linked(first.point,w.id(L"Grip")));
    check(w.count()==103&&w.obs.size()==12);
    auto terms=JsonObject::Parse(LR"({"collection":"Demo","terms":[
        {"term":"imprint","count":4,"quote":"the imprint remains","passage":"1.1",
         "weights":{"Afterimage":1,"Grip":0.1}},
        {"term":"tension","count":4,"quote":"the tension eases","passage":"1.2",
         "weights":{"Afterimage":0.1,"Grip":1,"Witness":1}}
    ]})");
    attachTerms(w,terms);attachTerms(w,terms);
    State s;s.arrive(first.point);s.attention=first.dimension;
    int imprint=w.id(L"Demo / imprint"),b=w.id(L"Demo / tension");
    check(w.terms.size()==2&&s.neighbors(w).front()==imprint);
    auto strong=s.linkWidths(w,imprint,first.point,first.view);
    auto weak=s.linkWidths(w,b,first.point,first.view);
    check(strong.first>weak.first&&strong.second>weak.second);
    auto widths=s.linkWidths(w,first.point,w.id(L"Grip"),first.view);
    auto reverse=s.linkWidths(w,w.id(L"Grip"),first.point,first.view);
    check(widths.first==reverse.second&&widths.second==reverse.first);
    check(State::stroke(0)<State::stroke(.5f)&&State::stroke(.5f)<State::stroke(1));
    auto before=s.direction(w,imprint,0,0);
    s.pivots[first.dimension]=.75f;
    check((before-s.direction(w,imprint,0,0)).length()>.05f);
    s.attention=first.dimension+1;check(s.neighbors(w).front()==b);
    w.addObserver(L"Reader",0,{imprint});
    check(s.neighbors(w,int(w.obs.size())-1).front()==imprint);
    s.setWeight(w,2,0);
    for(int i:s.neighbors(w))check(!w.terms.contains(i));
}
}
