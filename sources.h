#pragma once
#include "model.h"
#include <sstream>
#include <cwctype>

namespace sources {
using namespace winrt::Windows::Data::Json;
inline S words(S text){
    for(auto& c:text)c=iswalnum(c)||c>=128?towlower(c):L' ';
    return L" "+text+L" ";
}
inline S trim(const S& text){
    auto a=text.find_first_not_of(L" \r\t\ufeff");
    return a==S::npos?S{}:text.substr(a,text.find_last_not_of(L" \r\t")-a+1);
}
inline JsonObject record(const S& text,const S& parent,const S& anchor){
    JsonObject j;
    j.SetNamedValue(L"explorerKey",JsonValue::CreateStringValue(L"You"));
    j.SetNamedValue(L"source",JsonValue::CreateStringValue(text));
    j.SetNamedValue(L"base",JsonValue::CreateStringValue(parent));
    j.SetNamedValue(L"anchor",JsonValue::CreateStringValue(anchor));
    return j;
}
// Apply to a working copy. Allocate all names before resolving forward references.
inline int apply(World& w,const JsonObject& j,JsonArray* publication=nullptr){
    int anchor=w.id(j.GetNamedString(L"anchor").c_str());
    S base=j.GetNamedString(L"base").c_str();
    auto parent=find_if(w.obs.begin(),w.obs.end(),[&](auto& o){return o.name==World::keyName(base);});
    check(parent!=w.obs.end());
    int view=int(parent-w.obs.begin()),first=int(w.nodes.size()),axis=w.count();
    bool shared=j.HasKey(L"observations");
    S text;
    if(shared){
        for(auto row:j.GetNamedArray(L"observations")){
            auto item=row.GetObject();
            text+=S(item.GetNamedString(L"title").c_str())+L"|"+item.GetNamedString(L"description").c_str()+L"\n";
        }
    }else text=j.GetNamedString(L"source").c_str();
    wistringstream input(text);
    S line;
    vector<S> texts;
    while(getline(input,line)){
        line=trim(line);
        if(line.empty())continue;
        check(texts.size()<128&&line.size()<=2048);
        auto bar=line.find(L'|');
        S title=trim(line.substr(0,bar)),body=bar==S::npos?line:trim(line.substr(bar+1));
        check(!title.empty()&&!body.empty());
        title=trim(title.substr(0,20));
        S name=title;
        for(int n=2;;++n){
            auto same=[&](const S& a){return _wcsicmp(a.c_str(),name.c_str())==0;};
            if(name!=L"William"&&none_of(w.nodes.begin(),w.nodes.end(),[&](auto& a){return same(a.name);})&&
               none_of(w.obs.begin(),w.obs.end(),[&](auto& a){return same(a.name);})&&
               none_of(w.dimensions.begin(),w.dimensions.end(),same))break;
            name=title.substr(0,15)+L" "+to_wstring(n);
        }
        w.ids.emplace(name,int(w.nodes.size()));
        w.nodes.push_back({name,body.substr(0,90),body,2,w.nodes[anchor].c,{},w.nodes[anchor].art});
        w.dimensions.push_back(name);
        texts.push_back(words(line));
    }
    check(!texts.empty());
    int total=int(w.nodes.size());
    for(auto& n:w.nodes)n.c.resize(w.count(),.5f);
    JsonArray published;
    for(int i=first;i<total;i++){
        auto& node=w.nodes[i];
        set<S> named;
        if(shared)for(auto tag:j.GetNamedArray(L"observations").GetObjectAt(i-first).GetNamedArray(L"mentions"))
            named.insert(tag.GetString().c_str());
        auto mentions=[&](const S& name){
            if(shared)return named.contains(name);
            bool found=texts[i-first].find(words(name))!=S::npos;
            if(found&&publication)named.insert(name);
            return found;
        };
        auto link=[&](int k){
            if(k==i||find(node.links.begin(),node.links.end(),k)!=node.links.end())return;
            node.links.push_back(k);
            w.nodes[k].links.push_back(i);
        };
        for(int k=0;k<total;k++){
            const auto& name=w.nodes[k].name;
            if(name==L"You"){
                if(mentions(j.HasKey(L"explorerKey")?L"You":L"William"))link(k);
            }else if(mentions(name))link(k);
        }
        link(anchor);
        int primary=node.links.front();
        for(int k:node.links)if(k<first){primary=k;break;}
        node.art=w.nodes[primary].art;
        for(int k=0;k<axis;k++){
            node.c[k]=.5f*(w.nodes[anchor].c[k]+w.nodes[primary].c[k]);
            if(mentions(w.dimensions[k]))node.c[k]=1;
        }
        if(publication){
            JsonObject item;JsonArray tags;
            for(auto& tag:named)tags.Append(JsonValue::CreateStringValue(tag));
            item.SetNamedValue(L"title",JsonValue::CreateStringValue(node.name));
            item.SetNamedValue(L"mentions",tags);
            published.Append(item);
        }
    }
    if(publication)publication->Append(published);
    // Shared subjects connect observations even when neither names the other.
    for(int i=first;i<total;i++){
        auto& n=w.nodes[i];
        for(int k=first;k<i;k++){
            auto& other=w.nodes[k].links;
            if(find(n.links.begin(),n.links.end(),k)!=n.links.end())continue;
            for(int a:n.links)if(a<first&&a!=anchor&&find(other.begin(),other.end(),a)!=other.end()){
                other.push_back(i);n.links.push_back(k);break;
            }
        }
        int d=axis+i-first;
        n.c[d]=1;
        for(int a:n.links)w.nodes[a].c[d]=.8f;
        for(auto& o:w.obs){
            float affinity=.15f;
            for(int a:o.subjects)if(w.nodes[a].c[d]>.5f)affinity=.85f;
            o.gain.push_back(affinity);
        }
    }
    for(int i=first;i<total;i++){
        auto topics=w.nodes[i].links;
        topics.push_back(i);
        w.addObserver(w.nodes[i].name,view,topics);
        w.obs.back().gain[axis+i-first]=1;
    }
    return first;
}
}
