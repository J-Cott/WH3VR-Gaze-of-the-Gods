# WH3VR - Gaze of the Gods 0.47.1 | Quest playtest

Use a small single-player custom battle. Follow the installation and camera checks in GUIDE.md first. Leave the battle in deployment. Stop if you feel uncomfortable. Press **Ctrl + Space** to leave VR before exiting the battle. Use **Remove** in Setup before multiplayer.

## Campaign map

1. Load a single-player campaign save without unsaved progress. Put the headset on, click the game and press Ctrl + Space on the map. The map should appear in stereo within a few seconds. Look around slowly. The ground should not rise or sink as you turn your head.
2. Fly with the left stick. Turn and change height with the right stick. Go down to an army and back up.
3. Point at an army and pull the right trigger. Point at open ground, then hold and release the right grip or A to move it. Point at a settlement and select it.
4. Point at the end turn button and the panels at the bottom. The laser should land where you aim. Hold the right stick in for the flat screen and compare.
5. Open diplomacy and technology, then close them. Each should appear flat and the map should return in stereo.
6. Click the padlock near a panel. Drag the end turn button and the minimap closer by their striped handles, click both in their new places, then lock the panels again. Restart VR and check that they stayed.
7. Fly over mountains and turn your head slowly. The 3D view should not drop out and the camera should not bob.
8. In a battle press Ctrl + Alt + F. Double-click a unit card. The camera should fly to the unit. Hold the left trigger, then add the left grip, then hold X: the cursor should turn gold, green and blue.
9. Point at open ground, near and far, and on a hillside. The ring should lie where the beam ends, for both eyes. Select an army, hold the right grip or A and check that the game's path ends in the ring before you let go.
10. Click a settlement's name on the map, a name in the province panel and a lord in the list at the top right. The view should move there each time. Click a building slot. The view should stay.
11. In a battle, open the magic and ability wheels and point at each icon for a few seconds. The tooltip above the wheel should stay still, and none should flash at the side.
12. Leave VR with Ctrl + Space. The normal campaign camera should work as before.
13. Send session.log if anything is off. Lines that begin with Campaign show what the game's camera did.

## Clean views and the taller spell window (0.47.1)

1. Take control of a unit and look at where the unit cards, minimap and spell wheel usually are. Nothing should be left there, in third and in first person, while you walk and turn.
2. Leave the unit. The HUD should come back at once and be solid.
3. Select a caster in an army with army abilities and look at your right wrist. The window should reach over all the army abilities. Point at one: its tooltip should open, and the left trigger should use it.
4. On the campaign map, click on empty ground so that no lord or settlement is selected. The lock should disappear. Select a lord and it should return.

## Fight as one unit (0.47.0)

Tick Derpy's Third-Person Battles and memreader Plus in the launcher. Use a small custom battle with a lord on foot, one melee and one ranged unit. Clear the space around you.

1. Select the lord and press left grip + Menu. The camera should go behind him in 3D. Look around and lean: only your head should move the view, never the left controller.
2. Walk with the left stick while you look in different directions. Turn with the right stick. Push it up until the view is first person, then click it to go back.
3. Swing at an enemy. One swing should give one blow, and the controller should shake when the blow is struck. Hang your arm and walk about: nothing should strike by itself.
4. Raise the sword until it glows, then strike. The blow should be heavy. Hold the sword across your face and check that a ring of light appears and the lord blocks.
5. Hold X and flick the right stick to choose an ability. Pull the right trigger. For a spell with a target, point with the laser and pull the trigger again.
6. Press left grip + Menu. Your own camera should return to where it was, and the HUD with it. Try the melee unit and the ranged unit. Press B on the ranged one and aim with the laser.
7. Open Y > camera icon > Game menu while you control a unit. The laser should work on the menu.
8. If something is off, send session.log from the BattlefieldVR folder. Search it for "Unit control" and "Sword".

## Cursors on the campaign map (0.46.1)

1. Select an army. Hold the laser on open ground, on an enemy army in reach and on ground with attrition. The cursor at the end of the laser should change as it does on the monitor.
2. Point at an enemy straight ahead and a little below you. The army panel should slide away, and the ring should not stay red. Right-click to attack.
3. Point somewhere else. The army panel should return within a second.
4. If the plain dot stays, search session.log for "Campaign cursor". It says what is missing, for example "other window" or "hidden by the game". "Panel in the way" and "Moved aside" show when a panel moved.

## Clicks and panels on the campaign map (0.45.2)

1. Select an army. Click a unit card, a button beside the cards, the frame of the minimap and a place on the minimap. The view must keep following your head after each one.
2. With the army still selected, right-click open ground close to it, on both sides and further away. Hold the grip or A to see the path, then let go to march.
3. Point just above and beside the army panel. The ring should be white or gold there, not red with a cross.
4. If a click does nothing, look for "Map pointer on" in session.log. It says what the laser was on: map, panel, hidden panel or nothing.

## Steady unit edges

1. In Paired with both eyes, stop close to a standing unit and hold still. Its edges should not shimmer.
2. Watch a marching unit from the side, then move the camera past it.
3. Press **Ctrl + Alt + S** once for full motion and compare. The next press selects alternating eyes, the third returns to steady edges.

## Wrist rings, Menu button and overcast

1. Hold a controller in view and look at the battlefield. Nothing should open. Look at the blue ring below the controller. The wheel should open above the hand after a quarter of a second.
2. Select a caster and open the right wheel. Click the button with two small blue arrows with the left trigger. The wheel should stay open and the spells should show their overcast versions.
3. Tap Menu on the left controller. Ranges and orders should appear and stay until the next tap. Hold it longer and they should disappear on release. Virtual Desktop can leave VR on a long press.
4. Switch the stereo mode to Depth and back to Paired. The numbers above the unit cards should stay in the same place in both eyes.

## Unit groups, unit camera and selection outline

1. Select a large unit with others standing behind it, such as a chariot, and go close. Look at the gaps beside it while moving your head. There should be no green patches on the units behind.
2. Select some units, hold **X** and click a number above the unit cards. The box should turn green. Click empty ground, then the number, and the units should be selected again.
3. Select one unit and press Insert. The camera should drop to shoulder height behind it and the whole HUD should disappear. Press it again to return with the HUD.
4. If a box does not turn green or the HUD stays, look for “Unit group” and “Unit camera” lines in session.log.

## Interface layer, exit menu and new models

1. Enter VR with **Ctrl + Space**. It should start in Paired with both eyes every frame.
2. Look at the edges of the unit cards, portrait, magic wheel, timer and minimap while turning slowly. They should look like the 2D and Depth modes. Then find the “Interface layer” lines in session.log. “separate” means the new method is active.
3. Open Y > sliders icon and set Unit card bar to See-through when idle. Look away from the bar and check for flicker. Set it back to Always solid.
4. Choose Y > camera icon > Game menu. WH3's exit menu should open with no grab strips or wrist panels in front of it. Press the Menu button to close it.
5. Open Y > book icon and compare every label with what the button does.
6. Switch Hands between Quest and Skeleton. Press each button, the triggers and both sticks and watch the model.
7. Optional: set Start battles in to VR, restart a battle and check that VR opens when the battle is ready.

## Both eyes every frame

1. Enter Full VR in Paired. Expect the banner “Both eyes every frame”. Hold still, then turn slowly over nearby units, distant terrain and the skyline.
2. Press **Ctrl + Alt + S** twice to compare with alternating eyes. Watch running cavalry, flying units, banners, smoke and spells in a busy fight. Note doubled edges, shimmer or wobbling terrain in either mode.
3. After ten seconds in each mode press **Ctrl + Alt + T**. Both eyes should follow the XR rate closely. Alternating eyes stay below half.
4. If “Depth mismatch” keeps returning, select another buffer in Generic Depth.
5. Include the Both eyes, Stereo delivery, Setup detail and Frame budget log lines from both modes.

6. Look at spirits, auras or spell effects close to the camera in both modes. They should stay steady. Note any that still flicker or look doubled.
7. Resize the magic wheel from 50% to 150% and back with a caster selected, then select another caster. Spells should stay on the ring and the army slots just above it.

## Wrist tooltips, new handles and hands

1. Select a caster and look at the ring behind the right controller. Rest the laser or your gaze on a spell for a moment. The game's tooltip should open above the wheel. Repeat on the left wrist with abilities, and with a spell on cooldown.
2. Unlock the HUD. Drag the battle timer and the minimap by their handles. Their strips hang below the top edge until you move them down. Restart the battle and check that both stay in place.
3. Resize the portrait from 50% to 150% with abilities showing. They should stay on its rim.
4. In the flat screen (Ctrl + Alt + F) hold the left stick down while moving. Compare the speed. Clicks must not queue orders.
5. Press Insert on a unit and push the right stick up and down.
6. Open Y > beetle icon. Tap a few lines and check that the value on the right changes.

## Stereo throughput

1. Connect at 90 Hz or higher. Start a single-player battle, enter Full VR in Paired.
2. In deployment, look at a nearby unit. Turn gently for 20 seconds. Press Ctrl + Alt + T for the latest five-second average. Repeat during battle.
3. Press Ctrl + Alt + S twice first to select alternating eyes. Compare Ctrl + Alt + N at the same location for another 20 seconds. This switches back to the older pose clock. Press again to restore battle clock.
4. Test Insert on a moving unit. During sync loss after 180 ms the preview should stay live. Check for resumed stereo and the Matrix stereo preview count.
5. Check session.log for Stereo delivery. Record consecutive five-second intervals, draw rate, submitted pairs/s, eye percentage and clock. Reject intervals with reversed stereo, broken geometry or unacceptable ghosting regardless of rate.

## Camera and HUD regression checks

- In the fixed screen, look level, then slightly up and tap Y. The centre should follow your gaze and stay fixed when you turn. Test both sets of + and - keys, then aim at all four corners. With the ray away from the bar, compare right stick up/down against the physical X/Z keys and check release.
- In Paired, move the unit bar. It has a lock and a grip only. Change its size with the game's UI scale setting. While turning, check that both ends of the bar and the cards move together. Try wide zoom looking down. Check for a dark fade instead of stretched brown terrain.
- With a single infantry unit selected, press Insert, look around, follow its movement, and press Insert again. Check UI and position restoration, then try no selection and unit loss.
- Compare matched pairs/s, rolling updates/s and recovered views in session.log during the same battle. A recovered view may contribute to a pair. It does not count as a pair by itself.

## Direct Touch screen and live HUD

1. In deployment with Virtual Desktop connected, press **Ctrl + Alt + F**. Release both sticks. Strafe left and right, then move forward and back. Turn and raise the camera with the right stick. Combine left strafe and right turn. After trying all four axes the Flat sticks log should reach 15.
2. Aim at a card, select with the right trigger, drag an order with A, then recenter with Y. Check that letting go stops movement. Exit with left grip + left stick click. Test the same shortcut from the Wheel only banner using **Ctrl + Alt + F**.
3. Enter Full VR with **Ctrl + Space**, then Paired with **Ctrl + Alt + Z**. Turn slowly while hovering cards and changing selection. Alternate **Ctrl + Alt + Y** and compare the portrait, magic, stats, cards and wrist views. Check for double edges, flat terrain patches and missed clicks. Include Live HUD and Stereo refresh log lines.

## Movement and paired stereo

1. Hold the left stick forward, press it down without centring, then release the click. Travel should accelerate to 2.5x and return immediately without switching cursor. Repeat with keyboard WASD. Check that climbing and turning stay at the same speed. Left grip then left click still exits VR.
2. While stationary, compare Depth with **Ctrl + Alt + Z** or **Y > Camera > Stereo mode > Paired (test)**. Check near and far geometry, then flying units and magic. Verify eye ordering, any doubled moving edges, cursor accuracy and the view on a slow turn. Switch back if uncomfortable.
3. After six seconds press **Ctrl + Alt + T**. Record XR, Refresh and Pairs while stationary, then again after slowly turning and descending a slope. Repeat with **Ctrl + Alt + J** to compare complete pairs only. Check for double images. Test full HUD and recenter. If sync is lost, check that Paired stays selected and recovers. Return to Depth manually if the scene freezes. Include Paired cameras, Stereo refresh and Camera poses log lines. Return to Depth before running the regular turn tests.

## Desktop pointer and separate sticks

1. Turn on desktop controller interaction and turn off Touch gamepad emulation. Start SteamVR through Virtual Desktop, return to desktop view and press **Ctrl + Alt + M** in deployment. Centre both sticks and release the keys.
2. Record whether you see SteamVR sticks, Xbox sticks or Wheel only. Check left up/down for W/S, left sideways for A/D and right sideways for Q/E. With SteamVR or Xbox sticks, check height on right up/down. Hold each for two seconds and release. Check diagonals, simultaneous movement and turning, and unwanted zoom.
3. Aim during travel. Check that dragging an order pauses travel. Press **Ctrl + Alt + M** again and check wheel zoom. Include the Desktop sticks and Desktop scroll log lines. Wheel messages alone cannot distinguish hands.

## Partial VR with gamepad emulation

1. Follow **Partial VR** in GUIDE.md. Leave SteamVR closed for the first pass. Check that left grip + B enables controls without leaving the desktop. Release the controls. Test diagonal movement, Q/E turns and both wheel directions.
2. Press Xbox View / Back. Aim with the right stick, double-click a card and drag a formation. Test X, left trigger, and left grip + trigger with selections and orders. Hold right stick click and steer the cursor to either side. Centre it, then release. Check that rotation stops.
3. Compare a slow turn with the same 2D view using keyboard Q/E. Check that camera motion stops on disconnect or focus loss. Reconnect with neutral sticks and re-enable after focus loss.
4. Optionally start SteamVR, return to desktop view, then press Y while facing forward. Record the banner. Test yaw, sideways lean, return to centre and Ctrl + Alt + F9. If tracking pauses, note whether the sticks still work. Leave Partial VR before testing Full VR.

## Check the Full VR controls

1. Enter VR with **Ctrl + Space**. If the mouse is active, select Y > Gamepad > Cursor to switch to Touch.
2. Hold **X** on the left controller. Check for a blue ring. Use the right trigger or B to select two non-adjacent unit cards, then a unit on the battlefield. Check that the earlier selections remain. Release X and select one unit. Check that the previous selection clears.
3. Tap **Y** to open and close the menu. Hold **left grip**, tap **Y** and release. The game HUD should disappear and the menu should stay closed. Repeat to restore the HUD.
4. Check a Shift order with the left trigger (yellow), then an Alt formation drag with left grip and left trigger (green). Check that releasing the controls clears the modifier.

## Adjust the battle HUD

1. Select a spellcaster and show the stats panel. Unlock the padlock above the cards. Try each striped grab bar, then tap minus and plus. Check one step per pull and that no order or selection happens while editing.
2. Use different sizes and positions for the cards, left portrait, magic wheel and stats. Check card double-clicks, spell and ability targeting, wrist crops and normal battlefield clicks. Repeat one edit with the mouse.
3. Set cards and portrait to 55%, magic to 70% and stats to 50%. Check that orders stay below the cards and that portrait trim, ability slots and their click targets scale together. Switch between a spellcaster and infantry. Turn slowly in Paired and look for a second copy of the stats rows. Compare the terrain around the wheels with **Ctrl + Alt + Y**.
4. Relock and switch to Tab, then back. Exit and restart VR. Confirm all four settings persisted and normal desktop play uses the original positions and sizes. Try Reset HUD and check for default sizes and a locked editor. Record HUD tree and HUD layout limited entries from session.log.

## Compare head turns

1. Use the same deployment, 100% eye output and stereo at 10. Close Full HUD and the menu. Wait eight seconds. Keep your head still and hold E continuously for twelve seconds. Press **Ctrl + Alt + T** and note the counts.
2. Turn your head slowly past a fixed banner for ten seconds. Watch for jumping, edge distortion and lag. Check click alignment after the turn. Draw rotation starts off. Only use **Ctrl + Alt + O** for an experimental comparison and turn it back off if artifacts appear. Compare terrain, units, HUD, targeting and particles. Record any separation. **Ctrl + Alt + K** disables matrix tracking as well.
3. Compare the Motion, Scene and Frame budget lines in the session log. Use a full five-second window entirely inside the steady turn. Confirm fresh, measured and rendered turns each equal the XR submission count. Check gaps and perceived smoothness separately. The measurement covers the first matching scene draw. Check the rest of the image visually because later draws can replace the camera binding. Missing matrix data cannot establish a pass.

From the source folder, run `python tools/turns.py "path/to/BattlefieldVR/session.log"` to summarise the most recent launch. HeldTurn marks windows with a sustained Q/E or stick turn. AllFrames requires a full window with measured direction changes and fresh captures equal to all submissions.

## Compare depth and sharpness

Use **Y > Camera**. Try Depth - and Depth + on a nearby unit. Expect 10, 9, 10, 11, then return to 10. Use **Ctrl + Alt + F6** twice to compare with stereo off and restore it.

Read the same label at 100%, 150% and 125%. Cycle **Eye output** or press **Ctrl + Alt + P**. From 100%, the cycle goes through 75%, 60%, 40%, the maximum, 125% if below the maximum, then 100%. Record the actual eye dimensions. The runtime may limit the maximum. Check head turns at each size.

Report the build, GPU, headset, runtime, target Hz, whether Spacewarp was active and any control issues. Include the matching Motion, Camera poses, Pacing and Frame budget lines from BattlefieldVR/session.log if possible. Check for personal information before sharing.
