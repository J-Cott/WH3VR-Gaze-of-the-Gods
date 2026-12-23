# Why a 4K battle can look soft on Quest 3

**The strongest explanation for softness while stationary is how much of the source image covers the centre of the view.** For blur while turning, frame timing and temporal anti-aliasing also deserve separate tests. We have application logs, without a capture of the video stream or the final headset image.

## First test in 0.14.0

Start in Clear at 100% eye output, 100% view width, with Filter on. The game still renders at 4K on the test machine. Use a stationary unit and keep the same head position. Compare Filter off and on before changing Detail. Clear sacrifices vertical coverage. Try Focus or Fine if the edges are too visible.

Use **Y → Camera → Save comparison** and close the menu for each test. Look for two matching BMP files in the game's BattlefieldVR folder. Ctrl + Alt + G is the keyboard equivalent. Each file holds a centre crop from a single frame, at the original sampling density. The eye crop may show a smaller area. Compare armour edges, lettering and distant silhouettes at a similar apparent size.

| Where detail is lost | Next check |
| --- | --- |
| Game crop already looks muddy | Compare the WH3 camera angle and anti-aliasing at the same 4K resolution. |
| Game crop is clean, eye crop loses detail | Compare Filter at the same lens and eye size, then switch Clear to Fine. |
| Both crops look clean, headset looks muddy | Inspect stream timing, bitrate and compression in Virtual Desktop. The files are captured before its compositor. |

The test PC uses Virtual Desktop OpenXR directly. Its runtime log identifies the Quest 3, RTX 3090 and recommended 3072 × 3264 per eye. The add-on receives the game back buffer before ReShade effects. The selected ReShade preset had no enabled techniques. WH3's settings showed TAA High, but the log cannot establish whether temporal history survives repeated scripted camera moves. Version 0.14.0 skips issuing identical camera moves when the game camera is already in position.

## What the last 0.12.0 playtest showed

The PC uses Virtual Desktop's OpenXR runtime. The mod received 3840 × 2160 from WH3, used one centre image for both eyes, and submitted **3840 × 4080 per eye** at 125%. The game preferences showed full resolution scale, DLSS off, TAA High and sharpening on. The mod's sharpening setting was 38. There was no indication of a 768 × 768 scene buffer at capture or submission.

A desktop view fits the whole picture within a rectangle. Filling the headset spreads the same picture over a much larger angle. Larger eye textures can improve edge sampling, but the original battle image limits the detail they can show. Valve describes the [intermediate render target for lens distortion](https://github.com/ValveSoftware/openvr/blob/master/docs/Driver_API_Documentation.md). Meta separately lists a [Quest 3 display resolution of 2064 × 2208 per eye](https://developers.meta.com/vr/essentials/render-scale/). Those figures describe different stages.

### How many game pixels show up straight ahead?

| Detail setting | Vertical field of view | Source pixels per degree at centre | Source pixels across central 60° |
| --- | ---: | ---: | ---: |
| Wide | 105° | 14.5 | 957 |
| Fine, used in this session | 94° | 17.6 | 1,163 |
| Focus | 84° | 20.9 | 1,385 |
| Clear, added in 0.14.0 | 78° | 23.3 | 1,540 |

These are geometric estimates for a level, centred perspective at 100% view width with side compression off. They assume WH3 honours the requested vertical angle. Lua logged the requested angles. Measuring a known object in a capture would verify the actual projection. For image height H and vertical angle V, focal length in pixels is `f = H / (2 tan(V/2))`. Centre density is `f × π / 180`. A centred 60° span uses `2 f tan(30°)` pixels. Actual perceived detail also depends on filtering, display optics and compression.

Focus offers about 19% more central samples per degree than Fine. Its smaller vertical margin can expose softened borders during turns. Changing **Eye output** changes the active OpenXR rectangle on the next submission. Reloading the camera would leave the source image size unchanged.

### Why turning can look worse

The mod submitted 13,341 frames over 329.1 seconds, about **40.5 submissions per second**. There were 570 reused frames, 1,607 intervals longer than 1.5 predicted display periods and a longest interval of 125.5 ms. These measurements include overview and menus. They do not measure headset refresh, stream frame rate or GPU time. The gaps could contribute to judder. They do not identify which stage caused it.

[Creative Assembly's WH3 update notes](https://community.creative-assembly.com/total-war/total-war-warhammer/blogs/110-total-war-warhammer-iii-update-9-0-release-notes) describe fixes for TAA blur and ghosting on units. [Epic's VR rendering guidance](https://dev.epicgames.com/documentation/unreal-engine/forward-shading-renderer-in-unreal-engine?lang=en-US) explains how tiny head movements can soften temporal anti-aliasing. That is a reason to compare AA settings in WH3. It doesn't establish that TAA caused this result.

## Additional comparisons using the 0.12.0 baseline

Keep the same distant banner and unit formation, 4K game resolution, 100% view width, stereo off and the same Virtual Desktop settings. Use the same head smoothing level throughout. Compare a stationary view and a slow Q/E turn separately. Return to the baseline after each change.

1. **Check frame timing first.** In Y → Camera, keep Fine and switch Eye output from 125% to 100%. On this setup that should give 3072 × 3264 per eye. Check the Submitted XR log lines. This reduces the active pair from 31.3 to 20.1 million pixels, 36% fewer. Total frame time will depend on the rest of the game. If detail holds and turns feel better, use 100% for the remaining tests.
2. **Check source detail.** Switch Fine to Focus at the same eye output. Compare banner edges and armour detail straight ahead, then look up and down for soft borders. Hold the right stick button briefly to see the whole game image in the same stream. The wrist menu and controller geometry are drawn separately from the battle. Crisp controllers and a soft battle point towards the source image or its projection.
3. **Check filtering.** Toggle Ctrl + Alt + F11 and compare fine edges for shimmer or halos. Then compare TAA High with FXAA in WH3 at the same 3840 × 2160, restoring the initial setting afterwards. The lower-resolution installer profile changes both variables and would confound this test. Game AA changes affect desktop play too.
4. **Check the stream.** If both the battle and the mod's overlays break up in motion, record codec, bitrate, frame rate and the game, encoding, network and decoding times from the [Virtual Desktop performance overlay](https://vrdiscord.com/guides/quest-wireless/virtualdesktop.html). Compare just one bitrate change at a time. Higher rates can affect [headset decoding time](https://www.uploadvr.com/virtual-desktop-desk-passthrough-reduced-latency-first-class-environment/).

## Next rendering experiment

The current primary display does not advertise 2880 × 2880. A future test could use a taller game render target if available. A 2880 × 2880 source has the same 8.29 million pixels as 3840 × 2160 and projects about 23.4 centre pixels per degree at 94°. That trades horizontal coverage for a 33% density gain. WH3 would have to support the target and the HUD would need checking. This preset has yet to be implemented.

A longer-term route is to render each eye from inside the engine. [UEVR](https://github.com/praydog/UEVR) demonstrates that approach using Unreal's stereo renderer. WH3 uses a different engine. Its current camera script controls a single view, so a switch between OpenVR and OpenXR alone cannot supply the missing scene detail.
