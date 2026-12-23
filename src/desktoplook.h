#pragma once
#include "scroll.h"
#include "deps/openvr_2_12_14.h"

namespace bvr {
// No compositor, swapchains, VR scene or driver installation in desktop mode.
// Only attach on an explicit request, using the loader from SteamVR itself.
struct DesktopLook {
    HMODULE library=nullptr;
    vr::IVRSystem* system=nullptr;
    decltype(&vr::VR_ShutdownInternal) shutdown=nullptr;
    HeadZone zone;
    int error=0;
    ULONGLONG since=0,changed=0;
    V lastPosition{},lastDirection{};
    void close() {
        if(system && shutdown) shutdown();
        if(library) FreeLibrary(library);
        *this={};
    }
    bool start(ULONGLONG now) {
        close();
        if(GetModuleHandleW(L"openvr_api.dll")) {error=-1;return false;}
        wchar_t path[1024]{};DWORD size=sizeof(path);
        if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Valve\\Steam",L"InstallPath",
            RRF_RT_REG_SZ|RRF_SUBKEY_WOW6432KEY,nullptr,path,&size)!=ERROR_SUCCESS) {error=-2;return false;}
        std::wstring dll=std::wstring(path)+L"\\steamapps\\common\\SteamVR\\bin\\win64\\openvr_api.dll";
        library=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!library) {error=-3;return false;}
        auto init=reinterpret_cast<decltype(&vr::VR_InitInternal2)>(GetProcAddress(library,"VR_InitInternal2"));
        auto get=reinterpret_cast<decltype(&vr::VR_GetGenericInterface)>(GetProcAddress(library,"VR_GetGenericInterface"));
        shutdown=reinterpret_cast<decltype(shutdown)>(GetProcAddress(library,"VR_ShutdownInternal"));
        if(!init || !get || !shutdown) {close();error=-4;return false;}
        auto result=vr::VRInitError_None;
        init(&result,vr::VRApplication_Background,nullptr);
        if(result==vr::VRInitError_None) {
            system=static_cast<vr::IVRSystem*>(get(vr::IVRSystem_Version,&result));
            if(!system || result!=vr::VRInitError_None) {shutdown();system=nullptr;}
        }
        if(!system) {close();error=int(result);return false;}
        since=changed=now;
        return true;
    }
    int update(const vr::TrackedDevicePose_t& pose,const PartialConfig& cfg,ULONGLONG now,bool reset) {
        if(!pose.bDeviceIsConnected || !pose.bPoseIsValid || pose.eTrackingResult!=vr::TrackingResult_Running_OK) {
            zone={};return 0;
        }
        auto& m=pose.mDeviceToAbsoluteTracking.m;
        V pos{m[0][3],m[1][3],m[2][3]},f{-m[0][2],-m[1][2],-m[2][2]};
        auto dp=pos-lastPosition,df=f-lastDirection;
        if(dp.dot(dp)>1.e-12f || df.dot(df)>1.e-12f) changed=now;
        lastPosition=pos;lastDirection=f;
        if(now-changed>250) {zone={};return 0;}
        int turn=zone.sample(pos,f,cfg,reset);
        if(zone.centred) since=now;
        return turn;
    }
    struct StickState {
        vr::TrackedDeviceIndex_t device=vr::k_unTrackedDeviceIndexInvalid;
        int axis=-1;
        uint32_t packet=0;
        V position{},direction{};
        ULONGLONG changed=0;
    } sticks[2];
    bool readSticks(StickAxes& out,ULONGLONG now) {
        if(!system) return false;
        vr::VRControllerAxis_t values[2]{};
        for(int i=0;i<2;++i) {
            auto id=system->GetTrackedDeviceIndexForControllerRole(i?vr::TrackedControllerRole_RightHand:vr::TrackedControllerRole_LeftHand);
            if(id==vr::k_unTrackedDeviceIndexInvalid) return false;
            auto& s=sticks[i];
            if(id!=s.device) {
                s={};s.device=id;
                for(int j=0;j<5;++j) {
                    auto prop=vr::ETrackedDeviceProperty(vr::Prop_Axis0Type_Int32+j);
                    int type=system->GetInt32TrackedDeviceProperty(id,prop);
                    if(type==vr::k_eControllerAxis_Joystick) {s.axis=j;break;}
                    if(type==vr::k_eControllerAxis_TrackPad && s.axis<0) s.axis=j;
                }
            }
            vr::VRControllerState_t state{};
            vr::TrackedDevicePose_t pose{};
            if(s.axis<0 || !system->GetControllerStateWithPose(vr::TrackingUniverseSeated,id,&state,sizeof state,&pose)
               || !pose.bDeviceIsConnected || !pose.bPoseIsValid) return false;
            // A held deflection need not advance the packet number. Live pose
            // changes distinguish it from frozen input on desktop transitions.
            auto& m=pose.mDeviceToAbsoluteTracking.m;
            V p{m[0][3],m[1][3],m[2][3]},d{m[0][2],m[1][2],m[2][2]};
            auto dp=p-s.position,dd=d-s.direction;
            if(state.unPacketNum!=s.packet || !s.changed || dp.dot(dp)+dd.dot(dd)>1.e-12f) s.changed=now;
            s.packet=state.unPacketNum;s.position=p;s.direction=d;
            values[i]=state.rAxis[s.axis];
            if(now-s.changed>350 && (std::abs(values[i].x)>.2f || std::abs(values[i].y)>.2f)) return false;
        }
        out={values[0].x,values[0].y,values[1].x,1,values[1].y};
        return true;
    }
    int poll(const PartialConfig& cfg,ULONGLONG now,bool reset) {
        if(!system) return 0;
        vr::VREvent_t event{};
        for(int n=0;n<16 && system->PollNextEvent(&event,sizeof event);++n) {
            if(event.eventType==vr::VREvent_Quit) {close();return 0;}
            if(event.eventType==vr::VREvent_SeatedZeroPoseReset || event.eventType==vr::VREvent_ChaperoneUniverseHasChanged) reset=true;
        }
        vr::TrackedDevicePose_t pose{};
        system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseSeated,0,&pose,1);
        return update(pose,cfg,now,reset);
    }
};
}
