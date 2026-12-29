# What changed

## 0.47.1

Third and first person no longer show a faint, late copy of the places where the interface usually is. The same goes for battles with the HUD hidden by K.

The spell window on the right wrist now reaches up over the army abilities, and you can point at them and use them there like spells.

On the campaign map the lock disappears while no lord, army or settlement is selected.

## 0.47.0

You can now fight as one of your own men in VR, in third person or through his eyes. Select a unit and press left grip + Menu. The view is in full 3D and only your head moves it. The left stick walks him where you look.

Swing your right hand to strike with the sword. Raise the sword and hold it for a moment to make the next blow a heavy one. Hold it across your face, or squeeze the left grip, to guard. The controllers shake when a blow is struck and when he is hit. Units that shoot aim with the laser from your right hand. Three small bars above the left hand show health, stamina and ammunition.

This needs two mods from the Steam Workshop: Derpy's Third-Person Battles and memreader Plus. Derpy's mod does the fighting. This version puts it into the headset, so the left controller no longer drags its camera around. Without those mods, left grip + Menu gives the old unit camera. You can also choose that under Y > Options.

In the VR menu, Stereo mode moved from the Options page to the Camera page only, and Minimap to the Controllers page only.

## 0.46.1

The laser on the campaign map now really shows the game's own cursor. Version 0.46.0 checked for the wrong window. WH3 draws in a window inside its main window, so the check failed every time and the plain dot stayed.

You can now point at the map behind the army panel. The game keeps that panel in the middle of its own screen, so an enemy there got no sword and no order. The panel slides away while you point there and returns afterwards.

## 0.46.0

Campaign VR mirrors the active Windows cursor for Touch and mouse users. The icon follows the laser in 3D, keeping its click point on the ground ring. The blocked marker and wrist controls retain their own feedback.

## 0.45.2

Version 0.45.2 is meant to stop the campaign map locking up in VR. The script searched a name in a way that WH3's own version of Lua cannot handle, and that broke the game's script engine. It happened on the first click on a panel, such as the minimap or a button of an army, and then the camera stood still while the interface and music went on. The crash in 0.45.0 most likely had the same cause.

Settlement names on the map now take you there when you click them. The same search never found them before. A click on the minimap takes the view to that place.

Right clicks to move an army now work beside the army panel. The headset treated the whole box around a panel as the panel, also where it was empty, and refused clicks there. It now looks at what is really painted. The red ring with a cross appears only where the game has a real button or picture in the way.

The ring on the ground is a third smaller, with thinner lines and a smaller dot.

## 0.45.1

Version 0.45.1 is meant to stop a crash that came with 0.45.0: selecting an army on the campaign map in VR closed the game. The script no longer listens to the game's own click and selection events. The headset tells it where you clicked, and it looks up the name or card there a moment later. The flag above an army on the map only selects it now. Cards in the lists and settlement names still take you there.

## 0.45.0

Version 0.45.0 makes the laser exact on the campaign map. It now finds the spot where it meets the ground, from the depth of the picture you see, and that spot is what gets clicked. Before, the click could land some way beside it, more so close to the ground. A ring lies on the map at that spot, with a bright dot in the middle, and it stays there for both eyes. It turns gold while you click and takes the colour of Shift, Alt or Ctrl. A red ring with a cross means that the game still has one of its panels at that place on its own screen, so nothing can be clicked there. Turn your head a little and it turns back.

A click on the name of a settlement, on the map or in the province panel, or on the card of a lord, hero or province in the lists now takes the view there. So do the icons on the minimap, the buttons for the next army or province, and the heading of a mission that has a place on the map. Building slots and other buttons leave the view alone.

In battle, the tooltip above a wrist wheel no longer flashes. The headset keeps a steady picture of it, removes the game's own copy from the side of the view, and no longer lets a glance at another icon take over while the laser is on the wheel.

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
