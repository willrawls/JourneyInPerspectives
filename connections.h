#pragma once
#include "cruise.h"

// Compare only explicit analysis links, inherited viewpoints and exact term matches.
struct Connections: Cruise {
    struct Pair { World::Reading left,right; S reason; };
    array<vector<Pair>,3> pairs;
    int kind=0,index=0,side=0;
    void collectPairs(const World& w){
        pairs={};kind=index=side=0;
        map<S,World::Reading> entries;
        for(auto& r:w.readings)if(!w.terms.contains(r.point))entries[r.name]=r;
        for(auto& [from,links]:w.axisReasons)for(auto& [to,reason]:links){
            if(!entries.contains(from)||!entries.contains(to))continue;
            auto a=entries.at(from),b=entries.at(to);
            if(a.owner==b.owner)continue;
            a.body=w.nodes[a.point].inside;b.body=w.nodes[b.point].inside;
            pairs[0].push_back({a,b,reason});
        }
        for(auto& [from,to]:w.viewParents){
            if(!entries.contains(from)||!entries.contains(to))continue;
            auto a=entries.at(from),b=entries.at(to);
            if(a.owner==b.owner)continue;
            a.body.resize(min(a.body.size(),a.body.find(L"\n\nThrough ")));
            b.body.resize(min(b.body.size(),b.body.find(L"\n\nThrough ")));
            pairs[1].push_back({a,b,a.name+L" inherits its starting perspective from "+b.name+L". Compare how they approach the two books."});
        }
        map<S,vector<int>> byWord;
        for(auto& [id,t]:w.terms)if(t.active)byWord[t.word].push_back(id);
        auto term=[&](int id){
            auto& t=w.terms.at(id);
            vector<pair<float,int>> order;
            for(auto [k,a]:t.affinity)order.emplace_back(a,k);
            sort(order.rbegin(),order.rend());
            S body=to_wstring(t.count)+L" occurrences\n\nStrongest associations";
            for(int i=0;i<min(3,int(order.size()));i++)
                body+=L"\n"+w.dimensions[order[i].second]+L"    "+to_wstring(lround(order[i].first*100))+L"%";
            if(!t.readings.empty()){
                auto strongest=max_element(t.readings.begin(),t.readings.end(),[](auto& a,auto& b){return a.second<b.second;});
                if(strongest->second>0)body+=L"\n\nPerspective    "+strongest->first;
            }
            return World::Reading{t.word,t.source,body,w.nodes[id].inside,-1,id};
        };
        for(auto& [word,ids]:byWord)for(size_t i=1;i<ids.size();i++)for(size_t j=0;j<i;j++)
            pairs[2].push_back({term(ids[i]),term(ids[j]),L"Same wording in both indexes. Scores show association relative to the strongest term per axis within each book."});
        for(int i=0;i<3;i++)if(!pairs[i].empty()){kind=i;break;}
    }
    void compareBooks(){
        float x=(W-914)/2,y=(H-600)/2;
        box({0,0,W,H},0x020509,0,.9f);
        box({x,y,x+914,y+600},card,16);
        auto row=[&](float top,float height){return R{x+25,y+top,x+889,y+top+height};};
        label(L"Across books",row(12,42),24,white,true);
        const S titles[]={L"Dimensions",L"Perspectives",L"Shared terms"};
        for(int j=0;j<3;j++){
            float left=x+26+j*288.f;
            R tab{left,y+63,left+276,y+99};
            if(kind==j)box(tab,0x244162,6);
            label(titles[j]+L"   "+to_wstring(pairs[j].size()),tab,15,j==kind?gold:dim,true,true);
        }
        auto& list=pairs[kind];
        if(list.empty())label(L"No matches in this category. Use Tab to check the next one.",row(218,60),17,dim,false,true);
        else{
            auto& pair=list[index];
            label(to_wstring(index+1)+L" / "+to_wstring(list.size())+L"     "+pair.reason,row(116,60),15,white,false,false,true);
            for(int j=0;j<2;j++){
                const auto& r=j?pair.right:pair.left;
                float l=x+24+438*j;
                R panel{l,y+180,l+426,y+542};
                box(panel,0x091625,10);outline(panel,side==j?sky:edge,10);
                auto field=[&](float t,float h){return R{l+16,y+t,l+410,y+t+h};};
                label(r.owner,field(189,25),13,sky,true);
                label(r.name,field(216,31),19,white,true);
                label(r.body,field(254,179),14,white,false,false,true);
                label(r.evidence,field(439,96),14,gold,false,false,true);
            }
        }
        label(L"Tab   Category       ↑ ↓   Browse       ← →   Pick side       Enter   Explore       Esc   Close",row(549,38),15,sky,true,true);
    }
};
