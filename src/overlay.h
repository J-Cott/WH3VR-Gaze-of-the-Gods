#pragma once
#include "wrist.h"
#include "diagram.h"
#include <wrl/client.h>
#include <cstdarg>

namespace bvr {
// The digits 1 to 9 side by side for the unit group boxes.
struct DigitSheet {
    static constexpr int cell=64;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    bool failed=false;
    ID3D11ShaderResourceView* get(ID3D11Device* device) {
        if(srv || failed) return srv.Get();
        failed=true;
        constexpr int w=cell*9,h=cell;
        HDC dc=CreateCompatibleDC(nullptr);
        if(!dc) return nullptr;
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        void* data=nullptr;
        HBITMAP map=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
        if(!map || !data) {if(map) DeleteObject(map);DeleteDC(dc);return nullptr;}
        auto oldMap=SelectObject(dc,map);
        HFONT font=CreateFontA(-46,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,"Times New Roman");
        auto oldFont=SelectObject(dc,font);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
        for(int i=0;i<9;i++) {
            char text[2]={char('1'+i),0};
            RECT r{i*cell,0,(i+1)*cell,h};
            DrawTextA(dc,text,1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        }
        GdiFlush();
        std::vector<BYTE> level(w*h);
        for(int i=0;i<w*h;i++) level[i]=BYTE(static_cast<const DWORD*>(data)[i]>>8);
        SelectObject(dc,oldFont);DeleteObject(font);SelectObject(dc,oldMap);DeleteObject(map);DeleteDC(dc);
        D3D11_TEXTURE2D_DESC d{};
        d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.Format=DXGI_FORMAT_R8_UNORM;
        D3D11_SUBRESOURCE_DATA start{level.data(),w,0};
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        if(SUCCEEDED(device->CreateTexture2D(&d,&start,&texture)))
            device->CreateShaderResourceView(texture.Get(),nullptr,&srv);
        return srv.Get();
    }
};
// Cache the text texture. Controller motion changes the plane and aim dot
// in the projection constants without re-rasterising fonts each frame.
struct Overlay {
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    Board panel;
    SpellMap crop;
    Radar radar;
    UnitInfo stats,tip;
    float reveal=1;
    Dwell dwell;
    float height=0;
    ULONGLONG until=0;
    char notice[96]{};
    bool fighting=false;     // The guide shows the buttons of unit control
    std::string key;
    static constexpr int banner=80;
    void show(const char* format,...) {
        va_list args;
        va_start(args,format);
        vsnprintf(notice,sizeof(notice),format,args);
        va_end(args);
        until=GetTickCount64()+2200;
    }
    static const char* stereo(const Settings& s,bool depth) {
        return s.overview?"HUD":s.stereo==0?"Off":s.stereo==2?"Alternate":s.stereo==3?"Paired":depth?"Depth":"No map";
    }
    bool paint(ID3D11Device* device,ID3D11DeviceContext* ctx,bool menu,const Settings& s,
               XrExtent2Di extent,bool depth,const char* status) {
        constexpr int w=Board::width,h=Board::height;
        if(!srv) {
            D3D11_TEXTURE2D_DESC d{};
            d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
            d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
            if(FAILED(device->CreateTexture2D(&d,nullptr,texture.ReleaseAndGetAddressOf())) ||
               FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&srv))) return false;
        }
        HDC dc=CreateCompatibleDC(nullptr);
        if(!dc) return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        void* data=nullptr;
        HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
        if(!bitmap) {DeleteDC(dc);return false;}
        auto old=SelectObject(dc,bitmap);
        SetBkMode(dc,TRANSPARENT);
        auto box=[&](int x,int y,int dx,int dy,COLORREF color) {
            RECT area{x,y,x+dx,y+dy};
            SetDCBrushColor(dc,color);
            FillRect(dc,&area,(HBRUSH)GetStockObject(DC_BRUSH));
        };
        auto label=[&](int x,int y,int dx,int dy,int size,COLORREF color,const char* value,UINT alignment=DT_CENTER) {
            HFONT f=CreateFontA(-size,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                                CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,"Georgia");
            auto prev=SelectObject(dc,f);
            SetTextColor(dc,color);
            RECT r{x,y,x+dx,y+dy};
            DrawTextA(dc,value,-1,&r,alignment|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
            SelectObject(dc,prev);
            DeleteObject(f);
        };
        constexpr auto ink=RGB(26,14,14),gold=RGB(245,198,122),ivory=RGB(255,241,211),bronze=RGB(153,96,55);
        // Patinated edges and slightly irregular lacquer. The background is
        // cached with the labels and never regenerated for ordinary ray motion.
        int rows=menu?h:banner;
        auto pixels=static_cast<DWORD*>(data);
        for(int y=0;y<rows;y++) for(int x=0;x<w;x++) {
            unsigned n=(y*w+x)*2654435761u;
            int grain=int((n^(n>>13))%6);
            int glow=std::max(0,35-std::abs(w/2-x)/16-y/8);
            pixels[y*w+x]=RGB(24+grain+glow/4,19+grain+glow/6,29+grain+glow);
        }
        auto frame=[&](int x,int y,int dx,int dy,COLORREF col) {
            box(x+4,y,dx-8,2,col);box(x+4,y+dy-2,dx-8,2,col);
            box(x,y+4,2,dy-8,col);box(x+dx-2,y+4,2,dy-8,col);
            for(int a:{x+2,x+dx-5}) for(int b:{y+2,y+dy-5}) box(a,b,3,3,col);
        };
        auto tile=[&](int x,int y,int dx,int dy,bool hot,bool red) {
            box(x+2,y+3,dx,dy,RGB(10,5,5));
            frame(x,y,dx,dy,hot?gold:bronze);
            frame(x+3,y+3,dx-6,dy-6,hot?RGB(213,125,64):RGB(85,47,34));
            for(int j=5;j<dy-5;++j) {
                int t=100*j/dy;
                int shine=std::max(0,23-t)*3+std::max(0,t-65);
                auto col=red||hot?RGB((hot?143:87)+shine,10+shine/3,12+shine/4):
                    RGB(39+shine/3,24+shine/4,22+shine/5);
                box(x+5,y+j,dx-10,1,col);
            }
            box(x+10,y+5,dx-20,2,hot?ivory:red?RGB(206,132,89):RGB(120,74,47));
        };
        frame(1,1,w-2,rows-2,gold);frame(5,5,w-10,rows-10,bronze);
        if(!menu) {
            label(12,0,w-24,banner,strlen(status)>44?28:34,ivory,status);
        } else {
            tile(20,18,w-40,64,false,true);
            label(36,18,w-72,64,37,ivory,panel.debug?"Debug":panel.options?"Options":panel.guide?"Controls":panel.laser?"Laser & Hands":panel.controls?"Controllers":"Camera");
            label(48,18,252,34,26,gold,"WH3VR",DT_LEFT);
            label(48,49,252,28,20,ivory,"Gaze of the Gods",DT_LEFT);
            label(w-273,18,222,64,25,ivory,"Y    Close",DT_RIGHT);
            constexpr int tabTall=Board::tabPitch-Board::gap;
            for(int i=0;i<Board::tabs;++i) {
                int y=Board::top+Board::tabPitch*i;
                bool hit=panel.hover==Board::tabCommand(i);
                auto color=panel.tab()==i?ivory:gold;
                auto bg=ink;
                tile(20,y,96,tabTall,hit,panel.tab()==i);
                if(panel.tab()==i) box(12,y+15,4,62,gold);
                y+=6;
                SetViewportOrgEx(dc,16,0,nullptr);
                if(i==4) {
                    // Three sliders.
                    auto prev=SelectObject(dc,GetStockObject(DC_BRUSH));
                    auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
                    for(int k=0;k<3;k++) {
                        const int ly=y+24+k*16,knob=k==1?62:k?40:46;
                        box(30,ly-1,46,3,color);
                        SetDCBrushColor(dc,bg);Ellipse(dc,knob-8,ly-8,knob+9,ly+9);
                        SetDCBrushColor(dc,color);Ellipse(dc,knob-6,ly-6,knob+7,ly+7);
                    }
                    SelectObject(dc,pen);SelectObject(dc,prev);
                } else if(i==5) {
                    // A small beetle with six legs and two feelers.
                    auto pen=CreatePen(PS_SOLID,3,color);
                    auto oldPen=SelectObject(dc,pen);
                    auto prev=SelectObject(dc,GetStockObject(DC_BRUSH));
                    auto leg=[&](int x,int a,int tx,int b) {MoveToEx(dc,x,a,nullptr);LineTo(dc,tx,b);};
                    for(int side:{-1,1}) {
                        leg(52+side*10,y+34,52+side*25,y+25);
                        leg(52+side*12,y+43,52+side*28,y+43);
                        leg(52+side*10,y+52,52+side*24,y+62);
                        leg(52+side*4,y+22,52+side*13,y+12);
                    }
                    SetDCBrushColor(dc,color);
                    Ellipse(dc,44,y+17,61,y+32);Ellipse(dc,38,y+27,67,y+66);
                    SelectObject(dc,prev);SelectObject(dc,oldPen);DeleteObject(pen);
                    box(51,y+32,3,32,bg);
                    for(int side:{-1,1}) for(int k:{40,51}) box(51+side*7,y+k,4,4,bg);
                } else if(i==3) {
                    for(int side:{-1,1}) for(int k=0;k<22;k++) {
                        int x=52+side*(k+2),t=y+22-k/5;
                        box(x,t,1,36,color);
                        if(k>3 && k<18) for(int line=0;line<3;line++) box(x,t+9+line*7,1,2,bg);
                    }
                    box(51,y+24,3,37,color);
                } else if(!i) {
                    box(32,y+27,42,29,color);box(41,y+21,19,8,color);
                    auto prev=SelectObject(dc,GetStockObject(DC_BRUSH));
                    SetDCBrushColor(dc,bg);
                    Ellipse(dc,43,y+31,64,y+52);
                    SelectObject(dc,prev);
                } else if(i==2) {
                    auto prev=SelectObject(dc,GetStockObject(DC_BRUSH));
                    auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
                    SetDCBrushColor(dc,color);Ellipse(dc,33,y+21,72,y+60);
                    SetDCBrushColor(dc,bg);Ellipse(dc,37,y+25,68,y+56);
                    SelectObject(dc,pen);SelectObject(dc,prev);
                    for(int n:{14,52}) {box(50,y+n,4,14,color);box(12+n,y+38,14,4,color);}
                    box(49,y+37,6,6,color);
                } else {
                    box(29,y+27,47,24,color);box(29,y+51,11,7,color);box(65,y+51,11,7,color);
                    box(35,y+37,13,4,bg);box(40,y+32,4,13,bg);
                    box(57,y+39,5,5,bg);box(65,y+33,5,5,bg);
                }
                SetViewportOrgEx(dc,0,0,nullptr);
            }
            const auto& c=s.controls;
            if(panel.debug) {
                label(Board::margin,94,2*Board::tile+Board::gap,34,22,gold,"Hold Ctrl + Alt and press the key, or tap a line here");
                for(int i=0;i<shortcutCount;++i) {
                    const auto& k=shortcuts[i];
                    int x=Board::margin+i/Board::listRows*(Board::tile+Board::gap);
                    int y=Board::listTop+i%Board::listRows*Board::listPitch;
                    bool hot=panel.item==i && panel.hover==Command::DebugItem;
                    if(hot) box(x,y,Board::tile,Board::listPitch-2,RGB(143,26,22));
                    box(x,y+Board::listPitch-2,Board::tile,1,RGB(92,56,38));
                    const int cap=78;
                    if(k.run) {frame(x+4,y+3,cap,Board::listPitch-8,hot?ivory:bronze);}
                    label(x+4,y+1,cap,Board::listPitch-4,20,k.run?ivory:gold,k.label);
                    char room[16];
                    const char* value=shortcutState(k.key,s,room);
                    label(x+cap+14,y,Board::tile-cap-(*value?100:20),Board::listPitch-2,19,k.run?ivory:RGB(190,170,146),k.text,DT_LEFT);
                    label(x+Board::tile-90,y,84,Board::listPitch-2,19,gold,value,DT_RIGHT);
                }
                box(34,743,w-68,2,bronze);
                label(20,748,w-40,58,*status?24:20,*status?gold:ivory,*status?status:"Insert needs a selected unit. The right stick then sets the height.");
            } else if(panel.guide) {
                // Both controllers as the player sees them, with a line from
                // every button to its job. Jobs that need the left grip stand
                // in brackets, in the colour of that button.
                const COLORREF grip=RGB(92,232,208),line=RGB(214,186,148);
                struct Entry {ControllerPicture::Spot spot;const char* name;const char* job;const char* held;};
                const bool modifies=c.modifier==Controls::Grip;
                char walk[40],turn[40],walkHeld[40],turnHeld[40];
                sprintf_s(walk,"%s",c.role(c.left));sprintf_s(turn,"%s",c.role(c.right));
                sprintf_s(walkHeld,"(%s)",c.role(c.altLeft));sprintf_s(turnHeld,"(%s)",c.role(c.altRight));
                const Entry unitLists[2][7]={{
                    {ControllerPicture::Stick,"Thumbstick","Walk where you look",""},
                    {ControllerPicture::Stick,"Press thumbstick","Sprint on / off",""},
                    {ControllerPicture::Upper,"Y button","This VR menu",""},
                    {ControllerPicture::System,"Menu button","Fly / land","(Leave the unit)"},
                    {ControllerPicture::Lower,"X button","Hold: R stick picks","trigger casts"},
                    {ControllerPicture::Grip,"Left grip","Block and parry","( ) with a button"},
                    {ControllerPicture::Trigger,"Left trigger","Lock on",""}},{
                    {ControllerPicture::Stick,"Thumbstick","Turn, nearer, further",""},
                    {ControllerPicture::Stick,"Press thumbstick","First / third person",""},
                    {ControllerPicture::Upper,"B button","Melee / ranged",""},
                    {ControllerPicture::System,"Meta button","Quest home",""},
                    {ControllerPicture::Lower,"A button","Jump attack",""},
                    {ControllerPicture::Grip,"Swing the hand","Strike with the sword",""},
                    {ControllerPicture::Trigger,"Right trigger","Strike, fire, cast",""}}};
                const Entry battleLists[2][7]={{
                    {ControllerPicture::Stick,"Thumbstick",walk,modifies?walkHeld:""},
                    {ControllerPicture::Stick,"Press thumbstick","Hold to move faster","(VR on / off)"},
                    {ControllerPicture::Upper,"Y button","This VR menu","(Hide the HUD)"},
                    {ControllerPicture::System,"Menu button","Show ranges (Space)",c.playUnit?"(Control the unit)":"(Unit camera)"},
                    {ControllerPicture::Lower,"X button","Hold to add units",""},
                    {ControllerPicture::Grip,"Left grip","Hold for the jobs","in ( )"},
                    {ControllerPicture::Trigger,"Left trigger","Queue orders / cast","(Alt orders)"}},{
                    {ControllerPicture::Stick,"Thumbstick",turn,modifies && c.altRight!=Controls::Disabled?turnHeld:""},
                    {ControllerPicture::Stick,"Press thumbstick","Hold for the full HUD","(Tactical map)"},
                    {ControllerPicture::Upper,"B button","Select / drag",""},
                    {ControllerPicture::System,"Meta button","Quest home",""},
                    {ControllerPicture::Lower,"A button","Order / drag",""},
                    {ControllerPicture::Grip,"Right grip","Order / drag",""},
                    {ControllerPicture::Trigger,"Right trigger","Select / drag",""}}};
                const auto& lists=fighting?unitLists:battleLists;
                constexpr int first=108,step=80,labelWide=206,art=152,below=592;
                const int artX[2]={Board::margin+labelWide+8,w-20-labelWide-8-ControllerPicture::width};
                auto stroke=[&](std::initializer_list<POINT> at,COLORREF col,int wide) {
                    auto pen=CreatePen(PS_SOLID,wide,col);auto oldPen=SelectObject(dc,pen);
                    Polyline(dc,at.begin(),int(at.size()));SelectObject(dc,oldPen);DeleteObject(pen);
                };
                for(int hand=0;hand<2;hand++) {
                    label(artX[hand],first-2,ControllerPicture::width,38,27,ivory,hand?"RIGHT":"LEFT");
                    GdiFlush();
                    const auto& picture=ControllerPicture::get(hand!=0);
                    picture.paint(static_cast<DWORD*>(data),w,artX[hand],art);
                    for(int i=0;i<7;i++) {
                        const auto& e=lists[hand][i];
                        const bool isGrip=!hand && e.spot==ControllerPicture::Grip;
                        const auto col=isGrip?grip:line;
                        const POINT spot{artX[hand]+LONG(picture.spots[e.spot][0]),art+LONG(picture.spots[e.spot][1])};
                        int x=hand?w-20-labelWide:Board::margin,y=first+i*step;
                        UINT side=hand?DT_LEFT:DT_RIGHT;
                        // A dark edge keeps the lines apart from the model.
                        auto lead=[&](std::initializer_list<POINT> at) {stroke(at,ink,5);stroke(at,col,2);};
                        if(i<5) {
                            // Out of the side of the label and over to the button.
                            const int edge=hand?x-5:x+labelWide+5,turnX=edge+(hand?-10:10);
                            lead({{edge,y+13},{turnX,y+13},spot});
                        } else {
                            // The trigger and grip face the other hand: labels underneath.
                            const int k=hand?(i==5?3:2):(i==5?0:1);
                            x=Board::margin+k*202;y=below;side=DT_CENTER;
                            const int middle=x+101;
                            if(i==5) lead({{middle,y-4},{middle,y-26},{spot.x,y-88},spot});
                            else {
                                const int lane=w/2+(Board::margin-20)/2+(hand?9:-9);
                                lead({{middle,y-4},{middle,y-26},{lane,y-52},{lane,spot.y+34},spot});
                            }
                        }
                        const int wide=i<5?labelWide:202;
                        label(x,y,wide,26,21,isGrip?grip:gold,e.name,side);
                        label(x,y+25,wide,25,19,ivory,e.job,side);
                        if(*e.held) label(x,y+49,wide,25,19,isGrip?ivory:grip,e.held,side);
                        auto prev=SelectObject(dc,GetStockObject(DC_BRUSH));auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
                        SetDCBrushColor(dc,ink);Ellipse(dc,spot.x-6,spot.y-6,spot.x+7,spot.y+7);
                        SetDCBrushColor(dc,isGrip?grip:gold);Ellipse(dc,spot.x-4,spot.y-4,spot.x+5,spot.y+5);
                        SelectObject(dc,pen);SelectObject(dc,prev);
                    }
                }
                box(34,732,w-68,2,bronze);
                label(16,738,w-32,30,20,grip,fighting?"Raise the sword and hold it for a moment: the next blow is a heavy one":
                    "Hold the left grip for every command in ( )     Exit menu: Y, then Game menu");
                label(16,772,w-32,34,18,ivory,fighting?"Sword across your face: guard   /   In ranged mode and for spells the right hand aims":c.touch?"Look at a blue wrist ring: abilities (left), magic (right)   Both hands up: minimap   X + number: group":"Mouse active     /     Controllers > Cursor for Touch");
            } else {
            const char* titles[]={"Full HUD","Recenter","Zoom out","Zoom in","Depth -","Depth +",
                                  "Stereo mode",s.eyePercent==40?"Eye output   /   Test":"Eye output","Head roll",s.paired()?"Rolling refresh":"Steady refresh","Head smoothing","Pointer smoothing"};
            const char* options[]={"Cursor","Wrist actions","Left stick","Right stick","Hold modifier","Head select",
                                   "Held  /  Left stick","Held  /  Right stick","Hands","Minimap","Head smoothing","Pointer smoothing"};
            const char* roles[]={c.touch?"Touch":"Mouse",c.magic?"On":"Off",c.role(c.left),c.role(c.right),c.mod(),!c.dwell?"Off":!c.magic||!c.touch?"Paused":"On  /  1 sec",
                                 c.role(c.altLeft),c.role(c.altRight),c.model==Controls::Quest?"Quest":c.model==Controls::Bones?"Skeleton":"Hidden",c.radar?"Both hands":"Off",c.strengths[c.headSmooth],c.strengths[c.aimSmooth]};
            const char* choiceTitles[]={"Unit card bar","Start battles in","HUD layout","Reset HUD","L grip + Menu","Sword swings",
                                        "Scene detail","Scene filter","HUD in Paired","Both eyes every frame","Head smoothing","Pointer smoothing"};
            const char* choiceValues[]={c.fadeBar?"See-through when idle":"Always solid",c.autoStart?"VR":"Desktop",
                                        c.locked?"Locked":"Unlocked","Size + position",c.playUnit?"Control the unit":"Unit camera only",c.swordArm?"Motion controlled":"Trigger only",
                                        Settings::modes[s.detail],s.clean?"On":"Off",s.liveHud?"Flat and live":"In the 3D picture",
                                        s.syncEyes==1?"Steady edges":s.syncEyes?"Full motion":"Off",c.strengths[c.headSmooth],c.strengths[c.aimSmooth]};
            const auto& l=c.laser;
            const char* beamTitles[]={"Laser colour","Beam width","Range","Reticle","Model pitch","Model yaw",
                                       "Model roll","Ghost opacity","Reset visuals","Reset controls","Head smoothing","Pointer smoothing"};
            char pitch[16],yaw[16],roll[16];
            sprintf_s(pitch,"%d deg",Laser::signedDegrees(l.pitch));
            sprintf_s(yaw,"%d deg",Laser::signedDegrees(l.yaw));
            sprintf_s(roll,"%d deg",Laser::signedDegrees(l.roll));
            const char* beamValues[]={Laser::colours[l.colour],Laser::widths[l.width],Laser::ranges[l.range],
                                      Laser::sights[l.reticle],pitch,yaw,roll,Laser::levels[l.opacity],"Laser + hands","Layout",c.strengths[c.headSmooth],c.strengths[c.aimSmooth]};
            char zoom[16],strength[16],size[32];
            sprintf_s(zoom,"%d%%",s.viewPercent);
            sprintf_s(strength,"%d",s.depthStrength);
            sprintf_s(size,"%d%%   %dx%d",s.eyePercent,extent.width,extent.height);
            const char* values[]={s.overview?"On":"Off","",zoom,zoom,strength,strength,stereo(s,depth),
                                  size,rollName(s.roll),(s.paired()?s.rollingEyes:s.fresh)?"On":"Off",c.strengths[c.headSmooth],c.strengths[c.aimSmooth]};
            for(int i=0;i<12;++i) {
                int x=Board::margin+(i%2)*(Board::tile+Board::gap);
                int y=Board::top+(i/2)*Board::pitch;
                auto choice=Board::button(i/2,i%2,panel.controls,panel.laser,panel.options);
                bool active=panel.hover==choice;
                int dx=Board::tile,dy=Board::pitch-Board::gap;
                if(angleEdit(choice)) {
                    auto minus=i==4?Command::PitchDown:i==5?Command::YawDown:Command::RollDown;
                    bool down=panel.hover==minus;
                    tile(x,y,dx,dy,false,false);
                    tile(x,y,70,dy,down,true);tile(x+dx-70,y,70,dy,active,true);
                    label(x,y,70,dy,45,ivory,"-");
                    label(x+dx-70,y,70,dy,40,ivory,"+");
                    label(x+70,y+6,dx-140,37,26,gold,beamTitles[i]);
                    label(x+70,y+39,dx-140,45,33,ivory,beamValues[i]);
                    continue;
                }
                bool action=(!panel.controls && !panel.laser && !panel.options && i>=1 && i<=5) ||
                            (panel.laser && (i==8 || i==9)) || (panel.options && i==3);
                tile(x,y,dx,dy,active,action);
                auto title=panel.options?choiceTitles[i]:panel.laser?beamTitles[i]:panel.controls?options[i]:titles[i];
                auto value=panel.options?choiceValues[i]:panel.laser?beamValues[i]:panel.controls?roles[i]:values[i];
                if(!*value) label(x,y,dx,dy,33,ivory,title);
                else {
                    label(x+22,y+7,dx-44,36,26,active?ivory:gold,title,DT_LEFT);
                    label(x+22,y+39,dx-44,45,choice==Command::Quality?29:33,ivory,value,DT_LEFT);
                }
                if(i>=10) {
                    int amount=i==10?c.headSmooth:c.aimSmooth;
                    for(int k=0;k<5;k++) {
                        int n=12+5*k;
                        box(x+dx-123+k*20,y+72-n,14,n,k<amount?gold:RGB(103,70,55));
                    }
                } else if(panel.laser && !i) {
                    auto v=Laser::palette[l.colour];
                    box(x+dx-68,y+35,40,26,RGB(int(255*sqrtf(v.x)),int(255*sqrtf(v.y)),int(255*sqrtf(v.z))));
                } else if(panel.laser && i==1) {
                    int thick=2+3*l.width;
                    box(x+dx-90,y+48-thick/2,62,thick,gold);
                } else if(!action) {
                    for(int j=0;j<12;j++) box(x+dx-48+j,y+42+j,24-j*2,1,active?ivory:RGB(238,106,58));
                }
            }
            box(34,743,w-68,2,bronze);
            bool camera=!panel.controls && !panel.laser && !panel.options;
            label(camera?486:20,748,camera?222:w-40,58,camera?14:strlen(status)>40?19:24,*status?gold:ivory,*status?status:panel.options?"Unit bar, start, layout, minimap and smoothing are remembered":panel.laser?"Tap for one degree     /     Hold to keep adjusting":panel.controls?
                (c.touch?"Hold R stick   Full HUD       L grip + R stick   Tactical map":"Choose Touch under Gamepad > Cursor for wrist actions"):
                "");
            if(!panel.laser && !panel.controls && !panel.options) {
                tile(20,751,246,50,panel.hover==Command::LiveLook,s.liveLook);
                label(20,751,246,50,23,ivory,s.liveLook?"Live turns   On":"Live turns   Off");
                tile(276,751,200,50,panel.hover==Command::GameMenu,true);
                label(276,751,200,50,23,ivory,"Game menu");
                tile(716,751,224,50,panel.hover==Command::Compare,true);
                label(716,751,224,50,24,ivory,"Save comparison");
            }
            }
        }
        GdiFlush();
        ctx->UpdateSubresource(texture.Get(),0,nullptr,data,w*4,0);
        SelectObject(dc,old);
        DeleteObject(bitmap);
        DeleteDC(dc);
        return true;
    }
    bool update(ID3D11Device* device,ID3D11DeviceContext* ctx,const Wrist& wrist,Pose viewer,
                const Settings& s,XrExtent2Di extent,bool depth) {
        height=0;crop={};radar={};stats={};dwell={};
        if(fighting!=wrist.fighting) {fighting=wrist.fighting;key.clear();}
        if(wrist.mapVisible && wrist.visible && wrist.mapCrop.valid()) {
            height=1;panel=wrist.panel;radar=wrist.mapCrop;reveal=wrist.reveal;return true;
        }
        if(wrist.magic && wrist.visible && wrist.crop.valid()) {
            height=1;panel=wrist.panel;crop=wrist.crop;dwell=wrist.dwell;stats=wrist.info;
            return true;
        }
        const char* status=GetTickCount64()<until?notice:"";
        const bool menu=wrist.visible;
        if(!menu && !*status) return true;
        char state[320];
        if(menu) {
            panel=wrist.panel;
            sprintf_s(state,"menu/%d/%d/%d/%d/%d/%s/%d/%d/%d/%d/%d/%d/%d/%d/%d/%d/%d/%d/%s",s.detail+int(s.clean)*4,s.eyePercent,int(panel.hover),s.viewPercent,
                      s.depthStrength,stereo(s,depth),extent.width,extent.height,s.roll,int(s.paired()?s.rollingEyes:s.fresh)+2*int(s.liveLook),
                      panel.tab(),s.controls.code(),s.controls.extras(),s.controls.laser.code(),s.controls.laser.angles(),s.controls.headSmooth,s.controls.aimSmooth,int(s.controls.locked)+2*s.controls.options()+8*s.syncEyes+32*int(s.liveHud),status);
        } else {
            panel={};
            panel.origin=viewer.pos+viewer.axes.forward*1.4f-viewer.axes.up*.39f;
            panel.right=viewer.axes.right*1.04f;
            panel.up=viewer.axes.up*(1.04f*banner/Board::width);
            sprintf_s(state,"info/%s",status);
        }
        std::string now=state;
        if(menu && panel.debug) {
            now+="/"+std::to_string(panel.item);
            char room[16];
            for(const auto& k:shortcuts) {now+=',';now+=shortcutState(k.key,s,room);}
        }
        if(key!=now) {
            if(!paint(device,ctx,menu,s,extent,depth,status)) return false;
            key=now;
        }
        height=menu?1.f:float(banner)/Board::height;
        return true;
    }
    void project(Projection& p,const XrView& view) const {
        if(height<=0 || (!srv && !crop.valid() && !radar.valid())) return;
        if(radar.valid()) {
            p.magic[0]=radar.x;p.magic[1]=radar.y;p.magic[2]=radar.dx;p.magic[3]=radar.dy;
            p.timer[0]=p.timer[1]=-1;p.timer[2]=reveal;p.timer[3]=-1;
        }
        if(crop.valid()) {
            p.magic[0]=crop.x;p.magic[1]=crop.y;p.magic[2]=crop.dx;p.magic[3]=crop.dy;
            p.info[0]=stats.x;p.info[1]=stats.y;p.info[2]=stats.dx;p.info[3]=stats.dy;
            if(tip.valid()) {p.tip[0]=tip.x;p.tip[1]=tip.y;p.tip[2]=tip.dx;p.tip[3]=tip.dy;}
            p.timer[0]=dwell.u;p.timer[1]=dwell.v;p.timer[2]=dwell.progress;p.timer[3]=dwell.slot?1.f:0.f;
        }
        auto axes=head(view.pose.orientation);
        auto put=[&](float* out,V value,float w) {
            V a=axes.local(value);
            out[0]=a.x;out[1]=a.y;out[2]=a.z;out[3]=w;
        };
        put(p.board,panel.origin-vec(view.pose.position),height);
        put(p.boardRight,panel.right*(1/panel.right.dot(panel.right)),panel.u);
        put(p.boardUp,panel.up*(1/panel.up.dot(panel.up)),panel.v);
    }
};
}
