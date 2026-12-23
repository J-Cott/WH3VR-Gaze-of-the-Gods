#pragma once
#include "camera.h"

namespace bvr {
// Every keyboard shortcut of the mod in one place. The Debug page of the VR
// menu lists them and can press those that make sense inside the headset.
struct Shortcut {
    int key;            // Virtual key, zero for a line without a button
    const char* label;  // Printed on the key cap
    const char* text;
    bool run;           // May be tapped in the menu
};
inline constexpr Shortcut shortcuts[]={
    {VK_INSERT,"Insert","Follow unit at shoulder",true},
    {'Z',"Z","Depth / Paired stereo",true},
    {'S',"S","Both eyes every frame",true},
    {'J',"J","Rolling eye refresh",true},
    {'N',"N","Battle or pose clock",true},
    {'Y',"Y","Live HUD panels",true},
    {'U',"U","VR HUD / Original HUD",true},
    {'L',"L","Live head turns",true},
    {'R',"R","Head roll",true},
    {VK_F5,"F5","Motion correction",true},
    {'D',"D","Image alignment",true},
    {'W',"W","XR frame timing",true},
    {'O',"O","Draw rotation",true},
    {'K',"K","Scene camera",true},
    {'I',"I","Scene filter",true},
    {VK_F11,"F11","Sharpening",true},
    {'B',"B","Fast eyes",true},
    {'P',"P","Eye output size",true},
    {'H',"H","Edge squeeze",true},
    {'T',"T","Show frame rates",true},
    {'G',"G","Save comparison",true},
    {VK_OEM_COMMA,", .","Depth strength",false},
    {VK_OEM_MINUS,"- +","View width",false},
    {VK_PRIOR,"PgUp","HUD lift, PgDn lowers",false},
    {'0',"0","Reset view and lens",true},
    {VK_OEM_4,"[  ]","Game zoom, no Ctrl Alt",false},
    {VK_F9,"F9","Recentre",true},
    {VK_F10,"F10","Full HUD",true},
    {'C',"C","Touch / Mouse cursor",true},
    {'F',"F","Flat screen with Touch",false},
    {'M',"M","Scroll wheel WASD",false},
    {'V',"V","Partial VR gamepad",false},
    {VK_F7,"F7","Six second camera test",false},
    {VK_SPACE,"Space","VR on / off, Ctrl only",false},
};
inline constexpr int shortcutCount=int(sizeof(shortcuts)/sizeof(shortcuts[0]));
inline const char* shortcutState(int key,const Settings& s,char (&room)[16]) {
    auto on=[](bool b) {return b?"On":"Off";};
    auto number=[&](const char* format,int n) {snprintf(room,sizeof room,format,n);return (const char*)room;};
    switch(key) {
        case 'Z':return s.stereo==3?"Paired":s.stereo==1?"Depth":s.stereo?"Alternate":"Off";
        case 'S':return !s.paired()?"":s.syncEyes==1?"Steady":s.syncEyes?"Full":"Alternate";
        case 'J':return on(s.paired()?s.rollingEyes:s.fresh);
        case 'N':return s.paired()?(s.eyeClock?"Battle":"Pose"):(s.poseStream?"Stream":"Single");
        case 'Y':return on(s.liveHud);
        case 'L':return on(s.liveLook);
        case 'R':return number("%d%%",s.roll);
        case VK_F5:return on(s.reproject);
        case 'D':return number("%d",s.poseLag);
        case 'W':return s.overlap==Settings::Early?"Early":s.overlap==Settings::AfterSubmit?"Late":"Serial";
        case 'O':return on(s.lateView);
        case 'K':return s.renderCamera?"Auto":"Lua";
        case 'I':return on(s.clean);
        case VK_F11:return number("%d%%",s.sharp);
        case 'B':return on(s.fastEyes);
        case 'P':return number("%d%%",s.eyePercent);
        case 'H':return on(s.sideFit!=0);
        case VK_OEM_COMMA:return number("%d",s.depthStrength);
        case VK_OEM_MINUS:return number("%d%%",s.viewPercent);
        case VK_PRIOR:return number("%d%%",s.hudLift);
        case VK_OEM_4:return number("%d deg",s.fov);
        case 'C':return s.controls.touch?"Touch":"Mouse";
        default:return "";
    }
}
}
