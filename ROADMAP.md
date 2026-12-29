# WH3VR - Gaze of the Gods feature ideas

The 0.47.1 alpha keeps the Lua battle cameras for Paired, rebuilds the undrawn eye on every game frame and measures complete pairs submitted to OpenXR over five seconds. Check panel edges during turns and compare performance with the native desktop. Draw rotation starts off after reports of artifacts. Check the saved layout, targeting and return to desktop before release.

| Idea | First playable test |
| --- | --- |
| Full Quest Touch controls | Test Touch drag selection and grip orders. Add left-handed layouts and check for runtime-provided controller models through OpenXR. |
| Two-handed tabletop | Grip the battlefield with both hands to rotate, move or change its scale. Keep the point between the hands fixed on the ground and stop moving immediately on release. |
| Wrist command panel | Extend the current camera panel with unit groups, pause, speed and formation controls. Try raising the hand to open it, keeping Y as a fallback. |
| Spell placement preview | Aim a targeting circle at the ground, turn a directional template with the stick and require a separate confirmation. Show invalid targets before committing. |
| Formation planning | Draw a deployment line across terrain, preview width and facing, then confirm. Cancel without changing the current order. |
| Commander bookmarks | Save views over the centre and flanks and jump between them with a short fade. Return to the previous camera position in one action. |
| Unit control, next steps | Command mode and artillery aiming in VR, a weapon in the hand that matches the unit, blows that land where the blade passes, an optional snap turn and a darker edge of the view while walking. |
| Spectator follow | Add adjustable distance and height to Insert follow. Break away immediately with manual camera input. |
| Independent eye rendering | Investigate whether the renderer can produce two viewpoints from the same simulation step. Use overlapping wings, particles and HUD text to compare stereo quality and measure frame time before enabling it for players. |

## Suggested order

Compare card selection with the mouse and Touch. Confirm the order position and drag direction in deployment. Check spell targets on different HUD scales. Keep controller work independent of the two-eye rendering investigation.

## Playtest checklist for 0.47.1

- [ ] Compare both eyes every frame with alternating eyes in a busy battle (Ctrl + Alt + S). Record Stereo delivery, Both eyes and Setup detail.
- [ ] Check banners, smoke, spells and flying units for shimmer during slow head movement.
- [x] Measure a continuous turn with an independent direction change on every submitted frame in one full window. The first validated scene draw reached 351/351. Seven intervals exceeded 25 ms.
- [ ] Verify that terrain, units, particles, shadows, cards and targeting remain aligned while turning. Check for missed display periods even when the camera counts match.
- [ ] Check left stick A/D and W/S and right stick Q/E while pointing with the other hand. Verify wheel zoom returns on exit.
- [ ] Test Partial VR in Virtual Desktop with and without background SteamVR tracking. Check cursor turning, native unit orders and loss of focus.
- [ ] Hold X and select three cards, then three individual battlefield units. Test keyboard Ctrl and check ordinary card double-clicks after release.
- [ ] Turn slowly for ten seconds per mode with Early, After submit and Serial (Ctrl + Alt + W). Compare Pacing, Motion and Frame budget at the same eye size. Repeat with Spacewarp disabled if available.
- [ ] Compare streaming and one request at a time with Ctrl + Alt + N at 100% eye output. Check card double-clicks, recentering and wrist casts in both modes.
- [ ] Compare image alignment at 0, 1 and 2 (Ctrl + Alt + D) with motion correction enabled.
- [ ] Compare 40%, 125% and 150% eye output using the same text. Restore 100%.
- [ ] Drag a formation with left grip + trigger and right trigger or B. Repeat with keyboard left Alt. Check green changes back to gold and Shift still queues orders.

- [ ] With correction on, compare Live turns on and off at level 5 during a slow turn past a banner. Check Ctrl + Alt + T after ten seconds in each mode.
- [ ] Repeat at level 2 and Off. Check roll, lean, pointer alignment, recenter and HUD return.
- [ ] Compare the Motion log samples in deployment and a busy battle. Check XR, head turns, game turns and peak submission gaps.

- [ ] Save matching game and eye crops with the filter on and off in a paused battle. Check details on distant units and colours on a stationary banner.
- [ ] Tap one card twice at different points. Try neighbouring cards, a hold, a drag, a Shift order and a mouse double-click. Repeat while holding B. Verify the camera only moves for a matching pair.
- [ ] Run the [clarity comparisons](VR-clarity.md) with the same formation and stream settings.
- [ ] Start and stop with Ctrl + Space. Try left grip plus left stick click both ways with desktop Touch gamepad emulation enabled.
- [ ] Compare the same distant formation at Clear, Wide, Fine and Focus with eye output fixed. Check top and bottom margins during turns.
- [ ] Check both submitted eye rectangles in the log after switching eye output, then compare TAA High and FXAA at the same game resolution.
- [ ] Verify the book shows the current stick layout and cursor mode.

- [ ] Compare head smoothing at Off, 2 and 5 on a fixed landmark. Repeat with pointer smoothing and a distant unit.
- [ ] Unlock, move and resize all four HUD panels. Verify the saved layout, original desktop HUD, targeting and reset after restarting VR.
- [ ] Hold left grip and click the right stick twice, once to open Tab and once to return. Check position, height, heading and absence of stray orders.
- [ ] Verify panel size, readable text and aiming across all four tabs.

- [ ] Check left grip + Y hides the HUD once, holding it does not toggle again and the next click restores it.
- [ ] Hold left stick click while moving for 2.5x travel and test the cursor switch in Y > Gamepad. Check Paired recovery and compare refresh rate, pair rate and animation with rolling refresh on and off. Try drags longer than one second with A and right grip. Confirm B and right trigger both select and drag.
- [ ] Compare frame timing on the same view with Quest, Skeleton and Hidden. Keep the eye size fixed with stereo off.
- [ ] Tap and hold minus and plus on all three model axes. Verify a 1° tap, persistence and the beam starting at the skeletal fingertip during a drag.
- [ ] At battle start, hold left trigger until the gold outer ring appears and give three orders with A. Repeat with right grip. Release it and check that the next order replaces the queue.
- [ ] Compare 2 m, 20 m, 80 m and Terrain on nearby ground, distant slopes, airborne units and Full HUD.
- [ ] Change laser colour, width and reticle, then confirm all three survive a restart.
- [ ] Compare controller alignment with your hands. Check pitch, yaw and roll separately and verify that the beam stays on target.
- [ ] Compare the ghost hand against dark ground and bright sky at 40%, 60% and 100% opacity.
- [ ] Hold ascent at the ceiling and then descend. Cross a hill and reverse. Try one stick with the opposite controller resting.
- [ ] Compare a slow head turn with a seated Q/E turn. Record the source resolution and eye size.
- [ ] Compare the 150%, 125%, 100%, 75% and 60% readouts against a stationary label. Check head-turn smoothness at each size.
- [ ] Use both sticks, open the menu with left Y, point and select with the right trigger. Verify holding the trigger only acts once. Close and centre both sticks.
- [ ] Zoom out to 115% and 130%. Note HUD reach and any margins. Reset with Ctrl + Alt + 0.
- [ ] Watch moving units while facing a fixed landmark and compare the steady refresh counts with Ctrl + Alt + J.
- [ ] Hold and release the mouse side button. Repeat with F10 overview already active.
- [ ] Confirm the card strip fades, wakes before a click, and double-click still focuses the correct unit.
- [ ] Test a caster with portrait and right-hand abilities. Check both sides and the original layout after VR stops.
- [ ] Approach the ground, reverse the wheel, and cross a slope.
- [ ] Compare Tracked, Locked and Reverse against a fixed tower while tilting left and right.
- [ ] Try the left grip modifier. Change it to None and verify it after restarting VR.
- [ ] Confirm Touch mode. Select a unit, drag a selection box and issue a right-grip order. Switch back to mouse.
- [ ] Check the left portrait with and without abilities. Test right trigger and B. Raise a caster’s right wrist and click a spell with the left trigger. Check Shift stays up. Check dismissal on deselection.
- [ ] Check that Head select is on, look away after half a second, then try a full second on each wrist. Check that the spell is selected once.
- [ ] Raise both controllers high, check the scroll opens, then lower just one to dismiss it. Test normal aiming and grip orders again.
- [ ] Compare Quest, Skeleton and Hidden. Check both eyes, left and right grip placement, fingertip alignment and laser endpoint.
- [ ] Compare flying-unit silhouettes at depth strengths 9, 10 and 11, then with stereo disabled.
