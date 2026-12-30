# WH3VR - Gaze of the Gods

<img width="3240" height="2160" alt="Jib_Mix_Moss0_2026-12-232" src="https://github.com/user-attachments/assets/bdeddc47-f085-4f0d-bb57-9186827edf5e" />


Play **Total War: WARHAMMER III** battles in full 3D VR with motion controls (the way it was meant to be played!)

Look around with your head, fly over the armies, and give orders with a laser pointer. Drop to shoulder height behind any unit. Look at the ring of magic behind your hand to open its spells.

**This is an early alpha, made by a fan.** It works in single-player battles. The **campaign map** and **fighting as one unit** have just been added and are still first versions.

## Download

Get the newest **WH3VR-Gaze-of-the-Gods-...-win64.zip** from the [Releases page](../../releases).

## What you need

- Total War: WARHAMMER III on Steam, on 64-bit Windows
- A PC VR headset with Touch-style controllers and an OpenXR runtime (I have been using Quest 3 and Virtual Desktop App Via USB-3 for my testing)
- [ReShade](https://reshade.me/) 6.8 or newer, **with full add-on support**
- The [Microsoft Visual C++ x64 runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe). Most gaming PCs have it already.
- A strong PC. The game has to draw a full battle for VR.

So far it has only been tested on **one PC with a Quest 3 and Virtual Desktop**, using Virtual Desktop's own OpenXR runtime (VDXR). Other headsets may work. Please [tell me](../../issues) how it goes.

## Install

1. **Install ReShade.** On [reshade.me](https://reshade.me/) choose the download *with full add-on support*. Run it, select Warhammer3.exe and choose DirectX 10/11/12. When it offers effect packages, keep the **standard effects**. The mod uses one of them to read the depth of the scene. You can leave every effect unticked in the game.
2. **Close the game.** Unzip the download and run **WH3VR-Gaze-of-the-Gods-Setup.exe**.
3. Check that it found your game folder, then choose **Install alpha**.
4. In the game's graphics settings use DirectX 11 and turn HDR off.
<img width="1237" height="1075" alt="image" src="https://github.com/user-attachments/assets/d2d946e2-128c-4525-8e96-3bbf0d4071d4" />
Windows may warn you because the installer is not signed: choose **More info > Run anyway** if you are happy to. It downloads nothing and does not change the game's own files. All the source is on this page, and each release lists a SHA-256 checksum.



New in Beta 0.47.1

Individual unit controls in 3D VR with motion activated attacks/blocking:

<img width="3540" height="1971" alt="image" src="https://github.com/user-attachments/assets/a584ff07-c8ec-48f3-8fc8-382393351478" />
Requires these mods:
.

<img width="731" height="170" alt="image" src="https://github.com/user-attachments/assets/d9ef8e20-e551-4880-877f-c37fc8599311" />

## Play

1. Connect your headset. With Virtual Desktop, choose VDXR as the OpenXR runtime.
2. Start a single-player custom battle and wait until you can deploy your units.
3. Press **Ctrl + Space** on the keyboard, or hold the **left grip and click the left stick**. Do the same to leave VR.

**Features**

6 different levels of VR for comfort and performance:

Recommended - Full stereoscopic VR mode dual eyes every frame (3D looks the best and smoothest, requires a powerful GPU) **Ctrl + Spacebar**
 
Virtual desktop mode, with updated controls **Ctrl + Alt + M**
 
Partial VR mode (like virtual desktop but with more controls available) - **Ctrl + Alt + F**
 
 VR mode flat (better performance) **Ctrl + Alt + Z** toggles 3D eye modes
 
  VR mode depth estimate (better performance, with some 3D depth)
  
 VR mode dual eyes (worst performance, but better compatibility)


![Every button on both controllers](docs/controls.png)


- **Fly** with the left stick. **Turn and change height** with the right stick.
- **Select** with the right trigger. **Give orders** with the right grip or A.
- **Y** opens the VR menu. The book icon shows the picture above. The camera icon has **Recenter** and the game's exit menu.
- **Look at the blue ring** behind a hand to open its wheel: abilities on the left, magic on the right.
- **Hold X and click a number** above the unit cards to make a unit group. Click the number to select it.
- **Tap Menu** to show ranges and orders, and again to hide them.
- **Left grip + Menu** takes control of the selected unit, or drops you to shoulder height behind it. See **Fight as one unit** below.

Choose to control with VR controllers, ghostly God hands or hidden hands.
<img width="1307" height="1467" alt="image" src="https://github.com/user-attachments/assets/23198d19-c7c0-4fce-b48b-5c7f1332154e" />

A quick glance at the wrist magic and ability selection portals (with eye gaze or controller pointer) makes selecting spells super quick and easy
<img width="1112" height="1792" alt="image" src="https://github.com/user-attachments/assets/542909b9-cc3f-4f1d-b6de-828bf4a6082b" />

Dozens of performance and comfort options available
<img width="1370" height="1147" alt="image" src="https://github.com/user-attachments/assets/5e0c8a91-6f90-44b7-a334-daf184c728b2" />

Play with full motion controls or a combination of mouse and controller in separate hands
<img width="993" height="848" alt="image" src="https://github.com/user-attachments/assets/66f7f325-cf43-490e-8d49-df4e18b59d08" />

Customise the look of your pointer and hands
<img width="955" height="903" alt="image" src="https://github.com/user-attachments/assets/88718e01-070e-4d9a-b68b-78b5768ffb17" />

Flexible control scheme
<img width="1096" height="916" alt="image" src="https://github.com/user-attachments/assets/7facc226-9d3c-41c4-a3da-acb6e3ee7d60" />

Scalable and movable HUD elements for comfort and HMD resolution differences
<img width="705" height="590" alt="image" src="https://github.com/user-attachments/assets/af18f6bf-11f1-4270-be6e-ab6bb597e2c2" />

Hold up both hands in front of you to unroll the mini map
<img width="1288" height="1317" alt="image" src="https://github.com/user-attachments/assets/a33e1097-3283-4e0b-ba5a-2b7dbe58caf9" />


### Fight as one unit

With two more mods you can play one of your own men in third or first person: [Derpy's Third-Person Battles](https://steamcommunity.com/sharedfiles/filedetails/?id=3822187184) and [memreader Plus](https://steamcommunity.com/sharedfiles/filedetails/?id=3811098873). Subscribe to both and tick them in the game's launcher.

![The buttons while you control a unit](docs/unit-controls.png)

1. Select a unit in battle and press **left grip + Menu**. Do the same to leave it.
2. **Walk** with the left stick, towards where you look. Click the stick to sprint. **Turn** with the right stick, and push it up or down to come closer or step back.
3. **Swing your right hand** to strike. Raise the sword and hold it for a moment, and the next blow is a heavy one.
4. **Guard** with the left grip, or hold the sword across your face. Do it just before a blow lands to parry it.
5. **Click the right stick** for first person. **B** changes between melee and ranged. Aim shots with the laser and pull the right trigger.

Make some room around you first, and use the wrist straps.

### On the campaign map

Load a single-player campaign and start VR on the map in the same way. The sticks, the laser, the right trigger and the right grip or A work as in battle: select an army with the trigger, then send it with the grip. **Hold the right stick in** to see the whole screen flat, which is the easiest way to read small text. Screens such as diplomacy or technology appear flat by themselves. Start VR again after a battle has loaded or ended. A ring on the ground marks the exact spot that a click will hit. If it is red with a cross, turn your head a little first. Click the name of a settlement or the card of an army to go there. If a panel is hard to see, click the padlock beside it and drag it by the striped handle.

## If something is wrong

- **It feels uncomfortable:** stop straight away with Ctrl + Space.
- **Nothing happens on Ctrl + Space:** click on the game window first. Then check that ReShade opens in the game with the Home key and lists WH3VR under Add-ons.
- **The world looks flat:** ReShade needs its Generic Depth add-on switched on and at least one effect file loaded.
- **It stutters:** open Y > camera icon and lower **Eye output**, or lower the game's graphics settings.
- **Edges flicker, or moving units look choppy:** press Ctrl + Alt + S to step through the three picture modes.

The [full guide](GUIDE.md) covers every setting. To report a problem, open an [issue](../../issues) and say which headset, graphics card and version you have.

## Before multiplayer

**Do not use this in multiplayer.** Close the game, run Setup again and choose **Remove** first. The mod loads by itself and does not appear in the launcher's mod list.

## For developers

Lua scripts move the game camera, and a ReShade add-on in C++ builds the picture for both eyes and sends it to OpenXR. Build it with `build.ps1`. See the [guide](GUIDE.md#build-and-test), [change log](CHANGELOG.md) and [roadmap](ROADMAP.md).

## Credits

Unit control works through [Derpy's Third-Person Battles](https://github.com/DerpyNewb/derpy-third-person-battles) by DerpyNewb and [memreader Plus](https://github.com/PKozdra/memreader_plus) by PKozdra, both under the MIT licence. They are separate mods and are not included here. Built with [ReShade](https://github.com/crosire/reshade), [OpenXR](https://github.com/KhronosGroup/OpenXR-SDK) and [OpenVR](https://github.com/ValveSoftware/openvr). The Quest controller models are simplified from [WebXR Input Profiles](https://github.com/immersive-web/webxr-input-profiles). Much of the code was written with the help of Chat GPT Astra 6.3 and Claude Opus 5.6 around 50/50/

This is an unofficial, free fan project. It is not made or endorsed by Creative Assembly, SEGA or Games Workshop, and it contains none of the game's files. Total War, WARHAMMER and their logos belong to their owners.
