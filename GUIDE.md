# Full guide

Everything about WH3VR in detail. Start with the [README](README.md) if you only want to play. Older versions are in the [change log](CHANGELOG.md).

**Upgrading from BattlefieldVR** Run the new Setup with the game closed and choose Update. The installer keeps the original BattlefieldVR.addon64, data/BattlefieldVR.pack and BattlefieldVR/ paths so existing controls, logs and edited settings carry over. Keep those names on disk. Renaming the files by hand can load the mod twice.

Paired mode checks consecutive game draw matrices against the requested eye separation and direction. The five-second delivery log excludes partial updates and temporary shared views. If the eyes lose sync for over 180 ms, a live shared view replaces the held image until stereo recovers.

**0.47.1 alpha · Windows x64 · Total War: WARHAMMER III · single-player battles and campaign map**

An experimental seated VR battle camera. The goal is to lean over a miniature battlefield, turn your head to follow a formation, and see around objects by moving sideways. The project combines a Lua battle mod with a Direct3D 11 ReShade add-on that submits a stereo projection layer to OpenXR. Virtual Desktop can provide the OpenXR runtime on a Quest. Desktop SBS mode, Osiris and mouse emulation are unnecessary.

**Test history** — The longest recorded 0.2.0 session on Quest 3 and Virtual Desktop submitted 28,681 headset frames in about 370 seconds, with 18,476 camera replies. The player reported significant flicker during movement. On 0.3.0 the player reported much less flicker but peripheral warping and broken thin silhouettes in depth stereo. The last session submitted 30,629 frames with no invalid poses recorded. In 0.4.0 the player reported much less warping and better outlines. Logs recorded three unit-card jumps and vertical FoVs that matched the game's requested values. In 0.5.0 the player confirmed tilt worked but reported reversed roll, limited zoom and hard-to-see setting changes. The log showed a 3840 x 2160 source, a 2304 x 2448 starting eye image and a zoom cap of 100%. In 0.6.0 the player confirmed stick movement and reported reversed roll and an odd sensation with roll disabled. Logs confirmed wrist input and a 3840 × 4080 submission per eye. In 0.7.0 the player confirmed the left grip modifier and spell popup. The log recorded two spell targets but no controller button output. On 0.8.0 the player reported misaligned hands, a short laser and a height stall. The script acknowledged four trigger selections. The timed option was off during the logged spell glances. On 0.9.0 the player reported a cursor slowdown, unreliable early Shift orders and the need for finer hand alignment. In 0.12.0 the log showed quick trigger pairs with enough pointer drift to miss the mouse double-click threshold. On 0.14.0 the player reported improved clarity. The final session logged 3840 × 2160 source frames, 3072 × 3264 per eye, a 78° game FoV and the scene filter enabled. On 0.15.0 the player reported judder during head turns. A steady simulated turn at level 5 reproduced uneven rotation in the old filter. On 0.16.0 the player still saw judder. The longest session averaged about 44.5 submitted frames per second. Both eye rectangles changed while the source stayed at 3840 x 2160. On 0.17.0 a five-second sample recorded 45.6 XR submissions, 41.8 Lua replies and 30 observed turns per second with 7.34 ms of average waiting. Another reached 64 submissions and 62.6 replies with negligible waiting. On 0.18.0 the player reported smoother turns at lower settings. A later 4K run also reached 80 XR submissions per second with about 40 camera replies per second. In 0.22.0 the game supplied 358 measured frames with 175 distinct rotations during a continuous seated turn. In 0.23.0 a five-second continuous turn recorded 351 changes in 351 submissions at the first matching scene draw. The Lua observer recorded 29.4 direction changes per second. Seven submission gaps exceeded 25 ms, with a peak of 110.4 ms. This sample does not establish smooth display timing or alignment across all passes.

On Steam build 27229048 with Quest 3 and Virtual Desktop, version 0.1.2 completed a six-second in-game camera sweep with 349 acknowledgements. Two OpenXR sessions started and the first logged 1,493 alternating captures. The capture rate in that test was about 39 views per second across both eyes. These measurements verify the camera link and OpenXR submission path. They do not establish correct stereo timing, image quality or comfort.

## What is implemented

- The mod reads the position and target of the active battle camera. It keeps the initial position and compass heading as a reference.
- OpenXR supplies the two tracked eye positions and orientations. Translations, yaw and pitch drive the game camera. The projection shader handles head roll, asymmetric eye fields of view and changes in orientation between capture and presentation.
- The default scale of 10 game metres per real metre makes the battlefield look miniature. Change it to 1 for a life-size starting point.
- [WH3's camera API](https://chadvandy.github.io/tw_modding_resources/WH3/battle/battle_camera.html) moves one centre camera for the default mode. Both eye images come from the same game frame. Depth stereo starts on at strength 10. The hands, laser and wrist menus still render in 3D. The add-on looks for a ReShade Generic Depth view exposed through DepthBufferTex. When available, the projection shader uses bounded horizontal and vertical disparity for approximate stereo. If unavailable, both eyes see the same centre image with individual headset projections.
- The add-on keeps colour and disparity together. It refreshes both while waiting for the script if the camera heading remains steady. During a turn it reprojects a matched frame using the latest head rotation and the unacknowledged part of the Q/E turn. The default lens uses one perspective across the frame. A low-resolution map smooths the depth offsets used by both eyes and preserves the full-resolution colour image. Short losses of position tracking can hold the last head centre for up to 100 ms while orientation stays valid.
- Mouse clicks and drag orders still go to the game. In mouse mode a ring in the headset follows the cursor through the same projection as the game image. In Touch mode the tracked laser has its own stereo reticle. Ctrl + Alt + F10 holds the camera direction and shows the full game rectangle for reaching unit cards or screen edges.

**Limits** — The depth-reprojected view cannot reveal hidden surfaces. Fine details may smear, and the HUD can inherit depth from scenery. A script reply only confirms a camera call. The game may render that view later. A tilted view or fast turn can expose a blurred margin outside the available image. Tracking, cursor accuracy, depth selection and performance need testing on each setup. The Touch pointer maps to the existing game cursor on a virtual plane. Near objects can differ in depth from the pointer. Use the centre of the reticle for precise aiming. The mouse remains available. Campaign and multiplayer remain outside this build.

## Install

1. Finish any Steam update and close the game. Use a writable Windows x64 installation of the Steam game with DirectX 11 and SDR. The native add-on needs the [Microsoft Visual C++ x64 runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe).
2. Use [ReShade with full add-on support](https://reshade.me/) for Warhammer3.exe. The build targets 6.8.0. Keep the default add-on search directory beside the game executable. Have at least one effect file loaded, with the global effects switch on. You can uncheck SuperDepth3D individually to keep the monitor in regular 2D and save GPU time. Existing presets are left alone.
3. Run **WH3VR-Gaze-of-the-Gods-Setup.exe**. Check the game location or select Warhammer3.exe with **Browse**. The ReShade check looks for full add-on support in dxgi.dll or d3d11.dll. OpenXR detection checks the registered runtime manifest only. Neither indicator proves that a headset is connected.
4. Select **Install alpha** or **Update to 0.47.1**, then **Launch via Steam**. The new [PFH5 type 4 pack](https://github.com/TotalWar-Modding/docs/blob/master/pack%20file%20format.md) loads automatically at startup. It needs no launcher checkbox. It stays mounted even when other mods are disabled. Use **Remove** before multiplayer or to return to an unmodded game. For the first test disable other camera mods and use a small single-player custom battle. Stay in deployment after the intro.
5. For Quest, connect Virtual Desktop to the PC and use VDXR as the active OpenXR runtime. Leave desktop SBS viewing off. Another OpenXR runtime must support D3D11 stereo and use the game's GPU. The camera test can run without a headset.

**Optional graphics profiles** — Close WH3 and choose **2048 x 1536** for a lower GPU load or **3840 x 2160 (4K)** for a larger source image. The display must support the mode at 59 Hz or higher. The 2048 profile uses FXAA and the 4K profile uses TAA High to reduce temporal shimmer. Both disable VSync and depth of field. They also affect regular play. The 4K option renders about 2.64 times as many game pixels and changes the aspect ratio to 16∶9. It can lower the frame rate. Choosing **2048 x 1536** again reverts to the smaller VR profile. **Restore graphics** restores the five original values from the first backup in %LOCALAPPDATA%/BattlefieldVR/preferences.before-vr.txt. Keep that file private. Removing the mod leaves graphics alone.

The installer is unsigned. It contains this build's files and performs no downloads. It leaves the game executable, existing game packs, ReShade DLL, presets, launcher settings and system runtime selection untouched.

## Partial VR with direct Touch input

Press **Ctrl + Alt + F** in a single-player battle with Virtual Desktop connected and both controllers awake. Leave Touch gamepad emulation off. Release the keys and centre the sticks. This opens one flat OpenXR screen at the game resolution. Both eyes share that surface. The game keeps its usual camera and UI. There is no stereo matching, depth pass or second battlefield projection. The runtime still needs to composite and stream the view.

| Control | On the flat screen |
| --- | --- |
| Left stick | W/S forward and back, A/D strafe |
| Right stick | Q/E turn, X to rise and Z to descend |
| Right controller | Aim at the screen to move the ring. Hold trigger or B to select and drag. Hold grip or A to give orders. |
| Left trigger, X, left grip + trigger | Shift, Ctrl, Alt |
| Y or Ctrl + Alt + F9 | Centre the screen on your current line of sight |
| + or - (main row or keypad) | Enlarge or shrink the screen in 5% steps, from 50% to 170% |
| Left grip + left stick click or Ctrl + Alt + F | Exit to desktop |

Look straight ahead as tracking settles. The screen stays where you placed it as you look around. Recentring keeps the size until you exit this mode. This mode reserves keypad + and - for resizing. Keyboard camera tilt (including V and C) resumes on exit. Keep the game focused. Releasing the ray outside the screen ends a drag. Travel pauses during orders and modifier presses. The flat mode uses the default stick roles. Under [Partial], set FlatHeightKeys=0 if you prefer wheel input. WheelRate affects wheel input only. InvertWheel reverses either height control. To use the native desktop instead, exit this screen first.

## Partial VR on the Virtual Desktop screen

Choose this mode to keep the normal 2D battlefield, native unit cards and desktop cursor. The game runs its own camera. The add-on checks for a single-player battle, translates controller input and briefly displays status messages. It skips the OpenXR eye renders and leaves the desktop image, HUD layout and game settings alone.

### Desktop pointer with separate sticks (experimental)

1. In [Virtual Desktop input settings](https://vrdiscord.com/guides/quest-wireless/virtualdesktop.html) enable **Controllers interact with desktop**. Leave **Use Touch controllers as gamepad** off to keep desktop pointing. Start SteamVR through Virtual Desktop and return to desktop view before enabling this mode.
2. In a focused single-player battle press **Ctrl + Alt + M**, release the keys and centre both sticks. Check the banner. **SteamVR sticks** or **Xbox sticks** means the add-on can read both sticks separately. Move with the left stick (W/S forward/back and A/D sideways), turn with the right stick (Q/E), raise or lower the camera with right up/down and point and click with the desktop cursor. Wheel pulses are ignored during direct stick control.
3. Try a diagonal and a sustained turn. Movement pauses during clicks, drags and keyboard modifiers. **Ctrl + Alt + H** toggles optional head turning. Press **Ctrl + Alt + M** again to restore normal scrolling. Switching windows or leaving battle also ends this mode.

**Wheel only** means there are no separate stick readings. Windows scroll messages have no hand ID. Vertical scroll drives W/S and horizontal scroll drives A/D. If Virtual Desktop sends everything vertically, both sticks will produce only W/S. Some setups suspend SteamVR input in desktop view. Press **Ctrl + Alt + F** to switch directly to the flat OpenXR screen with Touch pointing. The Xbox gamepad option below is also available. If tracked sticks disconnect, movement pauses until the input returns and the sticks centre.

In the [Partial] section of BattlefieldVR/settings.ini, DesktopAxes=3 tries XInput first, then an already running SteamVR session. Use 1 to try only SteamVR if another gamepad interferes, 2 for XInput or 0 for wheel input only. ScrollInvertX and ScrollInvertY reverse the wheel axes. ScrollHoldMs defaults to 150 and supports 60 to 350 ms. Re-enter the mode to reload these options.

### Xbox gamepad controls

1. Stay in Virtual Desktop's desktop view. In **Input**, enable [Use Touch controllers as gamepad](https://www.uploadvr.com/virtual-desktop-quest-update-touch-controllers/). The PC needs to see an Xbox-compatible gamepad. If stick clicks are missing, try disabling **Emulate D-pad and Start button**. Avoid additional Steam Input or keyboard mappings for the same controls.
2. Start a single-player battle. Keep the game focused and the mouse over the battlefield. Hold **left grip and tap B** or press **Ctrl + Alt + V**. Release all buttons and centre both sticks. Wait for **Partial VR on**. If you see **Waiting for Xbox gamepad**, check the gamepad in Windows with joy.cpl.
3. Use the same shortcut to leave. Escape, loss of focus and leaving the battle also stop the mode. Stop before opening menus. To switch to Full VR, leave Partial VR first, then press **Ctrl + Space**.

| Touch control | Desktop action |
| --- | --- |
| Left stick | Move with WASD, including diagonals |
| Right stick | Turn with Q/E. Push up to raise the camera, down to lower it via wheel ticks. Keep the pointer off scrollable HUD elements. |
| Left grip with sticks | Use the alternate stick roles saved in Full VR. By default the left stick turns and changes height. |
| Xbox View / Back | Switch the right stick between camera and precision cursor. The mouse still works. |
| Hold right stick click | Point to turn. Move the desktop cursor into the outer 30% on either side to hold Q or E. Return near centre or release to stop. In precision mode use the right stick itself to point. |
| Right trigger or B | Left-click or drag |
| Right grip or A | Right-click or drag |
| X / left trigger / left grip + left trigger | Hold Ctrl / Shift / left Alt. For formation drags squeeze both before selecting. |
| Left grip + Y / left grip + right stick click | Hide or show HUD (K) / tactical map (Tab) |
| Y or Ctrl + Alt + H | Toggle experimental head turning. Face forward when enabling. Ctrl + Alt + F9 recentres. |

The table assumes default game key bindings and default stick roles. The two stick layouts follow controllers.ini. Desktop mode uses the native game for selection, double-clicks and orders. It has no wrist panels, 3D hands, lasers, depth stereo or VR settings menu. If Touch gamepad emulation takes over the desktop pointer, use the Xbox View / Back button for precision aiming if your controller exposes it. Partial VR sends digital WASD keys at the game's speed. The 2.5x multiplier requires the Full VR camera. The mod reads the Windows cursor and cannot read a controller ray from an Xbox gamepad.

**Optional head turning.** The gamepad carries no headset pose. To experiment, start SteamVR through Virtual Desktop separately, switch back to the desktop, then enable head turning with Y. The add-on uses [Valve's background mode](https://github.com/ValveSoftware/openvr/blob/v2.12.14/headers/openvr.h) and looks in the default Steam library. It never launches SteamVR. Some setups suspend tracking in 2D. If the pose stops updating, automatic turning stops. Point-to-turn and the sticks work without SteamVR.

Turn your head 15 degrees or lean 10 cm to either side to start continuous Q/E turning. Return within 75% of the threshold to stop. The right stick takes priority and clicking or dragging pauses turning. This moves the game's view while the desktop screen stays in place.

Adjust [Partial] in BattlefieldVR/settings.ini between sessions. HeadYaw is in degrees, HeadLean in centimetres and PointerZone is a percentage of the distance from centre to edge. WheelRate sets maximum ticks per second. Set InvertWheel=1 for reversed scrolling or SendClicks=0 if another app already sends clicks. Pad=0 chooses the activating gamepad or the first connected slot. Choose 1 through 4 to bind a specific slot.

## Full VR first run

1. On the monitor, choose an elevated view with a nearby landmark. Tilt towards the horizon. Keep the game focused. Close the ReShade overlay and move the cursor away from the edges.
2. Press **Ctrl + Alt + F7** once. Expect a small sideways sweep and a return to your starting position after six seconds. Check **View log** in Setup. A clean run ends with **Camera test complete**, multiple acknowledgements, small position errors and direction dot products close to 1. The first sample has no previous position and reports -1. Stop here if the camera stays still, snaps erratically or fails to restore.
3. Keep the HUD visible while checking unit selection. Face straight ahead in the headset and press **Ctrl + Space**. Start stationary. Look down slowly, turn a few degrees, then lean a few centimetres. Compare a near object against a far landmark. The nearer object should shift more. Press Ctrl + Alt + F6 for a flat comparison. Stop if the view feels wrong.
4. Press **Ctrl + Space** again before opening menus, changing graphics options or leaving the battle. The script requests the starting position and target and resets the field of view to the game default. The original custom field of view is unavailable.

## Paired eye cameras (experimental)

**Ctrl + Alt + Z** switches between Depth and Paired. **Y > camera icon > Stereo mode** cycles Depth, Paired and Off. Start in deployment with a nearby unit against distant terrain. Wait for the measured spacing banner, then try a moving unit. **Ctrl + Alt + T** shows XR submissions, image refreshes and completed pairs per second. Check session.log for the measured camera separation. Expect around 0.64 game metres for a 64 mm IPD at WorldScale 10. The menu changes the current session. Paired is the default. Set StartStereo=1 in settings.ini to start in Depth. The older StereoMode entry is ignored. Depth +/- returns to depth stereo.

[Luke Ross's GTA V mod](https://github.com/LukeRoss00/gta5-real-mod#faq) moves the camera between eye positions on successive frames. [The kyus2001 Titanfall 2 mod](https://github.com/kyus2001/titanfall2vr) also alternates eyes and tracks the pose for each view. [WH3's battle camera interface](https://chadvandy.github.io/tw_modding_resources/WH3/battle/battle_camera.html) exposes camera movement but no documented function for rendering both eyes from one simulation step.

The add-on sends the latest centre, heading and tracked eye separation each frame. Lua chooses the next eye and holds a common centre and terrain correction for both views. Each reply identifies the current and previous camera target. Skipping a packet no longer determines which eye is next. The add-on reads the first matching scene matrix during drawing and checks positions, orientation and spacing. It uses no Draw Rotation. Both eyes every frame, described below, also needs the depth map. Full HUD and Tab temporarily use one shared view.

**Unit control** plays one man, lord or whole unit in third or first person. It works together with [Derpy's Third-Person Battles](https://steamcommunity.com/sharedfiles/filedetails/?id=3822187184) and [memreader Plus](https://steamcommunity.com/sharedfiles/filedetails/?id=3811098873), which you install from the Workshop. That mod moves the man, chooses his blows and counts the damage. WH3VR hands it the controllers in place of the keyboard and mouse, and puts its own head-tracked camera for both eyes around the man. It changes nothing in the mod's files and has no effect on it outside VR. Its settings in the Mod Configuration Tool still apply, except these while VR is on: the wait between swings is 0.8 s instead of 4 s, its flat screen display and health bars are hidden, and the aim zoom is off. The mod is a beta and follows each game patch, so an update of the game can switch it off until it is updated too.

| While you control a unit | |
| --- | --- |
| Left grip + Menu | Take the selected unit, or leave it. The mod's own key (F2) works too. |
| Left stick | Walk towards where you look. Push it halfway to walk slowly. Click it to sprint, and again to stop. |
| Right stick | Turn. Up comes closer, and through to first person. Down steps back. Click it to change between first and third person. |
| Swing the right hand | Strike. The mod ignores small and slow movements. |
| Raise the sword for 0.4 s, then strike | A heavy blow. The blade glows and the controller ticks when it is ready. It costs stamina. |
| Left grip, or the sword held across your face | Guard. A guard raised just before the blow lands parries it. Lords, heroes and single monsters only. |
| Right trigger | Strike without swinging, fire, or cast the chosen spell. Hold and let go for a heavy blow. |
| Left trigger | Lock on to the enemy ahead. Again to let go. |
| A | Jump attack |
| B | Melee or ranged. Cancels a spell that waits for a target. |
| Menu | Fly or land |
| Hold X, right stick left or right | Choose an ability. Then pull the right trigger to use it. A short tap on X uses the same one again. |
| Y | The VR menu. Its book page shows these buttons. |

The bars above the left hand show health, stamina and ammunition. **Y > Options** has two switches: **L grip + Menu** chooses between unit control and the plain unit camera (UnitControl in controllers.ini), and **Sword swings** turns the motion control off (SwordSwings). If the sword points too far forward or back in your hand, set SwordTilt in controllers.ini to a number of degrees, for example 20 or -20. In session.log look for “Unit control” and “Sword”. If the button only gives the unit camera, the message in the headset names the missing mod.

Not in VR yet: the mod's command mode for ordering the rest of the army, and the aiming screen for artillery.

**Shoulder view** works in Full VR. Select a friendly unit and press **Insert** on the keyboard, or left grip + Menu when unit control is off or not installed. The camera follows the first selected unit in card order, about 3.5 game metres behind its centre along your starting line of sight and 2.85 m above the unit or ground (2.2 m outside Paired). Push the right stick up or down to raise or lower the camera while it stays locked on. Head movement and paired eye spacing temporarily use life size. Look around freely. The camera tracks the formation centre, so tall monsters and flying units can feel different from infantry. Insert again restores your view. If the unit dies or disappears, tracking ends automatically.

**Live HUD** starts on in Paired. Press **Ctrl + Alt + Y** to compare it with the original HUD during a slow turn. Set LiveHud=0 in [VR] to start with the original. The unit bar, portrait, spell panel, stats and minimap use the latest available game image when their bounds are known. Wrist crops use that same image. The eye shader draws the panels at common screen coordinates and keeps the battlefield stereo. It reuses the current capture even when a camera match fails.

The card row, wings and order buttons share one region, including children outside the unit bar's own box. The spell wheel and army abilities have separate regions so the space beside the ability column stays stereo. The game supplies a combined image. With both eyes every frame, see-through areas keep the stereo battlefield. With alternating eyes they can show a patch of flat terrain during turns. Floating banners and tooltips outside the panels remain in the stereo captures. The HUD still depends on game rendering and Lua layout updates. The Live HUD log counts textures supplied to the compositor, not distinct UI changes.

**Both eyes every frame** starts on in Paired. The camera still moves between the eyes on successive game frames. Each new image goes to its own eye at once. With **Steady edges** (SyncEyes=1) the other eye shows its own last image, moved to the new camera position with its depth. Edges, banners and smoke stay as the game drew them for that eye. A unit that moves by itself is one frame older there. Only areas which the camera has just uncovered come from the new image. With **Full motion** (SyncEyes=3) the other eye is rebuilt from the new image by moving every surface according to its distance and the measured eye spacing. Moving units update on every frame, but their edges can flicker. **Ctrl + Alt + S** steps through steady edges, full motion and alternating eyes (SyncEyes=0). SyncEyes=2 rebuilds everything and never reuses an older image.

Distances come from the game's own projection matrix, so DepthStrength and DepthGain have no effect here. The depth map must be available, as for Depth stereo. About every half second the mod compares a rebuilt view with a real one. After four poor results it returns to alternating eyes and tries again after two seconds, then less often. **Depth mismatch** appears only if this keeps happening. In that case check the buffer selected in Generic Depth.

Banners, smoke, magic and glass have no depth of their own. While they or your head move, their edges can shimmer slightly between their own distance and that of the ground behind. The rebuilt eye adds GPU work and about 250 MB of video memory at 4K. If the game is GPU limited, try 75% eye size with Ctrl + Alt + P.

**Rolling refresh** applies when both eyes every frame is off. It starts on in Paired. If the previous partner is recent enough and the geometry still matches, an individual view can refresh immediately. During fast travel, the renderer waits for a matching pair. Use **Y > Camera > Rolling refresh** or **Ctrl + Alt + J** to compare. Set RollingEyes=0 to start with complete pairs only. The camera matrix is read without waiting on the GPU, usually one or two frames after capture.

Paired uses the battle script for both camera positions. With alternating eyes each complete pair takes two game renders. If performance drops, try 80% in-game Resolution Scale and check Scene viewport in session.log. The HUD can remain at full resolution.

**Battle clock** starts enabled in Paired. The next battle callback may draw the second eye even if it reads the same pose twice. A queued centre can start one more pair. No click, order or other action gets repeated. This still uses separate game renders. There can be motion between the two views. Press **Ctrl + Alt + N** to compare with the old timing, or set EyeClock=0 in settings.ini.

**Reading the counters**. Use **Ctrl + Alt + T** after five seconds in Paired. XR counts submissions. The log field Refresh counts display updates with at least one newly captured view, including animated frames from an unchanged eye position. Pairs counts completed left and right captures from the same tracked centre. With both eyes every frame, each measured game frame counts as one update of both eyes and the log ends with “second eye rebuilt”. With alternating eyes the ceiling at 72 Hz is 36 complete pairs/s. The five-second average counts complete new pairs passed to OpenXR. In session.log look for Stereo delivery and check the game draw rate alongside it. Alternating eyes need at least 80 distinct source renders each second for 40 pairs/s. Motion and targeting can still look uneven, especially on fast units and close objects.

**Recovery**. If a new pair takes over 300 ms, or the first takes over 700 ms, Paired keeps the displayed views, discards unfinished matches and starts a fresh sequence. Head rotation continues with motion correction on, but the battlefield can appear frozen while matching resumes. **Ctrl + Alt + Z** returns to Depth manually and **Ctrl + Space** exits VR. Set PairedDepthFallback=1 to restore automatic fallback. Loss of headset tracking or a stopped battle script still triggers the normal watchdog.

## Full VR Quest Touch controls

1. Wake both controllers and enter VR with **Ctrl + Space**. Release both sticks. The **left stick** moves the camera relative to your view. Move the **right stick** sideways to turn, up to climb and down to descend.
2. Hold the left controller in front of you, slightly below eye level, and tap **left Y**. The menu floats above that grip and faces you. Point the right controller at a tile. A gold dot marks the aim point and the highlighted tile is the target. Squeeze the **right trigger** and release it for each change.
3. Select the camera, gamepad, crosshair, book, sliders or beetle icon on the left. The book shows both controllers with a label for every button. Commands in brackets need the left grip, which has the same colour. The sliders open Options: see-through unit bar, start battles in VR, HUD lock and reset, left grip + Menu, sword swings, scene detail and filter, live HUD and both eyes. The camera tab controls the view. **Recenter** resets travel and heading, so face forward first. The controller tab lets you change how the sticks work. Click a tile repeatedly to cycle its choices. Close with **Y**, then centre both sticks.
4. **Hold left grip** to turn and change height with the left stick. The right stick is idle while the grip is held by default. Choose **Hold modifier** for left grip or none. Saved Y or trigger stick modifiers now use grip. Each stick can move, turn and lift, or do nothing. The pair labelled Held applies while holding the modifier.
5. Hold **left stick click** while moving for 2.5x horizontal travel with the stick or keyboard WASD. Release for normal speed. Height and turning are unchanged. Use **Y > Gamepad > Cursor** to switch between mouse and Touch. New layouts start in Touch. Previously saved cursor choices are preserved. The layout, cursor choice and spell setting save to BattlefieldVR/controllers.ini when changed. **Y → crosshair → Reset controls** restores the default controls. This file is separate from settings.ini and survives updates and removal.

6. Hold **left grip** and tap **Y** to send **K** for cinematic mode. Repeat the chord to restore the game HUD. Close the Y menu and release the mouse buttons and Shift first. This follows your in-game K binding. The VR hands remain visible.

7. **Hold the right thumbstick down** for the full HUD, then release to return. This works independently of the Back and Forward mouse buttons. If the F10 or menu toggle is on, the full HUD stays open.
8. **Hold left grip and click the right stick** for the game's Tab tactical map. Repeat to return. Use the same shortcut both ways. The mod tracks its own Tab presses and pauses camera travel until the return transition finishes. Release Shift and mouse buttons first. Keep the default Tab binding and use a battle where the game permits the tactical map. If you close the map another way, the mod's state can get out of sync. Stop and restart VR with Ctrl + Space from the regular battle view.

### Switching VR on and off

Press **Ctrl + Space** in a single-player battle. **Ctrl + Alt + F8** remains available. To leave VR, hold **left grip** and click the **left stick**. Release the stick before trying again. A stick click alone boosts movement while held. The VR shortcut always uses the physical grip, even when the stick modifier is disabled.

For a controller-only start from Virtual Desktop, enable **Use Touch controllers as gamepad** in the headset's desktop input settings. The desktop shortcut uses Xbox left bumper plus left stick click on the same controller. A connected physical Xbox controller works too. If the desktop does not expose those buttons, use Ctrl + Space. The OpenXR session is closed between battles and cannot read the headset controllers while inactive. Desktop gamepad emulation can also send input to other games. No streaming or gamepad preferences are modified by Setup.

### Smoothing

Open **Y > Camera** or **Y > Laser & Hands**. The two smoothing tiles cycle independently through Off and levels 1 to 5. These settings persist across restarts. **Head smoothing** starts at 2. **Pointer smoothing** starts at 3 and filters the active ray for wrist menus, spells and battlefield clicks.

**Live turns** defaults to On in **Y > Camera**. With motion correction enabled in the normal battle view, the projected scene uses the predicted headset rotation for each submitted frame, even when waiting for the script. Head smoothing still filters lean and small movements of the requested game camera. Turn Live turns off to also filter displayed rotation. The switch lasts for the current VR session. Set LiveLook=0 in settings.ini to start with it off. At Head smoothing Off, neither mode filters head motion. The compositor and controller models keep their tracked poses.

**Camera poses**. During normal play the add-on publishes the latest head pose each frame, even when Lua is still processing an earlier request. It remembers up to eight outstanding poses and matches the reply sequence to the saved orientation, seated turn and lens. Lua may skip intermediate requests. The add-on pauses new requests for pending card and spell actions. Full HUD, the tactical map, legacy alternating eyes, the camera probe and positive CaptureDelay in shared mode use one request at a time. Paired always streams complete camera poses. **Ctrl + Alt + N** switches between streaming and one request at a time. Set PoseStream=0 for the older behaviour at startup. Compare both modes before raising eye resolution.

The Camera poses log records the request rate, the rate of commands processed by Lua in battle view, skipped sequence numbers and how many newer requests were outstanding when each reply arrived. Skips can include unread replies. If the processed rate is lower than the send rate, Lua did not see every pose. If it exceeds the reply rate, some replies were replaced before the add-on read them. The Motion log reports how many replies the add-on actually read. A script reply cannot tell us exactly which image the game has rendered.

**Frame timing**. By default, the next [OpenXR wait](https://github.com/KhronosGroup/OpenXR-Docs/blob/main/specification/sources/chapters/rendering.adoc#rendering-frame-synchronization) starts after the current frame begins. Only the wait runs in the background. Each frame uses its own predicted display time. **Ctrl + Alt + W** cycles Early (OverlapWait=2), After submit (1), and Serial (0). The game thread still submits at most one pair of eyes per game frame.

**Reading the overlay**. Virtual Desktop can use [Synchronous Spacewarp](https://www.uploadvr.com/virtual-desktop-synchronous-spacewarp/) to create intermediate frames on the headset. Compare with Spacewarp disabled in the headset Streaming settings, keeping the same scene and eye size. This can expose a lower native frame rate. Restore your original setting if less comfortable. Wait is the average time the game thread spent waiting for OpenXR. The Frame budget log splits the remaining wall time into the interval between game hooks, setup and eye submission. These include CPU and driver waits and do not measure GPU time directly.

**Fast eyes** uses one bilinear sample for magnification after filtering the original game image. This may soften small text. The downsampling filter stays active. Compare with **Ctrl + Alt + B** while the scene filter is on. Set FastEyes=0 for the previous five-sample reconstruction at startup.

**Testing judder.** During deployment, close the HUD overview, wait eight seconds and hold E for twelve seconds with a steady head. Press **Ctrl + Alt + T** for the last completed five-second sample. XR counts submissions. Scene counts direction changes above 0.005 degrees measured from the game's vertex shader camera matrix, read back three frames later. Lua turns counts direction changes seen at script callbacks. The fraction compares scene turns with all XR submissions. Look for equal counts throughout a steady turn, small frame gaps and smooth motion. Stationary periods, missed samples and reversals reduce the fraction. The test cannot measure actual headset display timing.

**Ctrl + Alt + O** toggles experimental draw rotation. It starts off because of visual artifacts reported in 0.23.0. Automatic camera matching stays on. When the main draw matches the validated camera layout, the add-on supplies a private copy of the camera constants with the latest available orientation, keeping the scene camera position and lens. It measures the direction bound at that draw by [copying the GPU buffer](https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11devicecontext-copyresource). Other passes can bind different cameras. Watch for mismatched terrain, shadows, particles, HUD or targeting. If they separate, turn draw rotation off or set LateView=0. Script updates and gameplay still run on the game's own schedule.

**Ctrl + Alt + K** switches between automatic scene camera matching and Lua only. When the matrix passes validation, the add-on uses the same frame's orientation for reprojection. TurnBlendMs=0 disables the earlier experiment with linear [camera moves](https://chadvandy.github.io/tw_modding_resources/WH3/battle/battle_camera.html#function:camera:move_to). No matrix means the add-on could not measure rendered turns. Use defaults including PoseLag=0, live look, fresh frames, motion correction, streaming and a shared view. Check the Motion, Scene and Frame budget lines in BattlefieldVR/session.log. Check pointer alignment after turning as the input path still uses script poses.

### The campaign map

The campaign script starts by itself when a single-player campaign loads. The controls are those of a battle, without the unit camera, the wrist wheels and the panel handles. Ctrl + Alt + Z switches between two cameras and depth from one camera. If the two cameras cannot be matched within six seconds, the mod changes to depth by itself and writes the reason to session.log on lines that begin with "Campaign". CampaignScale in the [VR] section of settings.ini sets how large the map feels. It is 8 unless you add the line, and a higher number makes the map smaller.

On the campaign map the laser carries the game's own cursor, for example a sword over an enemy that your army can attack or a skull for attrition. Hold the laser on the target for a moment, because the game decides which one to show. If the game has no cursor to show, the usual dot stays. The cursor size in the game's settings also sets how sharp it looks in the headset. Medium or Large is clearer than Small.

The army panel covers the middle of the game's own screen, even though the headset shows it elsewhere. When you point at the map behind it, the panel slides away so that the game can see your target. It returns when you point somewhere else.

The laser ends where it meets the ground, and a ring lies there. The add-on follows the laser through the depth of the picture on show, so hills, walls and armies count as well. Without depth it assumes level ground below you. The ring is red with a cross where the game still has a button or picture on its own screen that the headset shows elsewhere. Empty parts of a panel count as map. The Range setting of the laser only matters in battle.

A left click on a settlement's name, on a card in the lists at the top right, on an icon on the minimap or on a zoom button moves the view to that place. You keep your direction, and your height above the ground stays between 8 and 28 map units. The flag above an army on the map only selects it. The first sixty different things you click are written to session.log on lines that begin with "Clicked", which helps if a card does not take you anywhere.

Click the padlock beside a panel to unlock the campaign interface. The padlock appears while a lord, army or settlement is selected. **Y → Options → HUD layout** unlocks it at any time. Drag the striped handle to move a panel, and use minus and plus for its size. The headset moves the picture of the panel only, so the game's own screen stays as it was.

### Arranging the battle HUD

1. In Full VR, select a unit with spells or abilities. Show unit stats in the game if you want to edit that pane. Hold the right stick down for the full HUD if needed.
2. Use the **right trigger**, **B**, or **left click in mouse mode** on the padlock above the unit cards. Alternatively choose **Y → Controllers → HUD layout**. One lock controls all four panels. Close the wrist menu to edit.
3. On the unit cards, left portrait and abilities, right magic wheel or unit stats, drag the **striped handle**. Tap **−** or **+** for 5% steps from 50% to 200%. The unit bar has no size buttons. Use the game's UI scale setting for it. The [native UI resize function](https://chadvandy.github.io/tw_modding_resources/WH3/battle/uicomponent.html#function:uicomponent:Resize) can be limited by panel or screen dimensions. The readout shows the requested size. Only visible panels have handles.
4. Tap any padlock to hide the extra tools. **Y → Options → HUD layout** does the same. Changes save automatically to BattlefieldVR/controllers.ini when you release a drag, tap a size button or change the lock. Positions are relative to the VR layout. The other settings survive **Y → Options → Reset HUD**, which restores all four sizes and positions and locks the layout.

**Ctrl + Alt + U** temporarily restores the native HUD. Press again to resume your layout. The Tab map and leaving VR also restore game positions and sizes. Partial VR uses the original desktop HUD.

### Pointing and orders

With the menu closed in **Touch**, aim the right controller at a unit card and follow the laser. The beam turns gold on trigger and orange on A or grip. Grey means there is no active target. Use the **right trigger or B** for a left click or hold either to drag a selection box. Use **right grip or A** for a right click. Hold either and drag to set formation facing. The order starts on press and continues until both inputs are released. Release between actions. Try first in deployment. Use **Y > Gamepad > Cursor** or press **Ctrl + Alt + C** to return to the mouse. The mod uses [Windows mouse input](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput) while the game is focused. If a controller loses tracking, centre it, release both inputs and point again. Close other overlays and leave the game window unobstructed.

**Select individual units**. Hold **left X** for Ctrl. When the outer ring is blue, tap **right trigger or B** on each unit card or battlefield unit. Release X after the last click. A physical Ctrl key also works. The mod skips card focus and lock controls during modified clicks. Release X before using Ctrl + Space or Ctrl + Alt shortcuts. After focus or tracking loss, release X before pressing again.

**Queue orders** by holding the **left trigger** until you see a **gold outer ring** on the laser reticle. Tap **A** or **right grip** for each waypoint. The outer ring shows that Windows has registered Shift. The game decides whether each order is valid. Release the trigger after the final order. The trigger holds left Shift and also works with the physical mouse in VR. Keep the game focused. If the menu opens or tracking drops, release the trigger and squeeze again.

**Move a formation**. Select a group, then hold the **left grip and left trigger** together. The green outer ring indicates left Alt. Hold **right trigger or B** and drag to position the formation. Release the right button to place it, then release the left controls. Releasing grip while still squeezing the trigger returns to Shift after the drag. A physical left Alt also works with the Touch pointer. The chord uses the physical grip regardless of stick settings. After a tracking interruption release the trigger before trying again.

### Laser and hand alignment

Select **Y → crosshair** for **Laser & Hands**. Squeeze and release the right trigger to cycle each tile. The settings save in controllers.ini.

| Setting | Choices and behaviour |
| --- | --- |
| Laser colour and beam width | Mint, Ice, Amber, Rose, Violet or White. Fine, Normal, Bold or Heavy. |
| Range | 2, 20 or 80 virtual metres ahead, or Terrain. The default is 20 m. Full HUD uses 2 m. Wrist panels use their actual position. |
| Reticle | Ring, Cross or Dot. The marker stays roughly the same apparent size as range changes. |
| Model pitch, yaw and roll | Tap the minus or plus half for 1° per press. Hold to repeat. The old quarter turns carry over, so 270° appears as −90°. Adjustments affect both models and preserve the target. |
| Ghost opacity | 8%, 18%, 35% or 60% with a brighter edge. The default is 18%. |
| Reset visuals | Restore default laser and alignment settings. The Hands choice stays on the gamepad tab. |

**Terrain** estimates depth using the game's terrain height along the projected cursor ray. It smooths changes, holds range during a drag and caps forward depth at 80 virtual metres. The minimum is 2 m. Sky aim reaches the cap. A failed query falls back to 20 m. Narrow ridges, buildings, flying units and interface panels can disagree with the terrain estimate. The game still receives normal cursor coordinates and resolves the target. Use a fixed range for a steadier pointer.

### Hands and minimap

Open **Y → gamepad → Hands** and cycle between Quest, Skeleton and Hidden. The controllers are simplified from the Quest 3 models in the WebXR input profiles (MIT licence, see THIRD-PARTY.txt). The skeletal hand is original. Both are placed at the tracked grips and oriented with each controller’s aim pose when available. The built-in Quest model animates button presses, thumbsticks, triggers and grips from Touch actions. The pointing hand's index finger stays extended along the laser while pointing or dragging. The remaining fingers respond to controller input. These models use no optical finger tracking. Hidden keeps the pointing laser. Mouse mode keeps the hand models and limits the laser to the Y menu.

**Minimap** is view-only. Exit Full HUD and close Y. Raise both controllers together in front of your face near eye level, with the triggers and order buttons released. Face the space between them. The radar unrolls between the hands and closes when you lower either one. The game radar must be visible. Switch this gesture off under **Y → Controllers → Minimap**.

### Wrist actions

Select a unit in Touch mode. Close Y, leave Full HUD and let the sticks and triggers rest. Look at the small blue ring behind a controller for a quarter of a second. The wheel opens above that hand. The ring is faint while there is nothing to open. Use the other hand to point. Moving a stick dismisses the panel.

| Ring | Panel | Manual selection |
| --- | --- | --- |
| Left | Unit portrait and available ability slots, plus unit details when visible | Aim with the right hand and use the right trigger or B |
| Right | Winds of Magic for a caster with available spells | Aim with the left hand and use the left trigger. Release it before using Shift again. |

The small buttons on the wheels work as well: overcast, the next and previous lore, and the ability pages. They need the trigger and leave the wheel open. Head select ignores them.

The mod mirrors parts of the game's visible HUD. Stats and passive icons are read-only. A button must be visible, enabled and belong to the same selection when the game script [presses it](https://chadvandy.github.io/tw_modding_resources/WH3/campaign/uicomponent.html). For a targeted ability, lower your hand and aim at the battlefield with the right controller.

**Head select** starts on unless you previously switched it off. Rest the turquoise head pointer on an available icon for **one second** as the ring fills. The headset's forward direction controls it. Small wobbles briefly pause the timer. A different icon starts a fresh countdown. **Self-targeted actions may fire immediately.** To use only manual selection, turn off **Y → Controllers → Head select**. **Wrist actions** switches both action panels on or off.

If a click fails, look in session.log for “Touch press”, “Touch button”, “Wrist request”, “Wrist acknowledgement” or “Radar bounds”. The first two entries distinguish a controller press from a mouse event that Windows accepted. A spell result of 1 means the script pressed the button. A result of -1 indicates a changed selection, -2 a disabled button and -3 a UI error. Custom HUDs can change the layout.

Keep the game focused. If nothing appears, check for “Touch action bindings” and “Wrist menu” in session.log. A successful binding request alone cannot confirm input from the physical controller. This build uses the [OpenXR Oculus Touch interaction profile](https://registry.khronos.org/OpenXR/specs/1.1-khr/html/xrspec.html#_oculus_touch_controller_profile). Set WristMenu=0 to disable all controller input at the next VR start. Keyboard and mouse controls remain available. Live settings appear briefly in the headset or at the bottom of the open menu.

## Keyboard and mouse

| Shortcut | Action |
| --- | --- |
| Insert | Enter or leave shoulder view on a selected unit in Full VR. Also leaves unit control. |
| Ctrl + Alt + M | Start or stop Partial VR with desktop pointing and separate sticks or scroll input. |
| Ctrl + Alt + V | Start or stop Partial VR with Xbox gamepad controls. |
| Ctrl + Alt + N | In Paired, compare battle clock with pose clock. In other modes, toggle camera pose streaming. |
| Ctrl + Alt + W | Cycle Early, After submit and Serial frame timing. |
| Ctrl + Alt + B | Toggle Fast eyes for filtered battle views. |
| Ctrl + Alt + D | Cycle image alignment through 0, 1 and 2 older camera replies. |
| Ctrl + Alt + L | Toggle Live turns for this session. |
| Ctrl + Alt + T | Show XR rate and camera timing. In Paired, show instantaneous and five-second pair rates. |
| Ctrl + Alt + O | Toggle scene draw rotation. Leave automatic matching on for comparison. |
| Ctrl + Alt + K | Compare automatic scene camera matching with Lua only. |
| Ctrl + Alt + F5 | Toggle extra yaw and pitch correction in the normal shared-camera modes. Head tracking stays active. |
| Ctrl + Alt + Z | Compare experimental Paired cameras with Depth. |
| Ctrl + Alt + S | In Paired, step through steady edges, full motion and alternating eyes. |
| Ctrl + Alt + F6 | Switch depth stereo on or off during VR. Leave overview first to see the effect. |
| Ctrl + Alt + F7 | Six-second camera test from idle, or stop an active session |
| Ctrl + Space | Start or stop OpenXR |
| Ctrl + Alt + F9 | Recenter on the initial camera heading and reset travel |
| Hold Back or Forward on the mouse | Show the full HUD until release. A latched overview stays on. OverviewButton accepts 4 for Back, 5 for Forward, 45 for either or 0 for neither. A remapped G5 must send a side-button event. |
| Ctrl + Alt + C | Switch between mouse and right controller when Touch is available |
| Ctrl + Alt + P | Cycle the eye image size. Default order is 100%, 75%, 60%, 40% (test), 150%, 125%, then 100% again. The readout gives actual eye dimensions. |
| Ctrl + Alt + U | Toggle the adjusted battle HUD and idle fade together |
| Ctrl + Alt + J | Toggle Rolling refresh in Paired or Steady refresh in shared mode. |
| Ctrl + Alt + R | Cycle Tracked, Locked and Reverse outside overview. Tracked is the default. |
| Ctrl + Alt + comma / period | Decrease / increase depth strength by 1 within 1–18. This enables depth stereo. Use F6 with the same modifiers for a flat comparison. |
| Ctrl + Alt + F10 | Toggle full HUD overview, useful when a unit card or pointer is outside the headset view |
| [ / ] or { / } | Widen / narrow the WH3 camera by five degrees. Hold Shift for braces or use the brackets alone. |
| Ctrl + Alt + I | Toggle the scene filter and capture stabilisation. Also available via Y → Options → Scene filter. |
| Ctrl + Alt + G | Save matching centre crops from the game and left eye locally. |
| Ctrl + Alt + F11 | Toggle sharpening. The scene filter can still smooth diagonal edges at zero sharpening. |
| Ctrl + Alt + H | Toggle peripheral squeeze to reach side controls without entering F10 |
| Double-click a unit card | Move to the unit once, keeping your current heading. Look slightly down for best results. |
| Q / E | Turn left or right in place. TurnSpeed defaults to 60 degrees per second. Negative values swap directions. |
| Ctrl + Alt + minus / plus | Zoom out / in by five percentage points per press. The equals key and numeric keypad also work. |
| Ctrl + Alt + Page Up / Page Down | Move the whole game image up / down one percent per press |
| Ctrl + Alt + 0 | Reset game FoV, display zoom, side fit and lift to their values at VR start |
| Wheel forward / back | Lower / raise the camera, three game metres per notch by default |
| Left / right click | Use the normal game controls. The gold ring turns turquoise or orange while pressed. |
| W A S D | Move horizontally relative to your view |
| Page Up / Page Down | Raise or lower the camera |

**Changing the game camera** — The bracket keys request a different field of view through [camera:move_to](https://chadvandy.github.io/tw_modding_resources/WH3/battle/battle_camera.html). They keep the same HUD framing. The default range is 55–125 degrees. Clear starts at 78 degrees and Fine starts at 94 degrees. Try one or two steps either side of the starting angle. WH3 can clamp the requested values. An extreme FoV can make head movement look unnatural. Ctrl + Alt + 0 restores the original lens.

**Battle panels** — The starting unit bar position is raised by 10% of screen height. It fades towards 10% opacity when the cursor is away and returns to full visibility on approach or in overview. Change BarLift to set the height and IdleCards to 100 to skip the fade. Left portrait abilities, the information panel, Winds of Magic and army abilities move inwards based on eye coverage. The script uses the game's [UI component positions and opacity](https://chadvandy.github.io/tw_modding_resources/WH3/campaign/uicomponent.html). Custom layouts and component states may differ. If a panel becomes hard to use, press Ctrl + Alt + U and check session.log for HUD adjustments.

**Fitting the HUD** — Start at ViewPercent=100, HudLift=2 and SideFit=0. Ctrl + Alt + minus shows more of the existing image up to 155%. Try 115% first. Beyond the available image, blurred margins may appear at the top, bottom or corners. Ctrl + Alt + plus makes the image larger. HudLift moves the HUD and world together because WH3 supplies one composited picture. SideFit=80 restores the earlier peripheral squeeze and may increase warping. F10 keeps its full-screen framing. Use settings.ini to persist preferences. Live changes last until you stop VR.

**Unit focus** — Double-click without modifiers on a living unit's card. With Touch, tap B twice or pull and release the right trigger twice on the same card. Start the second pull within 600 ms of the first, keeping each pull under 350 ms. You can move between pulls. The mod checks each press point against the live cards on release and ignores drags, held triggers and changes of card. Mouse mode keeps Windows double-click timing and movement limits. The script looks up the visible card in the standard battle UI, matches its [unit ID and position](https://chadvandy.github.io/tw_modding_resources/WH3/battle/battle_unit.html) and moves the camera near it. You keep your head orientation and can resume movement immediately. F9 clears the jump and travel. If a card does nothing, look for “Focused unit card”, “Double-click outside visible unit cards” or “Card lookup unavailable” in the log. Custom UI layouts can affect the lookup.

Check a stationary unit in deployment first. The centre of the ring is the click point. The game also receives keys. Camera zoom, edge scrolling and matching keyboard movement are temporarily suppressed while the script controls the camera, then re-enabled on release. Losing game focus stops capture on the next callback. A timeout in Lua requests camera restoration if commands stop arriving. These safeguards depend on the game continuing to run callbacks.

## Calibration and diagnosis

**Scene detail** — Open Y and choose the sliders icon. Scene detail cycles Clear, Wide, Fine and Focus. Each changes the game camera and projection calibration together. Clear trades vertical coverage for more samples in the centre. If blurred margins become distracting during turns, try Focus or Fine. Hold the right stick down to view the full HUD.

**Filter** — Scene filter on the Options page switches the new path on or off for this session. On processes each fresh game image once before projection. The shader softens jagged diagonal edges, enhances low-contrast texture and avoids adding a second sharpening pass. The original frame remains available for Full HUD. The mod also holds the source pose through small tracking variations up to 1 mm and 0.2 degrees when shared reprojection is active. The headset still updates rotation each frame. The script skips redundant camera calls while continuing to service the controls. Set SceneFilter=0 for the previous filtering path at startup.

**Save comparison** — Aim at a stationary formation. Select Y → Camera → Save comparison, close Y and hold still. The capture waits at least 2.5 seconds and until overlays clear. The game's BattlefieldVR folder receives compare-N-game.bmp and compare-N-eye.bmp, each up to 1024 × 1024 pixels. These are centre crops at original pixel size from the same frame, before filtering and from the submitted left eye before streaming. The crops cover different angles. Compare the same feature at a similar size. The log records the identifier, lens, filter and dimensions. Each pair uses about 8 MiB. Captures stay local, may contain game UI and remain after uninstall. If the runtime rejects eye readback, the mod can still render without this diagnostic.

| SceneDetail in settings.ini | Preset | Vertical FoV | Estimated centre source pixels per degree at 3840 x 2160 |
| --- | --- | --- | --- |
| 0 | Wide | 105 | 14.5 |
| 1 | Fine | 94 | 17.6 |
| 2 | Focus | 84 | 20.9 |
| 3 | Clear (default) | 78 | 23.3 |

These estimates assume 100% game resolution scale, the requested vertical FoV and default zoom. The headset optics, runtime, encoding and display affect the final result. Eye output updates on the next submission. The Submitted XR lines in session.log show both submitted rectangles and the matched game camera FoV. The Detail and Eye output choices are session settings. Edit SceneDetail and EyePercent to change the defaults.

See the [Quest 3 clarity investigation](VR-clarity.md) for the measured submission rate, estimated detail in the centre of the view and a comparison test.

**Comparing image quality** — EyePercent=100 starts at the runtime recommendation. At a recommendation of 3072 x 3264, 125% requests 3840 x 4080 and 150% requests 4608 x 4896 per eye. The maximum depends on the OpenXR runtime, Direct3D limits and available memory. A failed allocation retries smaller sizes for both eyes. MaxEyePercent determines the allocated capacity. Ctrl + Alt + P changes the active rectangle and skips unavailable sizes. The readout shows the submitted left-eye image. The game source, headset panel and streaming settings remain unchanged.

Use the 40% test setting for a low-resolution reference. The next press switches to the highest available size, up to 150%. Close the menu between changes and compare fine lettering. The readout follows submission. It cannot report the final streamed resolution. For more game detail in the centre, use the Clear scene preset. This narrows the coverage.

Compare the same stationary label at 150%, 125% and 100%. The first setting draws 2.25 times as many eye pixels as 100% and may increase stutter. If 75% feels better, set EyePercent=75 and MaxEyePercent=75 to save memory on the next start. Session.log records source and eye dimensions, extra steady frames and intervals longer than 1.5 headset periods. These are application timings. They do not measure Virtual Desktop streaming latency.

**Pointer performance** — With Touch active, the menu closed, depth off and SideFit=0, the laser uses a simpler eye shader. It preserves the normal zoom, sharpening and roll. To isolate the cost of the hands, compare Skeleton, Quest and Hidden on the same stationary scene with identical eye size and depth settings. Hidden keeps the laser. Switch to the mouse under **Y > Gamepad > Cursor** to compare. Check the late interval counts and the Touch move summary at the end of session.log.

**Steady refresh** — Ctrl + Alt + J affects the wait between camera replies when the heading is steady, motion correction is on, CaptureDelay is zero and the main shared view is active. Watch a moving unit while holding your head still. Check the cumulative count on the next toggle. A stationary scene or a turn may look identical with either setting.

**Depth strength** — Depth starts at 10. Compare 9, 10 and 11 on the same nearby unit with a distant landmark, outside Full HUD. Use Ctrl + Alt + F6 for a flat comparison. The add-on checks a reduced depth map after a change and logs the range of proximity values in its central region. “No depth map” means there was no compatible input on that capture. “Almost flat map” means the measured range was below 0.01. A clear sky or flat surface can give that result too. Try a scene containing both near and far objects. A higher strength can distort flying units and HUD edges.

**Ground movement** — Small positional changes are filtered separately from head rotation. GroundClearance=3 keeps requested positions at least three game metres above sampled terrain and smooths small height changes. A value of 0 disables that floor. WH3 can impose its own limits. Test lowering the camera, then raising it by a single wheel notch.

**If head turns flicker** — With overview off, check a slow turn in deployment only while comfortable. Stop VR with Ctrl + Space if the image flashes or feels uncomfortable. If depth is enabled, turn it off with Ctrl + Alt + F6. If the effect remains, leave depth off and press Ctrl + Alt + F5 to disable extra motion correction. This uses each fresh game frame directly with headset roll, so head turns can feel more delayed. Reproject=0 starts in this mode. Use the same landmark and note which change helped. The session log records toggles, reused frames, tracking gaps and camera replies.

**If a flying unit looks doubled** — Compare with F6 while stationary. Particles or a HUD element can have different visible colour and depth boundaries. The shader spreads depth changes over neighbouring pixels and fades stereo near the outer HUD. Thin parts may look flatter and hidden surfaces cannot be reconstructed. StartStereo=2 instead takes turns rendering the two eye positions. It halves the camera updates available per eye and can introduce flicker. Synchronous independent views would need both render passes at the same game time.

**Projection diagnostics** — In a stationary scene, wait two seconds after starting VR and after each bracket press. This diagnostic defaults to off. MeasureFov=1 samples a few vertex shader constant buffers on two frames after each change. Only candidate angles, slots, rows and counts go into the local log. Compare the same slot across camera settings. A value that changes with the requested angle is a promising match. UI or other passes can yield false matches, and some render paths may return no candidates. The probe leaves draw calls and game shader bindings untouched. Set MeasureFov=0 to skip sampling.

**Settings** opens BattlefieldVR/settings.ini. Stop VR, save changes, then restart VR. Change one value at a time.

| Symptom | Check |
| --- | --- |
| No session.log | Check ReShade.log and the overlay's Add-ons tab for WH3VR. Check the x64 runtime and write access to the mod folder. |
| Log shows loaded but no hotkeys | Wait for shaders to compile. Enable ReShade effects globally and load at least one .fx technique. Keep the game in the foreground. |
| Orders replace the queue | Release the left trigger after entering VR or regaining tracking. Squeeze until the gold outer ring appears. Use A for each point. Check “Touch button 2” and “Shift 1” in session.log. |
| Height seems stuck | Release the sticks after Y or loss of tracking. Check the normal and held stick roles. Try Page Up and Page Down. The session log records “Camera lift” and repeated vertical constraints as “Height limit”. |
| No spell timer | Check Touch, Wrist actions and Head select on the gamepad tab. Release both triggers and grips. Centre the turquoise head pointer over a visible icon. Check “Wrist magic” and “Head select slot” in session.log. |
| No script reply | After a full restart, look for WH3VR in lua_mod_log.txt beside Warhammer3.exe. The main menu should log pack discovery. Deployment should log the battle script, and BattlefieldVR/session.log should say “Single-player camera callback running”. Check game working directory, write access and whether pose.txt and reply.txt appear together. |
| Camera response errors | Disable camera mods, avoid scripted scenes and try higher altitude. The game may constrain position, pitch or field of view. |
| Head turns the wrong way | Set RightSign to -1. Check lateral motion too. |
| Wrong perspective or black edges | Select Wide for the 105 degree starting lens. VerticalFov=1 assumes vertical FoV. Try 0 for horizontal. The projection must match the game's actual field of view. |
| Flicker, doubled edges or reversed depth | Ctrl + Alt + F6 toggles depth. StartStereo=1 starts in depth when available. StartStereo=0 keeps the shared centre view flat. StartStereo=2 restores legacy alternating capture for comparison. |
| Depth stereo looks flat | Check session.log for “depth stereo” or “shared centre”. Make sure Generic Depth is enabled, DisplayDepth.fx is loaded and a valid matching depth buffer is selected. Leave the DisplayDepth technique unchecked while playing. ReverseDepth=1 switches depth direction. FlipDepth=1 flips vertical depth coordinates. DepthStrength=10 and DepthGain=120 are starting points. |
| Soft image or high GPU cost | Check the logged source dimensions. EyePercent=125 controls the dimensions of the OpenXR output only. It trades GPU time for detail. Sharpness=38 adjusts magnified edges and local contrast. Compare with Ctrl + Alt + F11. The source resolution still limits visible detail. |
| Cursor missing or hard to see | Use Ctrl + Alt + F10 to see the full game view, move the mouse over the game and check for “cursor visible” in session.log. CursorSize=13 is the default. Set 0 to hide. |
| Wheel direction or speed | WheelStep=3 moves down with wheel forward. A negative value reverses it. Check the log for wheel input and use Page Up or Page Down as a fallback. |
| Tilt | Face a fixed landmark and tilt slowly. Tracked uses the complete OpenXR eye orientation. A real horizon appears to rotate relative to the lenses and should remain stable in the room. Locked keeps the image level in the lenses and may feel unnatural. Reverse is the previous negative setting. Use Ctrl + Alt + R to compare. RollPercent accepts 100, 0 or -100 respectively. Full HUD always follows the headset. |
| World too small or movement too fast | Reduce WorldScale or FlySpeed. Defaults are 10 and 30 respectively. |
| XR startup failure | Inspect the failing OpenXR call in session.log. Connect the headset first and confirm the active runtime and graphics adapter. |

When reporting a test include the game build, headset, runtime, graphics card, settings, F7 result, any differences between mono and stereo, and the relevant session.log lines. Review logs for personal details before sharing.

## Remove or update

Close the game and use **Remove** in the same installer. Setup checks the contents of BattlefieldVR.addon64, data/BattlefieldVR.pack, BattlefieldVR/THIRD-PARTY.txt and BattlefieldVR/settings.ini against its embedded copies. It preserves edited settings, session.log, pose.txt and reply.txt. The installer recognises the original Windows 0.1.0, 0.1.1, 0.1.2, 0.2.0, 0.3.0, 0.4.0, 0.5.0, 0.6.0 and 0.7.0 pack and add-on hashes for an in-place update. For other builds, use the matching installer to remove them first. ReShade is managed separately.

## Project planning

The [roadmap](ROADMAP.md) lists eight proposals for future builds. Use the issue templates for headset tests and feature ideas.

## Build and test

Use Windows x64 with Visual Studio 2022 C++ desktop tools, a Windows SDK containing fxc.exe, .NET Framework 4.x with csc.exe, CMake, Python 3.10+, PowerShell, curl.exe and tar.exe. From the repository root run

~~~powershell
.\build.ps1
~~~

To build, run every test and install in one step, close the game and double-click **update.cmd**. It installs only if all tests pass. The full output is saved in build\last-build.log.

The first build downloads checksum-pinned sources for [OpenVR 2.12.14 headers and license](https://github.com/ValveSoftware/openvr/tree/v2.12.14), [OpenXR SDK 1.1.47](https://github.com/KhronosGroup/OpenXR-SDK/tree/release-1.1.47), [ReShade 6.8.0](https://github.com/crosire/reshade/tree/v6.8.0) and [Lua 5.1.5](https://www.lua.org/ftp/). Lua is used for tests. The SDK loader is linked statically. ReShade is installed separately. Third-party notices are included in the binary package.

The tests use a simulated battle API, a native-to-Lua file exchange, D3D11 WARP pixel readback, a mock OpenXR session with Touch actions, a two-eye 3840 × 4080 render, the add-on's whole frame loop with the shipped Lua script on a synthetic battlefield, the rebuilt eye compared with true renders from that eye, DLL export checks, PFH5 pack inspection and an isolated installer fixture. They do not launch the game or exercise a physical headset. The installer test reads local Steam and runtime information when available.

- **dist/WH3VR-Gaze-of-the-Gods-0.47.1-alpha-win64.zip** contains Setup, the README, this guide, the change log, a playtest checklist, the roadmap, the clarity investigation and third-party notices.
- **dist/WH3VR-Gaze-of-the-Gods-source.zip** contains the repository sources.
- **dist/SHA256SUMS.txt** contains SHA-256 hashes for the installer and both archives.

For development see [the pack format](https://github.com/TotalWar-Modding/docs/blob/master/pack%20file%20format.md), [the ReShade add-on API](https://github.com/crosire/reshade/tree/v6.8.0/include) and [the OpenXR specification](https://registry.khronos.org/OpenXR/specs/1.1/html/xrspec.html). Rendering two true viewpoints at the same simulation time would require control over both game render passes.

Unofficial fan project. No game assets, game binaries or ReShade presets are included. See LICENSE for the terms of the project's original source, and THIRD-PARTY.txt in the download for the parts by others.
