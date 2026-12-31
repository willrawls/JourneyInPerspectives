#pragma once
#include <d3d11.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <random>
#include "model.h"
using Microsoft::WRL::ComPtr;
using namespace D2D1;
using R=D2D1_RECT_F;
using P=D2D1_POINT_2F;
using C=unsigned;
constexpr C white=0xf1f5ff,dim=0x9baec7,gold=0xffcb84,sky=0x73dcf4,edge=0x253448,card=0x101b2c;
constexpr C colors[]={0x99baff,0xff997e,sky,gold};
void ok(HRESULT hr){winrt::check_hresult(hr);}
P lerp2(P a,P b,float t){return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};}
bool inside(R r,P p){return p.x>=r.left&&p.x<=r.right&&p.y>=r.top&&p.y<=r.bottom;}
struct Graphics {
    ComPtr<ID3D11Device> device;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> dw;
    ComPtr<ID2D1RenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> brush;
    map<int,ComPtr<IDWriteTextFormat>> formats;
    map<C,ComPtr<ID2D1RadialGradientBrush>> lights;
    vector<V> stars;
    float W=0,H=0,scale=1;
    void init(HWND window){
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount=2;
        desc.OutputWindow=window;
        desc.Windowed=TRUE;
        desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        for(auto type:{D3D_DRIVER_TYPE_HARDWARE,D3D_DRIVER_TYPE_WARP})
            if(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr,type,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr,0,D3D11_SDK_VERSION,&desc,&chain,&device,nullptr,nullptr))) break;
        check(chain!=nullptr);
        ok(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()));
        ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(dw.GetAddressOf())));
        mt19937 rng(105);
        uniform_real_distribution<float> u;
        for(int i=0;i<1200;i++) stars.push_back({u(rng),u(rng),u(rng)});
        resize(window);
    }
    void resize(HWND window){
        RECT rc;GetClientRect(window,&rc);
        if(!chain||!rc.right||!rc.bottom)return;
        brush.Reset();lights.clear();rt.Reset();
        ok(chain->ResizeBuffers(0,rc.right,rc.bottom,DXGI_FORMAT_UNKNOWN,0));
        ComPtr<IDXGISurface> surf;
        ok(chain->GetBuffer(0,IID_PPV_ARGS(&surf)));
        scale=min({GetDpiForWindow(window)/96.f,rc.right/960.f,rc.bottom/640.f});
        W=rc.right/scale;H=rc.bottom/scale;
        auto props=RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            PixelFormat(DXGI_FORMAT_UNKNOWN,D2D1_ALPHA_MODE_IGNORE),96*scale,96*scale);
        ok(factory->CreateDxgiSurfaceRenderTarget(surf.Get(),&props,&rt));
        ok(rt->CreateSolidColorBrush(ColorF(white),&brush));
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }
    auto ink(C c,float a=1){brush->SetColor(ColorF(c,a));return brush.Get();}
    void box(R r,C c,float radius=0,float a=1){rt->FillRoundedRectangle(RoundedRect(r,radius,radius),ink(c,a));}
    void outline(R r,C c,float radius=0){rt->DrawRoundedRectangle(RoundedRect(r,radius,radius),ink(c));}
    void line(P a,P b,C c,float alpha=1,float size=1){rt->DrawLine(a,b,ink(c,alpha),size);}
    void dot(P p,float size,C c,float alpha=1){rt->FillEllipse(Ellipse(p,size,size),ink(c,alpha));}
    void ring(P p,float size,C c,float alpha=1){rt->DrawEllipse(Ellipse(p,size,size),ink(c,alpha));}
    void glow(P p,float size,C c,float alpha){
        auto& light=lights[c];
        if(!light){
            D2D1_GRADIENT_STOP stops[]={{0,ColorF(c,1)},{.18f,ColorF(c,.53f)},{.55f,ColorF(c,.12f)},{1,ColorF(c,0)}};
            ComPtr<ID2D1GradientStopCollection> gradient;
            ok(rt->CreateGradientStopCollection(stops,4,&gradient));
            ok(rt->CreateRadialGradientBrush(RadialGradientBrushProperties(p,{},size,size),gradient.Get(),&light));
        }
        light->SetCenter(p);light->SetRadiusX(size);light->SetRadiusY(size);light->SetOpacity(alpha);
        rt->FillEllipse(Ellipse(p,size,size),light.Get());
    }
    void label(const S& text,R r,int size,C c,bool bold=false,bool center=false,bool wrap=false){
        auto& fmt=formats[size*8+bold*4+center*2+wrap];
        if(!fmt){
            ok(dw->CreateTextFormat(L"Segoe UI",nullptr,bold?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,float(size),L"en-US",&fmt));
            fmt->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
            fmt->SetTextAlignment(center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
            fmt->SetParagraphAlignment(wrap?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        rt->DrawText(text.c_str(),UINT32(text.size()),fmt.Get(),r,ink(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void thread(P a,P b,C c,float bend,float alpha,float width=1,float endWidth=-1){
        P last=a;
        for(int i=1;i<=24;i++){
            float t=i/24.f,offset=t*(1-t)*bend;
            P p=lerp2(a,b,t);
            p.x+=(a.y-b.y)*offset;p.y+=(b.x-a.x)*offset;
            line(last,p,c,alpha,endWidth<0?width:width+(endWidth-width)*t);
            last=p;
        }
    }
};
