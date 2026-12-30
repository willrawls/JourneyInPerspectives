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
                vector<int> emphasis;
                if(j.HasKey(L"axes"))for(auto item:j.GetNamedArray(L"axes")){
                    S axis=item.GetString().c_str();
                    auto found=find(w.dimensions.begin(),w.dimensions.end(),axis);
                    check(found!=w.dimensions.end());
                    int index=int(found-w.dimensions.begin());
                    check(find(emphasis.begin(),emphasis.end(),index)==emphasis.end());
                    emphasis.push_back(index);
                }
                check(!ids.empty()||!emphasis.empty());
                w.addObserver(name,int(it-w.obs.begin()),ids,emphasis);
            }catch(const winrt::hresult_error&){if(strict)throw;continue;}
            catch(const out_of_range&){if(strict)throw;continue;}
            catch(const CheckFailure&){if(strict)throw;continue;}
        }
    }
    bool createObserver(World& w,int base,const filesystem::path& file){
        if(!uniqueName(w,draft)){message=L"Choose a new name.";return false;}
        if(topics.empty()&&chosenAxes.empty()){message=L"Choose a subject or axis first.";return false;}
        using namespace winrt::Windows::Data::Json;
        JsonObject j;JsonArray subjects;
        for(int id:topics)subjects.Append(JsonValue::CreateStringValue(w.nodes[id].name));
        j.SetNamedValue(L"name",JsonValue::CreateStringValue(draft));
        j.SetNamedValue(L"base",JsonValue::CreateStringValue(w.obs[base].name));
        j.SetNamedValue(L"subjects",subjects);
        if(!chosenAxes.empty()){
            JsonArray dimensions;
            for(int k:chosenAxes)dimensions.Append(JsonValue::CreateStringValue(w.dimensions.at(k)));
            j.SetNamedValue(L"axes",dimensions);
        }
        ofstream output(file,ios::app);
        output<<winrt::to_string(j.Stringify())<<'\n';
        output.flush();
        if(!output){message=L"Could not save this perspective on the device.";return false;}
        w.addObserver(draft,base,topics,chosenAxes);return true;
    }
    void toggleChoice(int id){
        auto& choices=axisMode?chosenAxes:topics;
        auto it=find(choices.begin(),choices.end(),id);
        if(it==choices.end())choices.push_back(id);else choices.erase(it);
        message.clear();
    }
};
