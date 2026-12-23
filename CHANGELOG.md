# What changed

## 0.44.1

Version 0.44.1 makes the campaign map smoother. The script looked for the interface panels with a slow search about 25 times a second, which held up the game for 5 to 15 milliseconds each time. It now remembers them.

## 0.44.0

Version 0.44.0 lets you arrange the interface on the campaign map. The army panel, info panel, end turn button, missions, treasury bar and minimap each have the same handle as the battle panels: click the padlock, drag the striped handle, and use minus and plus for the size. The places are saved separately from those in battle, and **Y > Options > Reset HUD** puts them back. They now start closer to the middle of the view.

The 3D view on the campaign map no longer drops out for a moment near hills and mountains. The game measures its camera height from the ground in view, so the script now learns that ground as you look around. Turning your head no longer lifts or lowers the camera on uneven land.

In Partial VR on the flat screen (**Ctrl + Alt + F**), a double-click on a unit card moves the camera to the unit again. Both clicks now land on the same spot even if the laser trembles. The cursor also changes colour with the order keys: gold for Shift, green for Alt and blue for Ctrl, with a ring around it.

## 0.43.0

Version 0.43.0 adds the campaign map, as a first version. Start VR on the map of a single-player campaign with **Ctrl + Space** or left grip + left stick click. Both eyes get their own view, as in Paired battles. The sticks fly, turn and change height, and flying is faster from higher up. The right trigger clicks, and the right grip or A gives the right click that sends an army. The interface is drawn a little smaller so that its corners are in view. Hold the right stick in for the whole screen, flat. Diplomacy, technology, the screen before a battle and other full screens appear flat by themselves, and so do cutscenes. A click that makes the game jump to another place takes you there. The campaign camera has a fixed field of view and cannot look above the horizon. The unit camera, wrist wheels and panel handles are for battles only. Add CampaignScale to the [VR] section of settings.ini to change the size of the map (8 is the default, a higher number makes the map smaller).

## 0.42.0

Version 0.42.0 adds a small ring of drifting blue magic behind each controller. It shows that hand's wheel small and see-through. Look at the ring to open the wheel: abilities on the left, magic on the right. Raising a hand no longer opens it by itself. The **Menu button** now holds down WH3's Space bar to show ranges and orders. A short tap keeps it on until the next tap. **Left grip + Menu** starts and ends the unit camera, because pressing both sticks shows the frame rate in Virtual Desktop. WH3's exit menu is under **Y > camera icon > Game menu**, and the Menu button closes it. The overcast button and the page arrows on the wheels can be clicked. Depth stereo keeps the interface still, so the unit group numbers stay in line with the cards in both eyes.

## 0.41.0

Version 0.41.0 shows each eye its own picture in Paired. The eye WH3 did not draw now shows its own last image, moved to the new camera, so unit edges no longer switch between a real and a rebuilt version. The view still follows the camera on every frame. What moves by itself, such as a marching unit, is one frame older in that eye. **Ctrl + Alt + S** steps through steady edges, full motion (0.40.0) and alternating eyes. Gaps beside units no longer take their colour from the unit in front.

## 0.40.0

Version 0.40.0 steadies the edges of units in Paired. Each eye shows the game's own picture on one frame and a rebuilt one on the next, and the two did not agree at the edges. Smoothed edge pixels now stay with their unit, the search no longer steps over the last column of a unit, and gaps beside a unit always use that eye's own last picture.

## 0.39.0

Version 0.39.0 adds WH3's unit groups to VR. Nine number boxes sit above the unit cards. Click a number to select that group. Hold **X** and click one to make a group from the selected units. A box is brown while its number is free and turns green once the group exists. Press **left grip + Menu** for the unit camera at shoulder height, and again to return. It now hides the whole interface with the game's own K key and brings it back afterwards. In Paired, the coloured line around a selected unit stays on the unit in both eyes and no longer fills the gaps beside it.

## 0.38.0

Version 0.38.0 separates the interface from the battlefield in Paired. The add-on copies the finished 3D picture just before WH3 paints its interface, so each panel keeps its real transparency and the battlefield around it stays in stereo. If that moment cannot be found in the game's frame, the older mask is used and session.log says so on an “Interface layer” line. Full VR now starts in Paired with both eyes. The unit bar stays solid unless you switch on see-through. The left Menu button opens WH3's exit and options menu, and the mod's strips and wrist panels hide while it is open. The VR menu gains an Options page and a labelled controls page. The controllers use Quest 3 shapes and the skeletal hands have new models.

## 0.37.0

Version 0.37.0 shows the game's own tooltip above the wrist wheel for the spell or ability under the laser or your gaze, also while it cools down. The battle timer and the minimap have grab handles. The portrait's abilities stay on its rim at every size. The unit bar fades to 10%. Skeletal hands are fainter, with light vapour around them. Holding the left stick down speeds up Partial VR as well. The shoulder camera starts slightly higher and the right stick sets its height. A Debug page in the VR menu lists and presses every shortcut.

## 0.36.0

Version 0.36.0 keeps see-through effects steady in Paired. Spirits, spells, smoke and glows have no depth of their own, so the rebuilt eye used to throw them sideways on every second frame. Each eye now keeps its own picture of them. The unit bar moves but no longer resizes, because WH3's cards cannot be scaled without broken artwork. Use the game's UI scale setting for its size. Spells and army abilities are measured from the game's own layout before every resize, so they stay on the wheel.

## 0.35.0

Version 0.35.0 gives every game frame the newest head position in Paired. In 0.34.0 two frames still shared one, so movement advanced at half the frame rate. Shoulder view keeps both eyes refreshing. After a depth mismatch the mod now tries again by itself. See-through parts of the HUD show the stereo battlefield instead of a second, flickering camera view. Unit cards scale with their pictures and spacing, the grab strips follow the panel size, the army abilities rest on the magic wheel, and unit stats stop at 85% because WH3 cannot shrink its text.

## 0.34.0

Version 0.34.0 refreshes both eyes from every game frame in Paired. WH3 still draws one camera per frame. The other eye is rebuilt from the same frame with its depth and measured camera, so the two eyes no longer show different moments of a battle. **Ctrl + Alt + S** compares it with the alternating eyes of 0.33.0. The mod also keeps its mailbox and log files open instead of reopening them on the game's render thread. The rebuilt eye has been measured on synthetic scenes only. It still needs a headset test.

## 0.33.0

Version 0.33.0 scales fixed artwork and order buttons with their panels. The army ability column follows the magic wheel. Paired mode measures the visible stats panel and preserves stereo in the outer corners of the wheels.

## 0.32.0

Version 0.32.0 removed the experimental Draw Eyes mode. Older DrawEyes entries are ignored. Ctrl + Alt + O has no effect in Paired. The separate draw rotation option outside Paired remains off by default.
