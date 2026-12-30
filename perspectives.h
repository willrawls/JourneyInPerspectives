#pragma once
#include "panorama.h"
#include "analysis.h"

// Private observer definitions reference stable names, never temporary menu rows.
struct Perspectives:Panorama {
    S draft,message;
    analysis::Entry latest{-1,-1,-1};
    map<S,analysis::Entry> collections;
    S activeCollection;
    void activateCollection(const S& name,analysis::Entry entry){
        collections[name]=entry;
        activeCollection=name;
        latest=entry;
    }
    vector<int> topics;
    int cursor=0;
    bool uniqueName(const World& w,const S& name)const{
        return name!=L"William"&&name.find_first_not_of(L" ")!=S::npos&&none_of(w.obs.begin(),w.obs.end(),
            [&](auto& o){return _wcsicmp(name.c_str(),o.name.c_str())==0;});
    }
    void loadObservers(World& w,const filesystem::path& path,bool strict=false,winrt::Windows::Data::Json::JsonArray* publication=nullptr){
        ifstream input(path);
        string row;
        while(getline(input,row)){
            try{
                using namespace winrt::Windows::Data::Json;
                auto j=JsonObject::Parse(winrt::to_hstring(row));
                if(j.HasKey(L"analysis")){
                    World next=w;
                    auto entry=analysis::apply(next,j);
                    if(!publication)activateCollection(j.GetNamedString(L"collection").c_str(),entry);
                    w=move(next);continue;
                }
                if(j.HasKey(L"terms")){
                    World next=w;
                    analysis::attachTerms(next,j);
                    w=move(next);continue;
                }
                if(j.HasKey(L"source")||j.HasKey(L"observations")){
                    World next=w;
                    sources::apply(next,j,publication);
                    w=move(next);continue;
                }
                S parent=j.GetNamedString(L"base").c_str(),name=j.GetNamedString(L"name").c_str();
                auto it=find_if(w.obs.begin(),w.obs.end(),[&](auto& o){return o.name==World::keyName(parent);});
                if(it==w.obs.end()||!uniqueName(w,name)){check(!strict);continue;}
                vector<int> ids;
                for(auto v:j.GetNamedArray(L"subjects"))ids.push_back(w.id(v.GetString().c_str()));
                check(!strict||!ids.empty());
                if(!ids.empty())w.addObserver(name,int(it-w.obs.begin()),ids);
            }catch(const winrt::hresult_error&){if(strict)throw;continue;}
            catch(const out_of_range&){if(strict)throw;continue;}
            catch(const CheckFailure&){if(strict)throw;continue;}
        }
    }
    bool createObserver(World& w,int base,const filesystem::path& file){
        if(!uniqueName(w,draft)){message=L"Choose a new name.";return false;}
        if(topics.empty()){message=L"Select at least one subject with Tab.";return false;}
        using namespace winrt::Windows::Data::Json;
        JsonObject j;JsonArray subjects;
        for(int id:topics)subjects.Append(JsonValue::CreateStringValue(w.nodes[id].name));
        j.SetNamedValue(L"name",JsonValue::CreateStringValue(draft));
        j.SetNamedValue(L"base",JsonValue::CreateStringValue(w.obs[base].name));
        j.SetNamedValue(L"subjects",subjects);
        ofstream output(file,ios::app);
        output<<winrt::to_string(j.Stringify())<<'\n';
        output.flush();
        if(!output){message=L"Could not save this perspective on the device.";return false;}
        w.addObserver(draft,base,topics);return true;
    }
    void chooseSubject(int id){
        auto it=find(topics.begin(),topics.end(),id);
        if(it==topics.end())topics.push_back(id);else topics.erase(it);
        message.clear();
    }
    void editor(const World& w,int base){
        float x=W/2-262,y=H/2-246;
        box({0,0,W,H},0x01040b,0,.79f);
        box({x,y,x+524,y+492},card,12);outline({x,y,x+524,y+492},edge,12);
        auto row=[&](float top,float height=30){return R{x+24,y+top,x+500,y+top+height};};
        label(L"New perspective",row(16,40),23,white,true);
        label(L"Inherit from "+w.observerTitle(base)+L" and emphasize the subjects below.",row(56),14,dim);
        box(row(96,40),0x060e19,6);outline(row(96,40),sky,6);
        label(draft.empty()?L"   Type a name":L"   "+draft+L"│",row(96,40),16,draft.empty()?dim:white);
        label(L"↑ ↓   Browse all points       Tab   Add or remove a subject",row(147),14,sky);
        int count=int(w.nodes.size());
        for(int j=-2;j<=2;j++){
            int i=(cursor+j+count)%count;
            auto r=row(246+32.f*j);
            bool on=find(topics.begin(),topics.end(),i)!=topics.end();
            if(!j)box(r,0x203751,4);
            label((on?L"   ✓   ":L"   ·    ")+w.title(i),r,15,on?gold:white,!j);
        }
        S list=L"Linked subjects   ";
        for(int id:topics){if(list.size()>100){list+=L"…";break;}list+=w.title(id)+L"   ";}
        label(list,row(355,58),14,gold,false,false,true);
        label(message,row(411),14,0xff987f);
        label(L"Enter   Save and switch       Esc   Cancel",row(447),15,white,true);
    }
};
