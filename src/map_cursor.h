#pragma once
#include <wrl/client.h>
#include <vector>

namespace bvr {
inline bool sameWindow(HWND game,HWND window) {
    return game && window && (window==game || IsChild(game,window) || IsChild(window,game) ||
                               GetAncestor(window,GA_ROOT)==GetAncestor(game,GA_ROOT));
}
// Sample the OS pointer selected by the game. No desktop capture or input
// changes. Only the icon bitmap is transferred, once per shape change.
struct MapCursor {
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    HCURSOR last=nullptr;
    float hotX=0,hotY=0;
    bool active=false;
    unsigned changes=0,print=0;
    int size=0;
    ULONGLONG checked=0;
    // For session.log: why there is no picture.
    const char* state="not asked";
    bool load(ID3D11Device* device,HCURSOR icon) {
        ICONINFO info{};
        state="no image";
        if(!icon || !GetIconInfo(icon,&info)) return false;
        BITMAP bmp{};
        bool colour=info.hbmColor!=nullptr;
        bool ok=GetObjectW(colour?info.hbmColor:info.hbmMask,sizeof bmp,&bmp)!=0;
        if(info.hbmMask) DeleteObject(info.hbmMask);
        if(info.hbmColor) DeleteObject(info.hbmColor);
        int w=bmp.bmWidth,h=bmp.bmHeight/(colour?1:2);
        if(!ok || w<1 || h<1 || w>512 || h>512) return false;
        int n=std::max(w,h);
        std::vector<unsigned> pixels(n*n);
        BITMAPINFO bi{};
        auto& b=bi.bmiHeader;
        b.biSize=sizeof b;b.biWidth=n;b.biHeight=-2*n;b.biPlanes=1;b.biBitCount=32;
        HDC dc=CreateCompatibleDC(nullptr);
        if(!dc) return false;
        void* bits=nullptr;
        HBITMAP dib=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!dib) {DeleteDC(dc);return false;}
        auto old=SelectObject(dc,dib);
        auto data=static_cast<unsigned*>(bits);
        memset(data,0,n*n*4);
        memset(data+n*n,255,n*n*4);
        ok=old && DrawIconEx(dc,0,0,icon,w,h,0,nullptr,DI_NORMAL) &&
                  DrawIconEx(dc,0,n,icon,w,h,0,nullptr,DI_NORMAL);
        GdiFlush();
        // The two backgrounds recover alpha even for monochrome AND masks.
        unsigned visible=0;
        if(ok) for(int i=0;i<n*n;i++) {
            unsigned dark=data[i],light=data[i+n*n];
            int a=255-std::clamp(int(light&255)-int(dark&255),0,255);
            if(!a) continue;
            auto channel=[&](int shift){return std::min(255,int((dark>>shift)&255)*255/a);};
            pixels[i]=(unsigned(a)<<24)|(channel(16)<<16)|(channel(8)<<8)|channel(0);
            if(a>32) ++visible;
        }
        SelectObject(dc,old);DeleteObject(dib);DeleteDC(dc);
        if(!visible) {state="empty image";return false;}
        // Look for a new picture under the same handle, but keep an equal one.
        unsigned sum=2166136261u;
        for(unsigned v:pixels) sum=(sum^v)*16777619u;
        sum=(sum^info.xHotspot)*16777619u;sum=(sum^info.yHotspot)*16777619u;
        if(view && sum==print && size==n) {state="shown";return true;}
        D3D11_TEXTURE2D_DESC d{};
        d.Width=d.Height=n;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Usage=D3D11_USAGE_IMMUTABLE;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        d.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        D3D11_SUBRESOURCE_DATA init{pixels.data(),UINT(n*4),0};
        Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
        state="no texture";
        if(FAILED(device->CreateTexture2D(&d,&init,&tex)) ||
           FAILED(device->CreateShaderResourceView(tex.Get(),nullptr,view.ReleaseAndGetAddressOf()))) return false;
        hotX=(info.xHotspot+.5f)/n;hotY=(info.yHotspot+.5f)/n;
        ++changes;print=sum;size=n;state="shown";
        return true;
    }
    // The game draws in a child of its window. Only the outer window is ever
    // the foreground window, so compare families and not the two handles.
    static bool inFront(HWND game) {return sameWindow(game,GetForegroundWindow());}
    void update(ID3D11Device* device,HWND game,bool wanted) {
        CURSORINFO cur{sizeof(CURSORINFO)};
        const char* missing=!wanted?"not wanted":!inFront(game)?"other window":!GetCursorInfo(&cur)?"no answer":
                            !cur.hCursor?"no cursor":!(cur.flags&CURSOR_SHOWING)?"hidden by the game":nullptr;
        if(missing) {active=false;state=missing;return;}
        const auto now=GetTickCount64();
        if(last==cur.hCursor && now-checked<250) {active=view!=nullptr;return;}
        checked=now;last=cur.hCursor;
        active=load(device,last);
        if(!active) view.Reset();
    }
};
}
