#pragma once
#include <commdlg.h>

// Controls shared by the map and the interior view.
struct Cruise:Perspectives {
    bool cruising=false;
    int bankStart=0,lastAxis=-1;
    static constexpr int keys[]={'1','2','3','4','5','6','7','8','9','0',
        VK_OEM_MINUS,VK_OEM_PLUS,VK_OEM_4,VK_OEM_6,VK_OEM_1,VK_OEM_7};
    int nextBank(int count)const{return bankStart<96?bankStart+16:min(count,bankStart==96?100:bankStart+16);}
    void pageCruise(int count,bool forward){
        if(forward){
            bankStart=nextBank(count);
            if(bankStart==count)bankStart=0;
        }else if(!bankStart)bankStart=count==100?96:100+16*((count-101)/16);
        else bankStart=bankStart==100?96:bankStart-16;
    }
    void pivot(State& state,int k,float angle){
        if(!state.weight[World::group(k)])return;
        lastAxis=k;
        float& value=state.pivots[k];
        value=remainderf(value+angle,6.2831853f);
        if(fabsf(value)<.00001f)state.pivots.erase(k);
        // Keep the panorama moving with the projection even in artwork-only mode.
        if(state.inside){
            V axis=World::basis(k,state.page());
            state.yaw+=angle*(.75f+.42f*axis.x);
            state.pitch=clamp(state.pitch+angle*(.5f*axis.y+.25f*axis.z),-1.5707963f,1.5707963f);
        }
    }
    static S number(float value){
        if(fabsf(value)<.0005f)return L"0.000";
        wchar_t out[32];
        swprintf_s(out,L"%+.3f",value);
        return out;
    }
    static C tintAxis(const State& state,int k){
        if(!state.weight[World::group(k)])return dim;
        return k>=100?gold:k>=75?0xd0abff:colors[World::group(k)];
    }
    static float viewAngle(const State& state,int k){
        V v=World::basis(k,state.page()).rotate(state.inside?-state.yaw:state.yaw,
                                                state.inside?-state.pitch:state.pitch);
        return atan2f(hypotf(v.x,v.y),state.inside?v.z:-v.z)*57.29578f;
    }
    void instruments(const World& world,const State& state,int selected,float l,float b){
        auto values=state.live(world,selected,state.view);
        float step=min(33.f,(H-244)/16);
        label(L"AXIS CRUISE   /   F4 EXIT",{l,66,b,90},13,sky,true);
        label(L"Z   ‹    "+to_wstring(bankStart+1)+L" – "+to_wstring(nextBank(world.count()))+
              L"  of  "+to_wstring(world.count())+L"    ›   X",{l,90,b,114},14,white,true);
        label(world.nodes[selected].name+L"   /   "+world.obs[state.view].name,{l,115,b,137},12,gold,true);
        label(L"AXIS",{l,139,b-94,159},10,dim,true);
        label(L"VALUE",{b-90,139,b-39,159},10,dim,true,true);
        label(L"VIEW",{b-38,139,b,159},10,dim,true,true);
        for(int k=bankStart;k<nextBank(world.count());k++){
            float y=161+step*(k-bankStart);
            C c=tintAxis(state,k);
            bool on=state.weight[World::group(k)]>0;
            if(k==lastAxis)box({l-6,y,b+6,y+step},0x213958,4);
            label(S(1,L"1234567890-=[];'"[k-bankStart]),{l,y,l+18,y+step},14,c,true);
            label(world.dimensions[k],{l+18,y,b-91,y+step},world.dimensions[k].size()>17?11:12,white);
            label(on?number(values[k]):L"off",{b-90,y,b-39,y+step},12,c,false,true);
            if(!on)continue;
            label(to_wstring(lround(viewAngle(state,k)))+L"°",{b-38,y,b,y+step},12,dim,false,true);
            float mid=(l+18+b-92)/2,base=y+step-2;
            line({l+18,base},{b-92,base},edge);
            float length=(mid-l-18)*tanhf(7*values[k]);
            line({mid,base},{mid+length,base},c,.95f,2);
            dot({mid,base},1.4f,dim);
        }
        float y=165+step*16;
        S info=L"Hold to pivot   ·   Shift reverses";
        if(lastAxis>=0&&lastAxis<world.count()&&state.pivots.contains(lastAxis))
            info=world.dimensions[lastAxis]+L"   pivot "+to_wstring(lround(state.pivots.at(lastAxis)*57.29578f))+L"°";
        label(info+L"\nF9   All axes     F6   AI library\nF8   Read evidence     R   Reset",{l,y,b,y+70},13,gold,false,false,true);
    }
    // Fixed angular slots make the full set easy to track as values change.
    // The neutral ring separates negative (inward) and positive (outward).
    void axisWheel(const World& world,const State& state,int selected,int observer,R r){
        auto values=state.live(world,selected,observer);
        auto top=state.prominent(values,lastAxis);
        float x=r.left+10,y=r.bottom-236;
        bool compact=r.right-r.left<610||r.bottom-r.top<485;
        if(compact)y=r.bottom-172;
        float width=compact?158.f:380.f;
        box({x,y,x+width,r.bottom-8},0x061020,10,.92f);
        P o{x+79,y+(compact?82.f:113.f)};
        ring(o,47,dim,.55f);
        ring(o,70,edge,.8f);
        for(int k=0;k<world.count();k++){
            float a=6.2831853f*k/world.count();
            auto point=[&](float radius){return P{o.x+radius*sinf(a),o.y-radius*cosf(a)};};
            bool on=state.weight[World::group(k)]>0;
            C c=tintAxis(state,k);
            float radius=47+23*tanhf(7*values[k]);
            line(point(23),point(70),c,on?.14f:.035f);
            line(point(47),point(radius),c,.95f,1.6f);
            dot(point(radius),on?1.2f:.7f,c,on?.85f:.3f);
            if(find(top.begin(),top.end(),k)!=top.end())dot(point(74),k==lastAxis?3.f:1.8f,k==lastAxis?white:c);
        }
        label(to_wstring(world.count()),{o.x-24,o.y-15,o.x+24,o.y+5},15,white,true,true);
        label(L"F9",{o.x-21,o.y+3,o.x+21,o.y+17},10,sky,true,true);
        if(compact)return;
        label(L"−  inward   /   +  outward",{x+4,y+195,x+155,y+219},11,dim,false,true);
        label(L"LEADING AXES    /    SOURCE IN GOLD",{x+163,y+5,x+378,y+24},10,dim,true);
        for(int i=0;i<int(top.size());i++){
            int k=top[i];float t=y+24+i*15.f;
            C c=tintAxis(state,k);
            if(k==lastAxis)box({x+159,t,x+376,t+15},0x223856,3);
            label(to_wstring(k+1),{x+163,t,x+191,t+15},10,c);
            label(world.dimensions[k],{x+191,t,x+328,t+15},11,white);
            label(number(values[k]),{x+327,t,x+375,t+15},11,c,false,true);
        }
    }
    int axisCursor=0;
    int rows()const{return max(1,int((H-134)/18));}
    int columns()const{return max(1,int((W-48)/220));}
    int columnStride(int count)const{
        int capacity=rows()*columns(),remaining=count-axisCursor/capacity*capacity;
        int cols=min(columns(),(remaining+rows()-1)/rows());
        return (min(capacity,remaining)+cols-1)/cols;
    }
    void directory(const World& world,const State& state,int selected){
        auto values=state.live(world,selected,state.view);
        box({0,0,W,H},0x060f1e,0,.98f);
        int count=world.count(),capacity=rows()*columns(),start=axisCursor/capacity*capacity;
        int ncols=min(columns(),(count-start+rows()-1)/rows());
        int nrows=columnStride(count);
        float w=(W-48)/ncols,h=min(28.f,(H-132)/nrows);
        label(to_wstring(count)+L" axes     /     "+world.nodes[selected].name+L" through "+world.obs[state.view].name,
              {30,11,W-30,50},21,white,true);
        label(L"Signed projection values     ·     Gold marks source dimensions     ·     Off means the space is hidden",
              {30,49,W-30,76},13,dim);
        for(int k=start;k<min(count,start+capacity);++k){
            float x=24+(k-start)/nrows*w,y=80+(k-start)%nrows*h;
            C c=tintAxis(state,k);
            if(k==axisCursor)box({x,y,x+w-6,y+h},0x234461,4);
            label(to_wstring(k+1),{x+4,y,x+35,y+h},11,c,false,true);
            label(world.dimensions[k],{x+39,y,x+w-58,y+h},12,k>=100?gold:white);
            label(state.weight[World::group(k)]?number(values[k]):L"off",{x+w-57,y,x+w-7,y+h},12,c,false,true);
        }
        label(L"Arrows   Select     PgUp / PgDn   Page     Enter   Show bank     F9   Close      ·      "+world.dimensions[axisCursor],
              {30,H-46,W-20,H-8},14,sky,true);
    }
    ComPtr<ID2D1Bitmap> sketch;
    int hub=0;
    static constexpr const wchar_t* hubs[]={L"Relation",L"Paper",L"Feeling",L"Drawing"};
    bool photo(filesystem::path path){
        if(sketch)return true;
        try{
            ComPtr<IWICImagingFactory> wic;
            ok(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
            ComPtr<IWICBitmapDecoder> decoder;
            ok(wic->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder));
            ComPtr<IWICBitmapFrameDecode> frame;ok(decoder->GetFrame(0,&frame));
            ComPtr<IWICFormatConverter> image;ok(wic->CreateFormatConverter(&image));
            ok(image->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
            ok(rt->CreateBitmapFromWicBitmap(image.Get(),&sketch));
            return true;
        }catch(const winrt::hresult_error&){return false;}
    }
    static constexpr P pins[]={{.369f,.315f},{.75f,.425f},{.533f,.68f},{.567f,.49f}};
    void notebook(){
        box({0,0,W,H},0x050913,0,.97f);
        float size=min(W-340,H-70),x=(W-size-292)/2,y=(H-size)/2,l=x+size+32;
        if(sketch)rt->DrawBitmap(sketch.Get(),{x,y,x+size,y+size});
        label(L"The original sketch",{l,y,l+275,y+55},23,white,true);
        label(L"Choose an entry point",{l,y+55,l+275,y+85},14,dim);
        for(int i=0;i<4;i++){
            P p{x+pins[i].x*size,y+pins[i].y*size};
            ring(p,i==hub?24.f:11.f,i==hub?gold:white);
            dot(p,5,i==hub?gold:white);
            float t=y+104+i*44.f;
            if(i==hub)box({l,t,l+250,t+38},0x213958,6);
            label(L"   "+to_wstring(i+1)+L"     "+hubs[i],{l,t,l+250,t+38},16,i==hub?gold:white,true);
        }
        label(L"↑ ↓   Select     Enter   Step inside\n1 – 4   Jump directly     Esc   Close\n\nF6   AI source library\nF4   Cruise through dimensions\nF5   Sketch or painting in Drawing",{l,y+300,l+275,y+442},14,sky,false,false,true);
    }
    void resize(HWND h){sketch.Reset();Graphics::resize(h);}
};
