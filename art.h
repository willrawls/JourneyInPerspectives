#pragma once
#include "graphics.h"
#include <d3dcompiler.h>
#include <wincodec.h>

// Each sheet contains four independent paintings. WIC decodes the originals
// once, and the shader addresses each panel with an inset for edge filtering.
struct Art {
    struct Tile { ComPtr<ID3D11ShaderResourceView> texture; };
    map<int,Tile> sheets;
    bool useSketch=true;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11RenderTargetView> target;
    struct Params {
        float cx,cy,focal,mask;
        float yaw,pitch,style,turn;
        float red,green,blue,brightness;
        float ax,ay,bx,by;
    };
    static constexpr auto source=R"HLSL(
cbuffer Params : register(b0) {
    float4 lens;
    float4 camera;
    float4 tint;
    float4 tile;
};
Texture2D subject : register(t0);
Texture2D related : register(t1);
SamplerState linearClamp : register(s0);
float4 VS(uint vertex : SV_VertexID) : SV_Position {
    return float4(vertex==1?3:-1, vertex==2?-3:1,0,1);
}
float2 panel(float2 uv,float2 corner) {
    return corner+.5*(.038+.924*saturate(uv));
}
float4 PS(float4 pixel : SV_Position) : SV_Target {
    float2 p=pixel.xy-lens.xy;
    float radius=length(p);
    if(lens.w>0 && radius>lens.w) discard;
    // Inverse of the equidistant camera used by Panorama::screen.
    float angle=min(radius/lens.z,3.1415);
    float3 ray=float3(p.x,-p.y,0)*(sin(angle)/max(radius,.001));
    ray.z=cos(angle);
    float s,c;
    sincos(camera.y,s,c);
    ray.yz=float2(ray.y*c-ray.z*s,ray.y*s+ray.z*c);
    sincos(camera.x,s,c);
    ray.xz=float2(ray.x*c+ray.z*s,ray.z*c-ray.x*s);
    float lon=atan2(ray.x,ray.z+.000001);
    float lat=asin(clamp(ray.y,-1.,1.));
    float2 uv=float2(lon/3.45,.0-lat/1.83);
    // The front hemisphere holds the current subject. The reverse carries
    // the strongest linked theme of this observer. Feather their horizons.
    float2 rear=float2((lon<0?lon+3.14159:lon-3.14159)/3.45,uv.y);
    float roll=camera.w;
    float2 offset=float2(roll*.06,roll*.025);
    float2 a=uv+offset+float2(0,roll*.13*uv.x);
    float2 b=rear-offset+float2(0,-roll*.12*rear.x);
    float3 front=subject.SampleLevel(linearClamp,panel(.5+a,tile.xy),0).rgb;
    if(tile.x<0){
        float2 page=float2(lon,-lat)/1.87;
        float edge=max(abs(page.x),abs(page.y));
        front=lerp(subject.SampleLevel(linearClamp,saturate(.5+page),0).rgb,
            float3(.02,.035,.075),smoothstep(.47,.57,edge));
    }
    float3 back=related.SampleLevel(linearClamp,panel(.5+b,tile.zw),0).rgb;
    float mix=smoothstep(-.19,.19,ray.z);
    float3 col=lerp(back,front,mix);
    float poles=smoothstep(.68,1.52,abs(lat));
    float3 deep=float3(.014,.026,.06);
    float3 veil=(.5+.5*cos(lon*6+lat*12+camera.z))*tint.rgb*.06;
    col=lerp(col*tint.rgb*tint.a,deep+veil,poles);
    return float4(col,1);
}
)HLSL";
    void load(ID3D11Device* device,const filesystem::path& directory,const World& world){
        device->GetImmediateContext(&ctx);
        auto compile=[](const char* entry,const char* profile){
            ComPtr<ID3DBlob> blob,errors;
            ok(D3DCompile(source,strlen(source),nullptr,nullptr,nullptr,entry,profile,
                D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&errors));
            return blob;
        };
        auto v=compile("VS","vs_4_0"),p=compile("PS","ps_4_0");
        ok(device->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&vs));
        ok(device->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,&ps));
        D3D11_BUFFER_DESC cb{};cb.ByteWidth=sizeof(Params);cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        ok(device->CreateBuffer(&cb,nullptr,&constants));
        D3D11_SAMPLER_DESC desc{};desc.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU=desc.AddressV=desc.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.ComparisonFunc=D3D11_COMPARISON_NEVER;
        ok(device->CreateSamplerState(&desc,&sampler));
        for(auto& node:world.nodes){
            if(node.art<0||sheets.contains(node.art/4))continue;
            int sheet=node.art/4;
            auto path=directory/(L"scene-"+to_wstring(sheet)+L".png");
            loadTile(device,path,sheet);
        }
    }
    void loadTile(ID3D11Device* device,const filesystem::path& path,int sheet){
        ComPtr<IWICImagingFactory> factory;
        ok(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
        ComPtr<IWICBitmapDecoder> decoder;
        ok(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder));
        ComPtr<IWICBitmapFrameDecode> frame;
        ok(decoder->GetFrame(0,&frame));
        ComPtr<IWICFormatConverter> rgba;
        ok(factory->CreateFormatConverter(&rgba));
        ok(rgba->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
        D3D11_TEXTURE2D_DESC td{};
        ok(rgba->GetSize(&td.Width,&td.Height));
        check(td.Width>0&&td.Width<=8192&&td.Height>0&&td.Height<=8192);
        vector<BYTE> bytes(size_t(td.Width)*td.Height*4);
        ok(rgba->CopyPixels(nullptr,td.Width*4,UINT(bytes.size()),bytes.data()));
        td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
        td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        td.Usage=D3D11_USAGE_IMMUTABLE;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{bytes.data(),td.Width*4,0};
        ComPtr<ID3D11Texture2D> texture;
        ok(device->CreateTexture2D(&td,&init,&texture));
        ok(device->CreateShaderResourceView(texture.Get(),nullptr,&sheets[sheet].texture));
    }
    void loadPhoto(ID3D11Device* device,const filesystem::path& path){
        try{loadTile(device,path,-1);}
        catch(...){sheets.erase(-1);}
    }
    void begin(Graphics& g){
        ComPtr<ID3D11Texture2D> buffer;
        ok(g.chain->GetBuffer(0,IID_PPV_ARGS(&buffer)));
        ok(g.device->CreateRenderTargetView(buffer.Get(),nullptr,&target));
        ctx->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
        const float clear[]={.0235f,.051f,.098f,1};
        ctx->ClearRenderTargetView(target.Get(),clear);
        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.Get(),nullptr,0);
        ctx->PSSetShader(ps.Get(),nullptr,0);
        ctx->PSSetSamplers(0,1,sampler.GetAddressOf());
        ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());
    }
    void paint(const World& world,const State& state,int observer,R r,P center,float radius,float scale){
        int a=world.nodes[state.focus].art;
        if(a<0)return;
        auto& lens=world.obs[observer];
        int b=world.nodes[state.theme(world,observer)].art;
        if(b<0)b=a;
        float w=r.right-r.left,h=r.bottom-r.top,u=min(w,h);
        float size=radius>0?min(1.f,2*radius/u):1;
        D3D11_VIEWPORT viewport{r.left*scale,r.top*scale,w*scale,h*scale,0,1};
        ctx->RSSetViewports(1,&viewport);
        Params args{center.x*scale,center.y*scale,.46f*u*state.zoom*size*scale,radius*scale,
            state.yaw,state.pitch,lens.turn*5,lens.turn,
            lens.tint.x,lens.tint.y,lens.tint.z,.87f,
            .5f*(a%2),.5f*((a/2)%2),.5f*(b%2),.5f*((b/2)%2)};
        bool original=useSketch&&world.nodes[state.focus].name==L"Drawing"&&sheets.contains(-1);
        if(original)args.ax=-1;
        ctx->UpdateSubresource(constants.Get(),0,nullptr,&args,0,0);
        ID3D11ShaderResourceView* resources[]={sheets.at(original?-1:a/4).texture.Get(),sheets.at(b/4).texture.Get()};
        ctx->PSSetShaderResources(0,2,resources);
        ctx->Draw(3,0);
    }
    void end(){
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        target.Reset();
        ctx->Flush();
    }
};
