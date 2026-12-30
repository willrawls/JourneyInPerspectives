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
    void instruments(const World& world,const State& state,int selected,float l,float b){
        float step=min(30.f,(H-206)/16);
        label(L"AXIS CRUISE    /    F4 EXIT",{l,72,b,99},14,sky,true);
        label(L"Z   ‹    "+to_wstring(bankStart+1)+L" – "+to_wstring(nextBank(world.count()))+
              L"  of  "+to_wstring(world.count())+L"    ›   X",{l,103,b,130},15,white,true);
        for(int k=bankStart;k<nextBank(world.count());k++){
            float y=138+step*(k-bankStart);
            C c=state.weight[World::group(k)]?colors[World::group(k)]:dim;
            if(k==lastAxis)box({l-6,y,b+6,y+step},0x213958,4);
            label(S(1,L"1234567890-=[];'"[k-bankStart]),{l,y,l+22,y+step},15,c,true);
            label(world.dimensions[k],{l+23,y,b-46,y+step},13,white);
            auto it=state.pivots.find(k);
            S value=it==state.pivots.end()?L"0°":to_wstring(lround(it->second*57.29578f))+L"°";
            label(state.weight[World::group(k)]?value:L"off",{b-48,y,b,y+step},12,c,false,true);
            line({l+23,y+step-2},{l+23+(b-l-73)*world.nodes[selected].c[k],y+step-2},c,.55f);
        }
        float y=143+step*16;
        label(L"Hold to pivot   ·   Shift reverses\nF2   Sketch     F3   Add text source\nR   Reset angles and camera",{l,y,b,y+62},13,gold,false,false,true);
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
        label(L"↑ ↓   Select     Enter   Step inside\n1 – 4   Jump directly     Esc   Close\n\nF3   Import observations\nF4   Cruise through dimensions\nF5   Sketch or painting in Drawing",{l,y+300,l+275,y+442},14,sky,false,false,true);
    }
    void resize(HWND h){sketch.Reset();Graphics::resize(h);}
};
