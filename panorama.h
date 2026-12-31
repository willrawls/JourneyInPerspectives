#pragma once
#include "immersion.h"

struct Panorama:Immersion {
    struct SkyPoint {P p; int id; bool offscreen;};
    // Wide-angle lens. Keep rear targets at the edge as directional markers.
    static P screen(R r,P center,V v,float zoom,bool& offscreen,bool marker=true){
        float d=hypotf(v.x,v.y);
        float angle=atan2f(d,v.z);
        float dx=d>.00001f?v.x/d:1,dy=d>.00001f?-v.y/d:0;
        float radius=min(r.bottom-r.top,r.right-r.left)*.46f*zoom*angle;
        if(!marker){
            offscreen=angle>2.85f;
            return {center.x+radius*dx,center.y+radius*dy};
        }
        float edgeX=dx>0?r.right-center.x:center.x-r.left;
        float edgeY=dy>0?r.bottom-center.y:center.y-r.top;
        float limit=min((edgeX-26)/max(.0001f,fabsf(dx)),(edgeY-52)/max(.0001f,fabsf(dy)));
        offscreen=radius>limit||angle>1.94f;
        float dist=offscreen?limit:radius;
        return {center.x+dist*dx,center.y+dist*dy};
    }
    static P centerOf(R r){return {(r.left+r.right)*.5f,r.top+(r.bottom-r.top)*.47f};}
    P anchorFor(const World& world,const State& s,R r,int observer,int id){
        bool offscreen;
        return screen(r,centerOf(r),s.camera(s.direction(world,id,observer,s.time)),s.zoom,offscreen);
    }
    vector<SkyPoint> renderSky(const World& world,const State& s,R r,int view,int chosen,
                         float travel,P destination){
        P mid=centerOf(r);
        float w=r.right-r.left,h=r.bottom-r.top,u=min(w,h);
        C tone=colors[world.nodes[s.focus].group];
        float phase=s.focus*1.92f+view*.47f;
        float clockAngle=s.time*6.283185f+ambientTime*.086f;
        auto project=[&](V v,bool& offscreen,bool marker=false){
            P p=screen(r,mid,s.camera(v),s.zoom,offscreen,marker);
            return lerp2(p,destination,.35f*travel);
        };
        // All the luminous layers live in the room's frame, including the stars.
        for(auto star:stars){
            float theta=6.283185f*star.x+phase+ambientTime*(.006f+.012f*star.z);
            float y=star.y*2-1,q=sqrtf(max(0.f,1-y*y));
            V dir{q*cosf(theta),y,q*sinf(theta)};
            bool offscreen;
            P p=project(dir*(6+star.z*18),offscreen);
            if(!offscreen){
                if(star.z>.965f)glow(p,10,tone,.44f);
                dot(p,.4f+star.z*1.1f,white,.22f+.7f*star.z);
            }
        }
        // Long, folded light ribbons on nested shells. Split arcs at the lens boundary.
        for(int a=0;a<8;a++){
            C tint=a%3==0?tone:a%3==1?0x83eaff:0xffbf82;
            float rot=phase+a*2.4f+.095f*sinf(ambientTime*.14f+a);
            for(int b=0;b<=13;b++){
                P prev{};bool clipped=true;
                for(int j=0;j<=120;j++){
                    float t=j*.052359878f;
                    float bend=.28f*sinf(t*3+rot+clockAngle)+b*.021f*(.9f+cosf(t*2+rot));
                    V v=V{cosf(t),bend,sinf(t)}.rotate(rot,.64f+a*.52f)*(4+a*.42f);
                    bool offscreen;
                    P p=project(v,offscreen);
                    if(!offscreen&&!clipped&&hypotf(p.x-prev.x,p.y-prev.y)<u*.28f){
                        if(!b){
                            line(prev,p,tint,.045f,18);
                            line(prev,p,tint,.14f,4);
                            if(j%29==0)glow(p,u*.26f,tint,.22f);
                        }
                        line(prev,p,tint,b?.105f:.63f,b?.75f:1.15f);
                    }
                    prev=p;clipped=offscreen;
                }
            }
        }
        vector<SkyPoint> points;
        auto nearby=s.neighbors(world,view);
        set<pair<int,int>> drawn;
        for(int i:nearby){
            int slot=int(points.size());
            V ray=s.direction(world,i,view,s.time,slot);
            bool offscreen;
            P p=project(ray,offscreen,true);
            points.push_back({p,i,offscreen});
            C c=world.terms.contains(i)?0x73f1d0:colors[world.nodes[i].group];
            if(offscreen)continue;
            if(showPast){
                P end=p;
                for(int n=1;n<=18;n++){
                    bool outside;
                    auto q=project(s.direction(world,i,view,s.time-n*.009f,slot),outside);
                    if(outside)break;
                    line(end,q,c,.65f*(1-n/19.f),2);end=q;
                }
            }
            // The paths arc through the 3D room, even when an endpoint is behind us.
            for(int k:world.nodes[i].links){
                if(k==s.focus||!s.visible(world,k))continue;
                auto& links=nearby;
                if(find(links.begin(),links.end(),k)==links.end())continue;
                if(!drawn.insert(minmax(i,k)).second)continue;
                auto [wa,wb]=s.linkWidths(world,i,k,view);
                int otherSlot=int(find(nearby.begin(),nearby.end(),k)-nearby.begin());
                V other=s.direction(world,k,view,s.time,otherSlot);
                P last=p;
                for(int j=1;j<=36;j++){
                    float f=j/36.f;
                    bool outside;
                    P q=project(ray*(1-f)+other*f+V{0,sinf(f*3.14159f)*.55f,0},outside);
                    if(outside)break;
                    line(last,q,c,.72f,wa+(wb-wa)*f);last=q;
                }
            }
        }
        for(auto [p,i,offscreen]:points){
            C c=world.terms.contains(i)?0x73f1d0:colors[world.nodes[i].group];
            bool sel=i==chosen;
            if(offscreen){
                float dx=p.x-mid.x,dy=p.y-mid.y,d=max(1.f,hypotf(dx,dy));
                for(float sign:{-1.f,1.f})
                    line({p.x-8*dx/d+sign*5*dy/d,p.y-8*dy/d-sign*5*dx/d},p,c,sel?1:.7f,2);
                continue;
            }
            float size=clamp(.058f*u*s.zoom*2.6f/(s.direction(world,i,view,s.time,int(find(nearby.begin(),nearby.end(),i)-nearby.begin()))-s.eye).length(),14.f,86.f);
            glow(p,3.7f*size,c,.61f);dot(p,size,0x061127,.85f);
            glow(p,size,c,.48f);lens(p,size,c,1);
            for(int j=0;j<6;j++){
                float a=j*.52f+i+clockAngle;
                P q{cosf(a)*size,sinf(a)*size};
                thread({p.x-q.x,p.y-q.y},{p.x+q.x,p.y+q.y},c,sinf(a*3)*.84f,.48f);
            }
            glow(p,size*.47f,c,1);dot(p,3,white);
            if(sel)ring(p,size+7,white);
        }
        return points;
    }
    bool showPast=true;
};
