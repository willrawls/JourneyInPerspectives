#pragma once
#include "graphics.h"

// A wheel gesture has one destination even after it moves away from the cursor.
struct Passage {
    int target=-1;
    float depth=0,goal=0;
    bool active()const{return target>=0;}
    void scroll(int point,float ticks){
        if(!active() && ticks>0)target=point;
        if(active()){
            goal=clamp(goal+ticks*.2f,0.f,1.f);
            // Repeated fifths can leave a floating-point residue at either end.
            if(goal<.00001f)goal=0;
            if(goal>.99999f)goal=1;
        }
    }
    bool step(float dt){
        if(!active())return false;
        float diff=goal-depth;
        depth+=clamp(diff*(1-expf(-dt*12)), -dt*1.32f,dt*1.32f);
        if(fabsf(depth-goal)<.002f)depth=goal;
        if(depth==0)*this={};
        return depth==1;
    }
};
inline float ramp(float x){
    x=clamp(x,0.f,1.f);
    return x*x*(3-2*x);
}
inline C blend(C a,C b,float f){
    C result=0;
    for(int shift:{0,8,16}){
        float x=float((a>>shift)&255),y=float((b>>shift)&255);
        result|=C(x+(y-x)*clamp(f,0.f,1.f))<<shift;
    }
    return result;
}

struct Immersion:Graphics {
    float ambientTime=0;
    // Perspective projection of a twisting tube. The same cross sections form
    // both the longitudinal filaments and the transverse contour lines.
    void vault(R r,P center,const State& state,int observer,C tone,float travel){
        float w=r.right-r.left,h=r.bottom-r.top,u=min(w,h);
        float seed=state.focus*2.39996f+observer*.71f;
        float a=state.yaw*.7f+seed+state.time*6.283185f+ambientTime*.043f;
        float b=state.pitch*.8f+seed*.71f+ambientTime*.025f;
        P core{center.x+w*.075f*sinf(a)-u*state.eye.x*.08f,
               center.y+h*.08f*cosf(b)-u*state.eye.y*.08f};
        C palette[]={0xffc079,0x85eaff,0xb493ff,0xff896d};
        C other=palette[(state.focus+observer)%4];
        glow(core,u*.76f,tone,.135f);
        glow({core.x+.42f*w,core.y-.39f*h},u*.64f,other,.24f);
        glow({core.x-.48f*w,core.y+.27f*h},u*.65f,tone,.22f);

        constexpr int steps=48;
        struct Section {float radius,turn,dx,dy,warp;};
        Section layers[steps+1];
        for(int j=0;j<=steps;j++){
            float t=j/float(steps),z=1.f-t*.91f;
            // Depth-dependent parallax keeps the far end almost stationary.
            float radius=.083f/z*(1+.18f*travel+.13f*state.eye.z);
            layers[j]={radius,1.85f*t+.46f*sinf(a+t*3)+.64f*travel,
                .13f*sinf(a+t*4)-state.eye.x*.28f,.19f*cosf(b+t*5)-state.eye.y*.28f,
                .24f*sinf(t*5+b)};
        }
        auto sample=[&](int j,float angle,float offset){
            auto l=layers[j];
            float theta=angle+l.turn+offset*.26f;
            float rad=l.radius*(1+.14f*sinf(3*theta+b)+l.warp*cosf(2*angle+a)+offset);
            return P{core.x+w*rad*(cosf(theta)+l.dx),
                     core.y+h*rad*(sinf(theta)+l.dy+.17f*sinf(2*theta+a))};
        };
        // Fold transparent ribbons around the viewing direction. Strong edges
        // sit over a soft halo, with individual filaments crossing at the folds.
        for(int arm=0;arm<7;arm++){
            float base=arm*6.283185f/7+a*.24f;
            C tint=arm%3==0?other:arm%3==1?tone:blend(tone,0xc8acff,.55f);
            for(int k=0;k<=16;k++){
                float f=k/16.f;
                auto at=[&](int j){
                    float t=j/float(steps);
                    return sample(j,base+f*(.41f+.46f*sinf(t*5+arm+b)),f*.085f);
                };
                P prev=at(0);
                for(int j=1;j<=steps;j++){
                    P p=at(j);
                    float t=j/float(steps),light=ramp(t*1.6f)*(.65f+.35f*cosf(t*8+arm+a));
                    if(k==0){
                        line(prev,p,tint,.035f*light,24);
                        line(prev,p,tint,.13f*light,5);
                        line(prev,p,blend(tint,white,.48f),.87f*light,1.1f);
                    }else{
                        line(prev,p,tint,light*(k==16?.47f:.12f),.8f);
                        if(k%4==1)line(prev,p,tint,.028f*light,6);
                    }
                    if(k==0 && (j+arm*7)%17==0){
                        glow(p,12,tint,.62f*light);dot(p,1.35f,white,light);
                    }
                    prev=p;
                }
            }
        }
        for(int j=14;j<steps;j+=3){
            P last=sample(j,0,0);
            for(int n=1;n<=112;n++){
                auto q=sample(j,n*6.283185f/112,0);
                line(last,q,tone,.04f+.065f*(j/float(steps)),.85f);last=q;
            }
        }
        for(int j=0;j<480;j++){
            auto a0=stars[j];
            int z=int(a0.z*46)+1;
            P p=sample(z,6.283185f*a0.x,a0.y*.33f);
            dot(p,.38f+a0.z,blend(tone,white,a0.y),a0.z*.75f);
        }
    }
    void lens(P p,float radius,C tone,float amount){
        C rim=blend(tone,white,.48f);
        glow(p,radius*1.8f,tone,.28f*amount);
        for(int i=0;i<4;i++){
            float rad=radius*(1+i*.014f);
            ring(p,rad,i? tone:rim,amount*(i?.27f:.95f));
        }
        for(int i=0;i<3;i++){
            float angle=i*2.0944f+.4f;
            P spark{p.x+radius*cosf(angle),p.y+radius*sinf(angle)};
            glow(spark,clamp(radius*.21f,3.f,38.f),tone,.8f*amount);
            dot(spark,1.4f,white,amount);
        }
    }
};
