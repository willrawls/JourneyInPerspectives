#pragma once
#include "graphics.h"
#include <d3dcompiler.h>
#include <wincodec.h>

// Each sheet contains four independent paintings. WIC decodes the originals
// once, and the shader addresses each panel with an inset for edge filtering.
struct Art {
    struct Tile { ComPtr<ID3D11ShaderResourceView> texture; };
    map<int,Tile> sheets;
    bool useSketch=true,procedural=true;
    // Capture only the GPU backdrop, before drawing text, targets or controls.
    struct Frame {
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11ShaderResourceView> view;
    };
    Frame last,from;
    UINT width=0,height=0;
    float fade=1;
    bool captured=false;
    void transition(){
        if(!captured)return;
        swap(from,last);fade=0;captured=false;
    }
    void advance(float dt){fade=min(1.f,fade+dt/1.15f);}
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> picture;
    struct Painting { ComPtr<ID3D11ShaderResourceView> texture; float opacity=0; };
    map<int,Painting> paintings;
    ComPtr<ID3D11ShaderResourceView> memoryMural;
    int pictureNode=-1;
    float opacity=0;
    struct Params {
        float cx,cy,focal,mask;
        float yaw,pitch,style,turn;
        float red,green,blue,brightness;
        float ax,ay,bx,by;
        float clock,seed,field,blend;
        float ex,ey,ez,energy;
        float sx,sy,sz,sw;
        float alpha,panoramic,pad[2];
    };
    static constexpr auto source=R"HLSL(
cbuffer Params : register(b0) {
    float4 lens;
    float4 camera;
    float4 tint;
    float4 tile;
    float4 motion;
    float4 eye;
    float4 weights;
    float4 photo;
};
Texture2D room : register(t3);
Texture2D previous : register(t2);
Texture2D subject : register(t0);
Texture2D related : register(t1);
SamplerState linearClamp : register(s0);
float4 VS(uint vertex : SV_VertexID) : SV_Position {
    return float4(vertex==1?3:-1, vertex==2?-3:1,0,1);
}
float2 panel(float2 uv,float2 corner) {
    return corner+.5*(.038+.924*saturate(uv));
}
// Direction-space field: intersect three concentric, translucent shells.
// Different radii separate their apparent motion as the eye moves.
float hash31(float3 p) {
    p=frac(p*float3(.1031,.1030,.0973));
    p+=dot(p,p.yzx+33.33);
    return frac((p.x+p.y)*p.z);
}
void palette(out float3 filament,out float3 warmth){
    float seed=motion.y;
    float3 ice=.55+.43*cos(seed+weights.x*2+float3(0,2.1,4.2));
    float3 ember=.53+.44*cos(seed+weights.z*2+float3(3.2,5.3,1.1));
    filament=lerp(ice,float3(.36,.9,1),.38);
    warmth=lerp(ember,float3(1,.55,.18),.48);
}
float3 environment(float3 ray) {
    float time=motion.x,seed=motion.y;
    float3 drift=float3(sin(time*.23+seed),cos(time*.17+seed),sin(time*.13))*.19;
    float3 origin=eye.xyz+drift;
    float3 sky=float3(.009,.019,.055);
    float3 filament,warmth;
    palette(filament,warmth);
    [unroll] for(int i=0;i<3;i++){
        float radius=4.5+i*5.5;
        float along=dot(origin,ray);
        float3 q=(origin+ray*(sqrt(radius*radius-dot(origin,origin)+along*along)-along))/radius;
        float phi=seed+i*2.094+weights.y+.09*sin(time*.17+i);
        float sn,cs;sincos(phi,sn,cs);
        q.xy=float2(cs*q.x-sn*q.y,sn*q.x+cs*q.y);
        float phase=time*(.095+i*.026)+phi;
        float bend=q.y+.24*sin(4*q.x+phase)+.17*cos(5*q.z-phase*.65)+.17*sin(phi+weights.w);
        float ripple=sin(11*q.x+7*q.z+phase)+.55*sin(14*q.z-1.7*phase);
        float d=bend+.036*ripple;
        float3 tone=lerp(filament,warmth,.5+.5*sin(3*q.x+2*q.z+phi));
        float plume=exp2(-6*abs(d));
        float lace=.5+.5*cos(118*d+2*ripple+phase);
        float glint=pow(lace,12)*plume;
        float intensity=.6+.4*cos(6*q.z+phase+2*ripple);
        sky+=tone*(.27*plume+.6*glint+.74*exp2(-140*abs(d)))*intensity;
        // Sparse dust fixed in each shell, with slow independent scintillation.
        float3 cell=q*(39+24*i);
        float3 local=frac(cell)-.5;
        float h=hash31(floor(cell)+seed);
        float star=exp2(-dot(local,local)*95)*smoothstep(.76,1,h);
        sky+=(tone+.48)*star*(.7+.3*sin(37*h+time*.61));
    }
    return 1-exp2(-sky*tint.rgb*(1.6+eye.w));
}
float4 PS(float4 pixel : SV_Position) : SV_Target {
    float2 p=pixel.xy-lens.xy;
    float radius=length(p);
    if(lens.w>0 && radius>lens.w) discard;
    // Inverse of the equidistant camera used by Panorama::screen.
    float angle=radius/lens.z;
    // Keep the periphery from collapsing to a single rear pixel at wide zoom.
    if(motion.z>0&&angle>2.35)angle=2.35+.79*(1-exp(-(angle-2.35)/.79));
    angle=min(angle,3.1415);
    float3 ray=float3(p.x,-p.y,0)*(sin(angle)/max(radius,.001));
    ray.z=cos(angle);
    float s,c;
    sincos(camera.y,s,c);
    ray.yz=float2(ray.y*c-ray.z*s,ray.y*s+ray.z*c);
    sincos(camera.x,s,c);
    ray.xz=float2(ray.x*c+ray.z*s,ray.z*c-ray.x*s);
    float3 col;
    if(motion.z>0){
        col=environment(ray);
        if(motion.z>=.5){
            // Every source has linked local art, including during offline exploration.
            float2 local=.5+float2(atan2(ray.x,abs(ray.z)+.00001)/3.35,-asin(clamp(ray.y,-1.,1.))/2.2);
            float3 painting=subject.SampleLevel(linearClamp,panel(local,tile.xy),0).rgb;
            col+=painting*tint.rgb*.64*(1-saturate(col))*(1-smoothstep(.7,1,abs(ray.y)));
        }
        if(motion.z<.5)col=col*.23+float3(.012,.023,.04);
    }else{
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
    col=lerp(back,front,mix);
    float poles=smoothstep(.68,1.52,abs(lat));
    float3 deep=float3(.014,.026,.06);
    float3 veil=(.5+.5*cos(lon*6+lat*12+camera.z))*tint.rgb*.06;
    col=lerp(col*tint.rgb*tint.a,deep+veil,poles);
    }
    if(photo.x>0){
        // Fold longitude at the sides so both edges meet their mirror.
        // Use the field's world ray and fade out before the polar singularity.
        float longitude=atan2(ray.x,abs(ray.z)+.00001);
        float latitude=asin(clamp(ray.y,-1.,1.));
        float2 coord=.5+float2(longitude/3.14159,-latitude/1.76715);
        float3 pixelColor=room.SampleLevel(linearClamp,coord,0).rgb;
        if(photo.y>0){
            float2 uv=.5+float2(atan2(ray.x,ray.z+.000001)/6.283185,-latitude/3.14159);
            // Crossfade opposite edges over the last few degrees behind the viewer.
            float seam=.5*(1-smoothstep(0,.035,min(uv.x,1-uv.x)));
            pixelColor=lerp(room.SampleLevel(linearClamp,uv,0).rgb,
                room.SampleLevel(linearClamp,float2(1-uv.x,uv.y),0).rgb,seam);
        }
        float light=dot(pixelColor,float3(.2126,.7152,.0722));
        float3 cool,hot;
        palette(cool,hot);
        float3 toned=lerp(pixelColor,light*lerp(cool,hot,light),.65)*tint.rgb;
        float alpha=photo.x*(1-smoothstep(.58,.88,abs(latitude)));
        if(photo.y>0){
            alpha=photo.x*(1-smoothstep(1.27,1.57,abs(latitude)));
            float3 mural=lerp(pixelColor,toned,.36);
            col=lerp(col,mural+(1-mural)*col*.42,alpha);
        }else col+=alpha*.52*toned*(1-saturate(col));
    }
    if(motion.w<1){
        float2 bufferSize;
        previous.GetDimensions(bufferSize.x,bufferSize.y);
        float2 uvOld=pixel.xy/bufferSize;
        col=lerp(previous.SampleLevel(linearClamp,uvOld,0).rgb,col,smoothstep(0,1,motion.w));
    }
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
        try{memoryMural=decode(device,directory/L"memory.jpg",2048);}catch(...){}
        for(auto& node:world.nodes){
            if(node.art<0||sheets.contains(node.art/4))continue;
            int sheet=node.art/4;
            auto path=directory/(L"scene-"+to_wstring(sheet)+L".png");
            loadTile(device,path,sheet);
        }
    }
    void loadTile(ID3D11Device* device,const filesystem::path& path,int sheet){
        sheets[sheet].texture=decode(device,path);
    }
    static ComPtr<ID3D11ShaderResourceView> decode(ID3D11Device* device,const filesystem::path& path,UINT limit=8192){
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
        check(td.Width>0&&td.Width<=limit&&td.Height>0&&td.Height<=limit);
        vector<BYTE> bytes(size_t(td.Width)*td.Height*4);
        ok(rgba->CopyPixels(nullptr,td.Width*4,UINT(bytes.size()),bytes.data()));
        td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
        td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        td.Usage=D3D11_USAGE_IMMUTABLE;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{bytes.data(),td.Width*4,0};
        ComPtr<ID3D11Texture2D> texture;
        ok(device->CreateTexture2D(&td,&init,&texture));
        ComPtr<ID3D11ShaderResourceView> result;
        ok(device->CreateShaderResourceView(texture.Get(),nullptr,&result));
        return result;
    }
    void loadPhoto(ID3D11Device* device,const filesystem::path& path){
        try{loadTile(device,path,-1);}
        catch(...){sheets.erase(-1);}
    }
    void begin(Graphics& g){
        ComPtr<ID3D11Texture2D> buffer;
        ok(g.chain->GetBuffer(0,IID_PPV_ARGS(&buffer)));
        D3D11_TEXTURE2D_DESC desc{};
        buffer->GetDesc(&desc);
        if(width!=desc.Width||height!=desc.Height){
            width=desc.Width;height=desc.Height;
            desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.MiscFlags=0;
            for(auto f:{&last,&from}){
                *f={};
                ok(g.device->CreateTexture2D(&desc,nullptr,&f->texture));
                ok(g.device->CreateShaderResourceView(f->texture.Get(),nullptr,&f->view));
            }
            captured=false;fade=1;
        }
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
    void paint(const World& world,const State& state,int observer,R r,P center,float radius,float scale,float clock){
        int a=world.nodes[state.focus].art;
        if(a<0)return;
        auto& lens=world.obs[observer];
        bool field=procedural&&state.focus>=world.originalCount;
        int b=field||!state.inside?a:world.nodes[state.theme(world,observer)].art;
        if(b<0)b=a;
        float w=r.right-r.left,h=r.bottom-r.top,u=min(w,h);
        float size=radius>0?min(1.f,2*radius/u):1;
        D3D11_VIEWPORT viewport{r.left*scale,r.top*scale,w*scale,h*scale,0,1};
        ctx->RSSetViewports(1,&viewport);
        Params args{center.x*scale,center.y*scale,.46f*u*state.zoom*size*scale,radius*scale,
            state.yaw,state.pitch,lens.turn*5,lens.turn,
            lens.tint.x,lens.tint.y,lens.tint.z,.87f,
            .5f*(a%2),.5f*((a/2)%2),.5f*(b%2),.5f*((b/2)%2)};
        args.clock=clock;args.blend=fade;
        args.field=state.inside?float(field):.25f;
        V origin=state.eye;
        if(origin.length()>2)origin=origin*(2/origin.length());
        args.ex=origin.x;args.ey=origin.y;args.ez=origin.z;
        if(state.inside&&picture&&state.focus==pictureNode)args.alpha=opacity;
        auto image=picture.Get();
        if(state.inside&&memoryMural&&world.nodes[state.focus].name==L"Memory"&&!args.alpha){
            image=memoryMural.Get();args.alpha=.9f;args.panoramic=1;
        }
        if(paintings.contains(state.focus)){
            auto& painting=paintings.at(state.focus);
            image=painting.texture.Get();args.alpha=painting.opacity*(state.inside?1.f:.35f);args.panoramic=1;
        }
        if(args.field>0||args.alpha>0){
            // Stable phase per point. The four group strengths and the
            // observer's weighting determine palette and shell orientation.
            unsigned hash=2166136261u;
            for(wchar_t c:world.nodes[state.focus].name)hash=(hash^unsigned(c))*16777619u;
            args.seed=(hash%10007)*.000628f+lens.turn;
            Weights sums{};
            for(int k=0;k<world.count();k++){
                float influence=world.nodes[state.focus].c[k]*lens.gain[k]*state.weight[World::group(k)];
                sums[World::group(k)]+=influence*(k<100?.18f:.46f);
            }
            args.sx=sums[0];args.sy=sums[1];args.sz=sums[2];args.sw=sums[3];
            args.energy=.45f+.28f*sinf(args.sz+args.sw);
        }
        bool original=useSketch&&world.nodes[state.focus].name==L"Drawing"&&sheets.contains(-1);
        if(original)args.ax=-1;
        ctx->UpdateSubresource(constants.Get(),0,nullptr,&args,0,0);
        ID3D11ShaderResourceView* resources[]={sheets.at(original?-1:a/4).texture.Get(),sheets.at(b/4).texture.Get(),from.view.Get(),image};
        ctx->PSSetShaderResources(0,4,resources);
        ctx->Draw(3,0);
    }
    void end(){
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ComPtr<ID3D11Resource> buffer;
        target->GetResource(&buffer);
        ctx->CopyResource(last.texture.Get(),buffer.Get());
        captured=true;
        target.Reset();
        ctx->Flush();
    }
};
