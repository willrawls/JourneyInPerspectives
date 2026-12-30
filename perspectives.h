#pragma once
#include "panorama.h"
#include "analysis.h"
#include <random>
#include <numeric>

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
    vector<int> topics,chosenAxes;
    bool axisMode=false;
    void randomAxes(const World& w,int count){
        check(count>=5&&count<=12&&count<=w.count());
        static mt19937 rng(random_device{}());
        vector<int> pool(w.count());
        iota(pool.begin(),pool.end(),0);
        shuffle(pool.begin(),pool.end(),rng);
        pool.resize(count);
        sort(pool.begin(),pool.end());
        topics.clear();chosenAxes=move(pool);
        axisMode=true;cursor=chosenAxes.front();message.clear();
    }
    int cursor=0;
    int editing=-1,selectionPage=0;
    bool editSecond=false;
    bool uniqueName(const World& w,const S& name,int except=-1)const{
        if(name==L"William"||sources::trim(name).empty())return false;
        for(int i=0;i<int(w.obs.size());++i)
            if(i!=except&&!w.obs[i].removed&&!_wcsicmp(name.c_str(),w.obs[i].display().c_str()))return false;
        return true;
    }
    // Edits append to the same journal. Later subjects may not have existed at creation.
    int applyProfile(World& w,const winrt::Windows::Data::Json::JsonObject& j){
        bool update=j.HasKey(L"updateObserver");
        S key=j.GetNamedString(update?L"updateObserver":L"name").c_str();
        int id=analysis::observer(w,key);
        check(update?(id>=0&&w.obs[id].editable()):id<0);
        if(update&&j.GetNamedBoolean(L"deleted",false)){
            w.obs[id].removed=true;
            return id;
        }
        S label=j.GetNamedString(L"display",key).c_str();
        check(uniqueName(w,label,id));
        int parent=update?w.obs[id].customBase:analysis::observer(w,j.GetNamedString(L"base").c_str());
        check(parent>=0);
        vector<int> ids,emphasis;
        for(auto v:j.GetNamedArray(L"subjects"))ids.push_back(w.id(v.GetString().c_str()));
        if(j.HasKey(L"axes"))for(auto item:j.GetNamedArray(L"axes")){
            S axis=item.GetString().c_str();
            auto found=find(w.dimensions.begin(),w.dimensions.end(),axis);
            check(found!=w.dimensions.end());
            int k=int(found-w.dimensions.begin());
            check(find(emphasis.begin(),emphasis.end(),k)==emphasis.end());
            emphasis.push_back(k);
        }
        check(!ids.empty()||!emphasis.empty());
        w.addObserver(key,parent,ids,emphasis);
        auto& profile=w.obs.back();
        profile.customBase=parent;profile.caption=label;
        if(!update)return int(w.obs.size())-1;
        w.obs[id]=move(profile);w.obs.pop_back();
        return id;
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
                applyProfile(w,j);
            }catch(const winrt::hresult_error&){if(strict)throw;continue;}
            catch(const out_of_range&){if(strict)throw;continue;}
            catch(const CheckFailure&){if(strict)throw;continue;}
        }
    }
    bool appendProfile(World& w,const filesystem::path& file,const winrt::Windows::Data::Json::JsonObject& j){
        World next=w;
        applyProfile(next,j);
        ofstream output(file,ios::app);
        output<<winrt::to_string(j.Stringify())<<'\n';
        output.close();
        if(!output){message=L"Could not save this change on the device.";return false;}
        w=move(next);
        return true;
    }
    bool removeObserver(World& w,int id,const filesystem::path& file){
        if(!w.obs.at(id).editable())return false;
        using namespace winrt::Windows::Data::Json;
        JsonObject j;
        j.SetNamedValue(L"updateObserver",JsonValue::CreateStringValue(w.obs[id].name));
        j.SetNamedValue(L"deleted",JsonValue::CreateBooleanValue(true));
        return appendProfile(w,file,j);
    }
    bool createObserver(World& w,int base,const filesystem::path& file){
        if(!uniqueName(w,draft,editing)){message=L"Choose a new name.";return false;}
        if(topics.empty()&&chosenAxes.empty()){message=L"Choose a subject or axis first.";return false;}
        using namespace winrt::Windows::Data::Json;
        JsonObject j;JsonArray subjects;
        for(int id:topics)subjects.Append(JsonValue::CreateStringValue(w.nodes[id].name));
        if(editing>=0){
            j.SetNamedValue(L"updateObserver",JsonValue::CreateStringValue(w.obs[editing].name));
            j.SetNamedValue(L"display",JsonValue::CreateStringValue(draft));
        }else{
            S key=draft;
            for(int i=2;analysis::observer(w,key)>=0;i++)key=draft+L" #"+to_wstring(i);
            j.SetNamedValue(L"name",JsonValue::CreateStringValue(key));
            if(key!=draft)j.SetNamedValue(L"display",JsonValue::CreateStringValue(draft));
            j.SetNamedValue(L"base",JsonValue::CreateStringValue(w.obs[base].name));
        }
        j.SetNamedValue(L"subjects",subjects);
        if(!chosenAxes.empty()){
            JsonArray dimensions;
            for(int k:chosenAxes)dimensions.Append(JsonValue::CreateStringValue(w.dimensions.at(k)));
            j.SetNamedValue(L"axes",dimensions);
        }
        return appendProfile(w,file,j);
    }
    void toggleChoice(int id){
        auto& choices=axisMode?chosenAxes:topics;
        auto it=find(choices.begin(),choices.end(),id);
        if(it==choices.end())choices.push_back(id);else choices.erase(it);
        message.clear();
    }
};
