#pragma once
#include <filesystem>
#include <wrl/client.h>
#include <vector>
#include <d3d11.h>
#include <algorithm>

namespace bvr {
// Explicit, local diagnosis only. Copy matching centre crops while the XR
// image is acquired. Defer the readback until after submitting the frame.
struct Comparison {
    using Texture=Microsoft::WRL::ComPtr<ID3D11Texture2D>;
    struct Crop {
        Texture copy;
        UINT side=0;
        bool rgba=false;
        bool queue(ID3D11Device* gpu,ID3D11DeviceContext* ctx,ID3D11Texture2D* source,UINT w,UINT h) {
            D3D11_TEXTURE2D_DESC d{};
            source->GetDesc(&d);
            if(!w || !h || w>d.Width || h>d.Height || d.SampleDesc.Count!=1) return false;
            switch(d.Format) {
            case DXGI_FORMAT_R8G8B8A8_TYPELESS:case DXGI_FORMAT_R8G8B8A8_UNORM:case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
                rgba=true;break;
            case DXGI_FORMAT_B8G8R8A8_TYPELESS:case DXGI_FORMAT_B8G8R8A8_UNORM:case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
                rgba=false;break;
            default:return false;
            }
            side=std::min({1024u,w,h});
            UINT x=(w-side)/2,y=(h-side)/2;
            D3D11_BOX region{x,y,0,x+side,y+side,1};
            d.Width=d.Height=side;d.MipLevels=d.ArraySize=1;
            d.BindFlags=d.MiscFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(FAILED(gpu->CreateTexture2D(&d,nullptr,&copy))) return false;
            ctx->CopySubresourceRegion(copy.Get(),0,0,0,0,source,0,&region);
            return true;
        }
        HRESULT read(ID3D11DeviceContext* ctx,std::vector<DWORD>& out) {
            if(!copy) return E_FAIL;
            out.resize(side*side);
            D3D11_MAPPED_SUBRESOURCE data{};
            HRESULT hr=ctx->Map(copy.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&data);
            if(FAILED(hr)) return hr;
            for(UINT y=0;y<side;++y) {
                auto row=reinterpret_cast<const DWORD*>(static_cast<BYTE*>(data.pData)+y*data.RowPitch);
                for(UINT x=0;x<side;++x) {
                    DWORD p=row[x];
                    out[y*side+x]=0xff000000u|(rgba?((p&255)<<16)|(p&0xff00)|((p>>16)&255):p);
                }
            }
            ctx->Unmap(copy.Get(),0);
            return S_OK;
        }
        bool write(const std::filesystem::path& path,const std::vector<DWORD>& pixels) const {
            BITMAPINFOHEADER info{};info.biSize=sizeof(info);info.biWidth=side;info.biHeight=-LONG(side);
            info.biPlanes=1;info.biBitCount=32;info.biSizeImage=side*side*4;
            BITMAPFILEHEADER head{};head.bfType=0x4d42;head.bfOffBits=sizeof(head)+sizeof(info);
            head.bfSize=head.bfOffBits+info.biSizeImage;
            HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file==INVALID_HANDLE_VALUE) return false;
            auto put=[&](const void* p,DWORD size) {
                DWORD n=0;
                return WriteFile(file,p,size,&n,nullptr) && n==size;
            };
            bool ok=put(&head,sizeof(head)) && put(&info,sizeof(info)) && put(pixels.data(),info.biSizeImage);
            return CloseHandle(file) && ok;
        }
    };
    Crop game,eye;
    bool requested=false,pending=false;
    int age=0;
    void capture(ID3D11Device* gpu,ID3D11DeviceContext* ctx,ID3D11Texture2D* source,
                 ID3D11RenderTargetView* target,UINT width,UINT height) {
        requested=false;pending=true;
        D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        Texture image;
        target->GetResource(&resource);
        if(SUCCEEDED(resource.As(&image)) && game.queue(gpu,ctx,source,d.Width,d.Height))
            eye.queue(gpu,ctx,image.Get(),width,height);
    }
    // 0 while waiting, +1 on success, -1 if unavailable.
    int save(ID3D11DeviceContext* ctx,const std::filesystem::path& folder,ULONGLONG stamp) {
        if(!pending) return 0;
        std::vector<DWORD> a,b;
        HRESULT hr=eye.read(ctx,b);
        if(SUCCEEDED(hr)) hr=game.read(ctx,a);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING && ++age<90) return 0;
        auto base=L"compare-"+std::to_wstring(stamp);
        bool ok=SUCCEEDED(hr) && game.write(folder/(base+L"-game.bmp"),a) &&
                                  eye.write(folder/(base+L"-eye.bmp"),b);
        *this={};
        return ok?1:-1;
    }
};
}
