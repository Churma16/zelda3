# Modern mode features

This fork adds optional "modern" features to zelda3. Every feature is off by default.
With all of them off, the game plays exactly like the original.

The launcher's Settings sheet has three styles:

- **Modern** (the default, set by the first-launch setup, which also turns on full screen): every feature on (the horse too), plus the game's own options (L and R item switching, the bug fixes and the rest). It leaves out "Show all secrets on the map" (a spoiler), "Cycle only the first 4 items" (a limit) and the companion API (a local web server). Zoom out is 150%.
- **Classic widescreen**: 16:9 with the widescreen camera, the wide title screen, the sharp world map, the detailed maps, no sprite flicker and autosave. Nothing else changes.
- **Classic**: the original game in 4:3, with sprite flicker and no autosave.

Turn a single feature on or off in Settings → Advanced… → Modern, or set its key in the `[Features]` section of `zelda3.user.ini`. The sheet then shows **Custom**. Sound, the window (full screen is in Advanced… → Graphics), the keys and the gamepad are not part of a style.
The Modern pane groups the features by theme. When a feature misses what it needs (a widescreen aspect ratio, the optimized renderer, the detailed maps or the seamless overworld), the pane turns its control off, and a line under it says what it requires. The control comes back when the need is met.

## Item bar

Key: `ItemBar = 1`.

Pick an item without opening the item screen:

1. Hold **R** in the overworld or in a dungeon. A row of your items appears at the bottom of the screen, with the name of the highlighted item above it.
2. Press **Left** or **Right** to move the highlight. Hold the button to keep moving.
3. Release **R** to equip the highlighted item on **Y**.

While the bar is open:

- Press **B** to close the bar with no change.
- Press **Y** to equip the highlighted item at once.
- With `ItemSwitchLR = 1`: press **X** or **L** to give the highlighted item to that button. The letters under each tile show which buttons hold that item. Press the button again on the same item to take the item off the button. While X holds an item, Select opens the map; with no item on X, X opens the map again. With `ItemSwitchLR = 0`, X always opens the map.

More details:

- The game pauses while the bar is open.
- The bar shows your items in inventory order. If you reordered items with `ItemSwitchLR` (Y + direction in the item screen), the bar uses that order.
- With `ItemSwitchLR = 1`, a quick tap of R still switches to the next item. Hold R a little longer to open the bar. With `ItemSwitchLR = 0`, R opens the bar at once.
- With the item bar on, R opens the bar, so R can't hold an item of its own. Use X or L for that.
- The item names are in English only.

## Widescreen camera

Key: `WidescreenCamera = 1`. Needs a widescreen `ExtendedAspectRatio`, such as 16:9.

In widescreen, the original camera stops at the edge of each overworld area. The sides of the screen then turn black near the edge. With this key on:

- The camera stops a little before the area edge, so the whole wide screen always shows the area.
- Link can still walk all the way to the edge.
- The scroll to the next area starts and ends with the full wide view. It takes a little longer than the original scroll.
- When you come out of a door near an area edge, the camera glides into place in about half a second.
- Near the area edge, Link can stand in the side parts of the wide screen. He, his follower and the death scene show there correctly. The circle wipe at a door closes on Link.

Dungeons and other screens keep the original camera.

## Modern start menu

Key: `ModernMenu = 1`. In the launcher: Advanced… → Modern → Modern menus. The same switch turns on the modern file select (below).

Start opens a new item menu in place of the game's menu. It has the look of the detailed maps: it fills the whole screen at 4 times the SNES resolution, with sharp text. It is there on the frame of the press: nothing slides in, and the HUD does not move.

- The **d-pad** moves the cursor among the items you have. The item under the cursor is the item on **Y**, as in the game's menu. Hold a direction to keep moving.
- **A** on the bottle goes to the next bottle. A list under the items shows what each bottle holds.
- **Start** or **B** closes the menu. **Select** goes on to the save choice.
- The name of the item shows under the items. Bombs and the bow also show their count.
- The right side shows the sword, shield and mail, the gloves, shoes, flippers and Moon Pearl, what Link can do (lift, read, talk, pull, run, swim), the pendants or the crystals, and the pieces of heart. In a dungeon it also shows the map, the compass and the big key.
- The top line shows life, magic, rupees, bombs, arrows and keys, because the menu covers the HUD.
- With `ItemSwitchLR = 1`: hold **X** (or L or R, when that button holds an item) and move the cursor to choose that button's item. A letter on each item shows its button. Hold **Y** and press a direction to move the Y item to another place in the order.
- The top line has a **Save and quit** box. Press up from the highest item of a column to go to it, and **A** saves the game and goes to the title screen. Down goes back to the items. The next time you play this file, the game asks where to start, as after its own save and quit. Before the game can save (the start of a new game), the box is not there.
- On the iPad and the Apple TV the top line also has a **Settings** box, left of the other one. **A** opens the app's settings screen; left and right change the box. On the Apple TV, Play/Pause on the Siri Remote opens the same screen at any time.
- The game holds still while the menu is open, as with the game's menu.
- The names are in English only.

## Modern file select

Key: `ModernMenu = 1`, the same switch as the modern start menu.

The screen where you choose a file fills the whole screen, in the look of the start menu. Each of the three files has a card with:

- Link as he is in that file, with his sword, shield and clothes; the name and the hearts
- the next step of the quest, for example "Free the seven maidens", and the place of the last save
- the items, the gloves, shoes, flippers and Moon Pearl, and the pendants or the crystals (not on a 4:3 screen, which has no room for them)
- the date of the save, the play time, the secrets found, the rupees and the deaths

How to use it:

- The **d-pad** chooses a file, "Copy a file" or "Erase a file". **A** or **Start** is OK. **B** goes back.
- Before the game erases a file, or copies over a file in use, it asks, and the cursor starts on **Cancel**.
- An empty file starts a new game. The keyboard for the name shows all letters at once. **A** types, **B** erases the last letter, and **Start** (or Done) ends. B with no letters goes back.

**Files from before this screen.** The original save does not hold the date, the place, the play time or the secrets. A file shows them from its first save with this switch on. Its play time then says "over", because the time before is not known. The numbers are in a part of the save that the original game does not use, so the save still works with the switch off, and it goes to your other devices as before.

## HUD in the corners

Key: `WidescreenHud = 1`. Needs a widescreen `ExtendedAspectRatio`, such as 16:9.

In widescreen, the original HUD stays in the middle, where it sits on a 4:3 screen. With this key on, the HUD moves to the top corners of the wide screen:

- The magic meter, the item box and the rupee, bomb, arrow and key counters go to the top left corner.
- LIFE and the hearts go to the top right corner.

The HUD keeps its place in dungeons too, also where the sides of the room are black, and when Link dies. Text boxes and the item, map and save screens do not change.

## Minimal HUD

Key: `MinimalHud = 1`. In the launcher: Settings → Advanced… → Modern, "Minimal HUD". Needs the optimized renderer (`NewRenderer = 1`).

The HUD slides up out of view when nothing on it changes for 3 seconds. It slides back down:

- When the hearts, the magic, the rupees, the bombs, the arrows, the keys or the selected item change.
- While health is low (when the low health beep sounds), for as long as it stays low.
- While the item bar is open, and in the item menu, text boxes and other screens outside normal play.

HUD layouts: the classic HUD has both keys off. `WidescreenHud = 1` puts the HUD in the corners. `MinimalHud = 1` hides it until something changes. The two work together. The secret gem moves with the HUD.


## Seamless overworld

Key: `SeamlessOverworld = 1`. Needs the optimized renderer (`NewRenderer = 1`, the default). Works in 4:3 and in widescreen. In widescreen, turn on `WidescreenCamera` too.

In the original game, the screen stops and scrolls when Link reaches the edge of an overworld area. With this key on:

- The next area shows at the edge of the screen before you get there, with its own colors.
- Link walks into the next area with no stop and no scroll. The camera follows him.
- Trees, walls and water at the edge block Link on both sides, as everywhere else.
- Enemies and people near the edge are there before Link crosses and stay after he crosses. They keep their own colors on both sides.
- An enemy of the other area that leaves the screen goes away. It comes back like any enemy when you return to where it started. A dropped item (a rupee, a bomb) of the other area also goes when it leaves the screen.
- A person who follows Link (the old man, the dwarf, the purple chest, the super bomb) keeps following him into the next area. The kiki and the locksmith stay in their own area, as in the original game: they stop following when Link walks into another area.
- The music changes a moment after Link enters an area with other music.

Some edges keep the original scroll:

- Into and out of the Lost Woods and the Skull Woods (they have a canopy of trees on top).
- Into and out of the area around the Pyramid of Power.
- Between areas with different clouds, fog or rain, such as at the top of Death Mountain.

Before one of these edges, Link waits a moment while the camera moves back. Then the original scroll runs. Doors keep their original transitions.

## Zoom out

Key: `ZoomOut = 150` (a percent from 100, off, to 200). Needs `SeamlessOverworld = 1`. In the launcher: Settings → Zoom out.

The screen shows more of the world, with smaller pixels: outdoors, and inside houses, caves and dungeons. The window stays the same size, so the game still fills it. For example:

- At 150%, the screen shows 1.5 times as much of the world in each direction. At 16:9 the game draws 596 × 336 pixels instead of 398 × 224.
- At 200%, it shows twice as much: 796 × 448 pixels at 16:9.

Change the zoom while you play, as in a web browser:

- ⌘= (or ⌘+) zooms in: less of the world, bigger pixels. The smallest is 100%, the normal screen.
- ⌘- zooms out: more of the world, in steps of 25%, up to 200%.
- ⌘0 goes back to the `ZoomOut` setting.
- The view glides to the new size in about a quarter of a second, like the zoom of the detailed map. At the edge of the world it grows away from the edge, so it never shows past it.
- The keys work with `ZoomOut = 100` too, as long as `SeamlessOverworld = 1`. The game does not save the change: the next start uses `ZoomOut` again.
- While a detailed map is open, ⌘= and ⌘- zoom the map, as R and L do.
- On Windows and Linux the keys use Ctrl. Change them in the launcher: Settings → Advanced… → Keyboard → Zoom (KeyMap keys `ViewZoomIn`, `ViewZoomOut`, `ViewZoomReset`).

Zoom with the joypad: `SelectZoom = 1` (needs `SeamlessOverworld = 1`). In the launcher: Advanced… → Modern → Zoom with Select + L or R.

- Hold Select, then press L to zoom out or R to zoom in. Each press is one step, as ⌘- and ⌘= are.
- On a detailed map, Select + L and Select + R zoom the map.
- The L or R of a zoom does not use an item or lock on.
- With this on, Select alone acts when you let it go, not when you press it. Select still opens the save menu, and opens or changes the map where X is an item button.

What changes in the overworld:

- Enemies and people in the bigger view are awake, so they move and can see Link. More enemies can come at you at once.
- The HUD stays at the top of the screen. With `WidescreenHud = 1` it stays in the top corners.
- At the edge of the world, the camera stops early, so the screen never shows past the world. Link can still walk to the edge.
- At the edges that keep the original scroll (the Lost Woods, the Skull Woods, the Pyramid of Power, cloud changes), the scroll also shows the bigger view. Each area keeps its own colors while it scrolls. At a cloud change on Death Mountain, the area you leave takes a light tint until the scroll ends.
- The sky behind the Pyramid of Power also shows from the areas around it.

What changes indoors:

- You see the whole room, or more of a big room. A small room sits in the middle of the screen.
- Around the room you see the rooms next to it that you have already been in, on the same floor of the dungeon. Only the parts you have walked through show. Rooms you have not found yet and dark rooms stay black. Two exceptions: when you step into a doorway, the room behind it shows; and a hall that goes on over several rooms with no wall or door between them (the Desert Palace has the biggest) shows as one space. The rooms around show no enemies or people.
- Around houses and caves the screen stays black.
- In a big room the view follows Link and stops at the room's walls. Where you have already been past a wall, the view keeps following Link and shows the room beyond it. In an open hall it follows him from one room to the next with no stop.
- In a dungeon, a door to a room you can see does not stop the game. Link walks through, the picture does not jump, and the view glides to the new room. A plain door takes about a quarter of a second. Where doors close behind Link (shutter doors), he walks a little further into the room first, as in the classic game.
- The classic scroll stays for stairs, dark rooms, rooms on another floor or with other wall graphics, and for caves and houses. There you see both rooms while the screen scrolls.
- A room you enter for the first time appears at the door, because the game has not drawn it yet. The enemies of the room behind you go away at the door.
- The iris, the dungeon map fade, death, the boss victory and falling into a hole all keep the bigger view.
- The iris closes and opens over the whole screen: indoors at doors and after a fall, and when Link dies. At a door outdoors it keeps the size of the classic screen.
- When Link dies, indoors or outdoors, the view stays as it is until the iris closes on him. The red screen then fills the whole screen. When a fairy revives him, the whole view fades back in.
- Text boxes, the game's own menus and the GAME OVER screen stand in the middle of the screen, also in a room where Link is far from the middle. A text box still takes the half of the screen without Link.

Where the view stays normal:

- A dark room lit by the lantern shows the normal view, because the light cone covers only the normal screen.
- The dungeon map and the world map show the normal view.
- The bird flies in from the edge of the normal view, so it appears inside the bigger view.

## Wide title screen

Key: `WideTitleScreen = 1`. In the launcher: Settings → Advanced… → Modern, "Wide title screen". On the iPad: the gear, Modern, "Wide title screen". Needs an `ExtendedAspectRatio` wider than 4:3 and `NewRenderer = 1`.

On a wide screen the original title screen has black sides: its picture is as wide as the SNES screen. With this key the picture goes on to both edges of the screen.

- **Left.** The mountain range goes on, with two more peaks and a cloud, and the lake shows them as a mirror.
- **Right.** The castle wall goes on toward you, with its top, its bricks and the stones at its foot.
- **Not stretched.** The middle of the picture is the original, pixel for pixel. The sides are new art in the picture's own colors.
- **The bars stay.** The black bars above and below the picture are as in the original, with the copyright line.
- The new art fades in and flashes with the picture.

The art is 96 pixels wide on each side. That fills a 16:9 screen (71 pixels a side) and an 18:9 screen. A wider screen keeps black past the art.

It works the same on the Mac, the iPad and the Apple TV. The Modern and the Classic widescreen styles turn it on.

## Secret detector gem

Key: `SecretDetector = 1`. In the launcher: Settings → Advanced… → Modern, "Secret detector gem".

Once Link has the Master Sword, a small gem shows left of the magic meter. A message says so, right after the Master Sword's own message. In a save that already has the sword, the message shows once, the first time you play it. The gem helps you find the secrets you have not found yet:

- Heart pieces.
- Chests you have not opened, big chests too.
- Hidden caves and holes: bombable walls, stairs under heavy rocks, holes and portals under rocks and bushes.
- Keys under pots.

How it works:

- Far from a secret, the gem is grey.
- Within about 20 tiles, it turns green and pulses. The closer you get, the greener it is and the faster it pulses.
- Within about 10 tiles, each pulse also makes a soft tick and, with Controller vibration on, rumbles the gamepad (if it can rumble).
- Outdoors it looks for secrets in the world you are in. In a dungeon it looks in the current room and the rooms on the same floor.
- A secret stops counting when you find it: when the chest is open, the heart piece taken, the wall bombed.

The game remembers holes and portals that you uncover in `saves/modern-slot1.dat` (or 2, 3) next to `saves/sram.dat`, because the original save has no place for them. The file is written when the game saves. Erasing or copying a save file on the file select screen does the same to it.

## Detailed maps

Key: `DetailedMap = 1`. In the launcher: Settings → Advanced… → Modern, "Detailed maps".

Press X outdoors to open the world map. When X holds an item, Select opens it, as with the old map. It replaces the game's mode 7 world map. In a dungeon, X opens the detailed dungeon map in place of the game's dungeon map (see "The dungeon map" below).

- It shows the real overworld, drawn from the game's own tiles, as the world is now: opened doors, drained water and cut bushes show as they are in your game.
- It is drawn at up to 4 times the SNES resolution, so it stays sharp on a big screen.
- The game stands still while the map is open.

Buttons:

- L and R zoom out and in: the whole world, then three closer steps. The first R zooms in on Link. The map keeps the zoom: it opens the next time as you left it, with Link in the middle. The dungeon map keeps its own zoom. Each device keeps its own (`saves/map-zoom.dat`, which iCloud does not sync).
- The D-pad scrolls. Hold it to scroll faster.
- Y goes back to Link.
- A puts a pin at the cross in the middle of the view and opens its note. On a pin, A opens its note. You can have 64 pins. A works only when zoomed in.
- Start opens the checklist (see below).
- Select shows the other world, once Link has reached the Dark World. When Select opens the map, X does this.
- B or the map button again closes the map.

Pin notes:

- A note has up to 23 letters, digits and marks. A keyboard shows at the bottom of the map, so the gamepad can write it.
- The D-pad moves on the keyboard. A types the key. Y switches between capital and small letters. B erases the last letter; with no letters, B closes the note.
- "Remove pin" takes the pin away. Start or "Done" closes the note.
- When zoomed in, each pin shows its note next to it.

What the map shows:

- **Where you have been.** Land you have not seen yet is dark and grey. It clears as you walk around with the map on.
- **Your trail.** Dots show where Link went lately, the newest brightest.
- **Your pins.** Red pins mark the places you chose.
- **Secrets found.** Outdoors, a heart piece, chest, hole or key icon marks each secret you found. A door icon with a number marks a cave or dungeon, with the secrets you found inside it.
- **Secrets left.** Each area has a small label at its top left corner, for example "4 left". It counts the secrets in that area and in the caves and dungeons that open from it. It does not say where they are.
- **Totals.** The top right corner shows each kind of secret found out of all, and your percent of all secrets.

With `MapAllSecrets = 1` ("Show all secrets on the map") the map also shows the secrets you have not found yet, in grey, and each door says how many of its secrets you found out of all. This is a spoiler for completionists.

The checklist (Start):

- **On the map.** Turn each kind of secret on or off: heart pieces, chests, hidden places and keys under pots. The counts on the map then leave out the kinds that are off. Turn the fog, the trail and the pins on or off. With `MapAllSecrets = 1`, "Show" chooses the secrets marked: all, only those left, or only those found. Left and right also change it.
- **Places.** The Light World, the Dark World and each dungeon, with the secrets found out of all. A world counts its land and its caves and houses. A check shows when a place is complete. A on a place shows it on the map: a world whole, a dungeon at its door. The Dark World and its dungeons show once Link has reached the Dark World.
- Up and down choose a row. A changes it. B or Start closes the checklist.

### Fast travel

Key: `FastTravel = 1`, with `DetailedMap = 1`. In the launcher: Settings → Advanced… → Modern, "Fast travel from the map".

Once the flute calls the bird, the Light World map shows the bird's eight drop points as blue numbered discs, as on the bird's own map: Death Mountain, the Potion Shop, Kakariko Village, Link's House, the Eastern Palace, the Desert, the Great Swamp and Lake Hylia. Zoomed in, each shows its name.

- Zoom in, move the cross onto a point and press A ("Fly here" shows at the bottom).
- The map closes and the flute plays. The bird comes, its map shows the point you chose for a moment, and the bird takes Link there.
- The points show only where the flute would call the bird: outdoors in the Light World, with Link on the ground. In the Dark World they need the bird there (next section).

The cross moves on toward the edge where the view stops at the edge of the world, so you can also put pins right at the edge.

### The bird in the Dark World

Key: `DarkWorldBird = 1`. In the launcher: Settings → Advanced… → Modern, "The bird in the Dark World". It works with or without fast travel.

In the original game the flute only plays its tune in the Dark World, and no bird comes. With this key the bird comes there too.

- Its map shows the Dark World. The bird flies to the same eight places of that world: Death Mountain, the Potion Shop, the Village of Outcasts, the Bomb Shop, the Palace of Darkness, Misery Mire, the Swamp Palace and the Ice Lake.
- A place opens when Link comes near it on foot, about one screen away or less. The bird's map shows only the numbers of the open places. Left and right step over the others.
- With no open place the flute only plays its tune, as in the original. So in a game saved before you turned the key on, walk to a place once.
- The trip stays in the Dark World. To change worlds, use the mirror or a portal as before.
- With `FastTravel = 1` the Dark World map shows the eight places: blue when open, grey with "go there first" when not. Put the cross on a blue one and press A.
- Some places have enemies near, for example the Swamp Palace door. Move as soon as the bird puts Link down.

The open places are saved with the save slot, in `saves/modern-slot<N>.dat`.

### The dungeon map

Press X in a dungeon to open it. It looks like the game's dungeon map, at up to 4 times the SNES resolution, and one floor fills the screen.

- Each room shows its real shape: walls, pits, water, stairs (striped) and doors (yellow).
- Each room also shows what is in it: blocks, statues, furniture and pillars as raised squares; pots as rings; torches with a flame; crystal pegs (raised when up, an outline when down); spike blocks; ice, shallow water, spike floors, ledges and conveyors (with arrows). Chests do not show until you find them.
- It shows what the game's map shows. Rooms and parts of rooms you have been in are bright blue. With the dungeon's map, the rest shows dim. Without it, the rest is not drawn.
- With the compass, a red skull marks the boss's room until you beat the boss.
- White brackets mark Link's room, and a green disc marks his place in it.
- The floor list is at the top left. The shown floor is gold. A green dot marks Link's floor and a skull the boss's floor. The number next to a floor says how many secrets are left on it; a check shows when none are left.
- The secrets you found show as icons in their rooms. With `MapAllSecrets = 1`, those not found yet show grey. The checklist's settings apply here too.
- The top right corner shows the dungeon's secrets of each kind, found out of all, and the percent.

Buttons: Up and Down change the floor. R zooms in and L zooms out, up to one room that fills the screen; the first R zooms in on Link when he is on the floor. Zoomed in, the d-pad scrolls and Select changes the floor (X when Select opens the map). Y goes to Link's floor (zoomed in: to Link). B or X closes the map. The game stands still while the map is open.

The fog, the trail, the pins with their notes and the checklist's settings are kept per save slot in `saves/modern-slot1.dat` (or 2, 3), written when the game saves. A save made before you turned the map on starts with all the land dark.

## Lock-on

Keys: `LockOn = 1`, and `LockOnToggle` for the targeting type. In the launcher: Settings → Advanced… → Modern, "Lock-on" and "Targeting type".

L locks on to an enemy, as in Ocarina of Time.

- **Hold** (the default): hold L. The lock lasts while L is down.
- **Toggle:** press L to lock on, and press L again to end the lock.

Both types work the same way while the lock is on:

- L takes the nearest enemy that Link faces. With none in front of him, it takes the nearest on any side.
- Gold corners pulse around the enemy, with an arrow above it.
- Link keeps facing the enemy while he moves. Walk sideways to circle it, or back to back away from it. The sword swings at it, and the shield points at it. With `Jump`, A with a direction hops to the side or back, and Link still faces the enemy.
- To change the enemy, end the lock, turn Link to the next enemy and press L again. The lock never goes to another enemy by itself.
- The lock takes only an enemy that is in the view and at most 12 tiles from Link. A tile is 16 pixels, the size of a bush.
- The lock ends when the enemy dies, leaves the view or is more than 15 tiles from Link. The game also ends it when it takes control (a door, a talk, a cut scene).
- The lock takes only enemies that the sword can hurt now. It leaves out arrows, spears, bombs, fireballs and every other shot, people, animals that only stand around, and traps such as laser eyes and spike blocks. A boss that can't be hurt for a moment (after a hit) keeps the lock.
- Link turns to the enemy only when he can turn: not while he charges a spin attack, uses an item or dashes.

With `LockOn = 1`, L belongs to the lock, as R belongs to the item bar. So L no longer uses an item (`ItemSwitchLR`), and in the item bar L no longer puts an item on L.

## Jump

Key: `Jump = 1`. In the launcher: Settings → Advanced… → Modern, "Jump".

Press A to hop, when nothing in front of Link takes A. A still talks, reads, lifts, pulls and opens as before; Link hops only where A would do nothing.

- The hop is short: about 13 pixels high, for 24 frames (0.4 seconds). Link keeps his speed and can steer with the d-pad in the air. He keeps facing the way he faced.
- Enemies on the ground pass under Link while he is high enough. He can still be hit as he leaves the ground and as he lands, and a hit in the air knocks him back as on the ground.
- The hop does not cross what stops a walk: walls, ledges, deep water and pits stop Link in the air as they do on foot. So the hop opens no way that the hookshot, the flippers or the boots should open.
- Link lands in grass, shallow water or deep water as he would walk into it: deep water makes him swim (with the flippers) and a pit makes him fall.
- With the Pegasus Boots, A hops at once too. To dash, keep A down through the hop: Link dashes when he lands. The dash starts as long after the press as in the original game (half a second); the hop takes the place of most of the wind-up. Let go of A in the air, and Link only hops.
- Where Link can't hop, A dashes as in the original game, with no hop. That is so while he holds the sword out for a spin attack.
- Link can't use an item in the air. With the jump attack on, B swings the sword (below).

### Jump attack

Key: `JumpAttack = 1`, with `Jump = 1`. In the launcher: Settings → Advanced… → Modern, "Jump attack".

Press A to hop, then B in the air: Link swings the sword and keeps moving.

- The swing's hits do double damage while Link is in the air. A hit after he lands does normal damage.
- The damage goes through the game's own damage code. An enemy that the sword can't hurt still can't be hurt, and special hits (a freeze, a change of form, a bounce off a shield) stay as they are.
- Hold B after the swing to charge a spin attack, as on the ground. The charge goes on after Link lands.

## The horse

Key: `Horse = 1`, with `ItemBar = 1` and the optimized renderer (`NewRenderer = 1`). In the launcher: Settings → Advanced… → Modern, "The horse Rhiannon".

Once Link has the Master Sword, he has a white horse, Rhiannon. She comes outdoors, in both worlds. In the Dark World she is black, with a silver mane and tail. Before the sword the item bar has no tile for her. She stays his when the sword goes to the smiths.

The first time Link is outdoors with the sword, she comes to him by herself. For a new sword that is in the Lost Woods, when he walks out of the grove. When she stands by him, a message says who she is and how to call her. It shows once per save.

- **Call her.** Hold R for the item bar. Outdoors its last tile is her head. Let go of R on it, or press Y: Link calls her. She comes in from the side of the view and follows him. She walks, trots or gallops, by how far she is.
- **Get on.** Stand so that she is in front of Link, and press A. With her behind him or beside him, A does what it always does: lift, talk, read, dash.
- **Ride.** Link rides at 2.5 pixels a frame; he walks at 1.5 and dashes at 4. B swings the sword, and the spin attack works. The Y item and the dash do not work in the saddle. A hit pushes Link and the horse back together.
- **Gallop.** Hold Y while you ride. She gallops at 4 pixels a frame, the speed of the dash, and dust comes up behind her. Her legs stretch out and gather under her, and her tail flies. A small bar under her shows her breath. A full bar lasts 6 seconds. When it is empty, its frame turns red and she goes at the ride's speed until a third of it is back. The bar fills in 4 seconds when she does not gallop.
- **Leap.** At a gallop she leaps a low, thin thing that stops her: a fence, a low wall, a bush, a sign, a rock. Ride straight at it with Y held; she leaps by herself. She leaps up to 32 pixels of bushes or rocks and up to 24 pixels of fence or wall, and she needs free ground behind it. A leap never opens a way that the game keeps shut: she leaps what Link can lift or cut now, and a fence or a wall only when he can also walk around it. So a dark rock stays shut without the Titan's Mitt, and she does not leap the fences of the maze race.
- **Charge.** At a gallop she runs down an enemy in her way. The hit does the damage of Link's sword, as the dash does. A soldier can parry it, as he parries a dash.
- **Get off.** Press A. She steps back and waits there. She waits until Link calls her again, from anywhere outdoors in that world.
- Link rides only where he can walk. Walls, ledges and water stop the horse as they stop him, so she opens no way that the game keeps shut.
- Link gets off by himself when he leaves the ground: at a door, a ledge that he jumps down, a hole, or deep water. She waits at the last place where she can stand.
- She does not go indoors or through the mirror. In the other world she waits where Link left her, and a call brings her over.
- When no ground of hers leads to Link (he swims, or he stands on a rock in the water), the call makes the sound of an item that does nothing.
- The item bar shows no tile for her before the Master Sword, indoors, while Link rides, or while he is a bunny.

Her place is saved with the save slot, in `saves/modern-slot<N>.dat`. A snapshot (Shift+F1 to Shift+F10) keeps it too.

Limits of this first version: she has no shadow. Link and enemies walk through her, and nothing hurts her. She does not leap across the edge of an area, or in a diagonal. The gallop has no sound of its own. The call uses the flute's sound.

## On-screen controls

For the iPhone, the iPhone Duo and the iPad. Settings → "On-Screen Controls".

You can play with no controller: a D-pad, A, B, X, Y, L, R, Start and Select show over the game. There are three choices:

- **Automatic.** The controls show while no controller is connected. This is the default on an iPhone.
- **On.** They always show.
- **Off.** They never show. This is the default on an iPad.

The D-pad follows your thumb, also when it slides off the edge. You can roll your thumb from one button to the next, and hold as many buttons as you have fingers.

To open Settings, touch the game beside the buttons. The gear shows at the top right for 4 seconds.

Each device keeps its own choice. The styles do not change it, and it is not in the settings file.

On an iPhone Duo the game fills the screen, closed and open. The HUD in the corners stays clear of the camera.

## Controller vibration

Key: `ControllerVibration = 1`. In the launcher: Settings → Advanced… → Modern, "Controller vibration".

The controller vibrates with what happens in the game. It needs a controller with vibration motors; on one without them, nothing changes. It works on the Mac, the iPad and the Apple TV. On the iPad and the Apple TV, Settings → Controller Buttons → Test Vibration plays a pulse.

- **A hit.** A strong pulse when Link loses health. More damage gives a stronger pulse.
- **The sword, the bow and the boomerang.** A short tick with each sword swing. A shorter one, like the twang of the string, with each arrow that leaves the bow, and when Link catches the boomerang.
- **A jump, and a hop off a ledge.** A tick a little heavier than the sword's when Link lands. A hop out of the water gives it too.
- **The spin attack.** A longer, soft pulse from the moment you let go of the button until the sword stops.
- **Heavy things.** A thud when a shutter door closes, at a hammer blow, and when a boulder lands near Link on Death Mountain: the nearer the boulder, the stronger.
- **Explosions.** A long, strong pulse for a bomb and any other explosion.
- **A shaking screen.** The controller vibrates for as long as the game shakes the screen: a dash into a wall or a tree, the Quake medallion, moving walls, and bosses that stamp.

The stronger pulse wins when two things happen at once. The vibration only reads the game, so the game plays the same with it on or off.

The secret detector gem's pulses near a secret need this key too. With it off, the gem still glows and ticks.

## Orchestral music

Key: `EnableMSU`. In the launcher: Settings → "Orchestral music". On the iPad and the Apple TV: Settings → "Orchestral Music".

Recorded tracks play in place of the game's own music. You need an MSU-1 music pack on your Mac; the game brings none.

1. Put the pack's files in the game folder on the Mac: `msu/alttp_msu-1.pcm`, and so on.
2. In the launcher, turn on "Orchestral music", then "Share with iPad and Apple TV". The tracks go to your own iCloud and use its storage. A pack can be over 400 MB.
3. On the iPad or the Apple TV, turn on "Orchestral Music". The tracks download while you play. A track that is not there yet plays as the game's own music.

## Character sprites

Key: `LinkGraphics`. In the launcher: Settings → "Link's look". On the iPad and the Apple TV: Settings → "Link's Look".

A `.zspr` file gives Link another look. You find many at snesrev.github.io/sprites-gfx; the game brings none.

1. In the launcher, choose "Add…" and the file.
2. Turn on "Sync sprites with iCloud". Your sprites then go to your iPad and Apple TV through your own iCloud. The switch is one for all devices.
3. On the iPad or the Apple TV, choose the sprite in "Link's Look". Each device keeps its own choice.

## Companion API

Key: `CompanionApi = 48151` (the port; `0` is off). In the launcher: Settings → Advanced… → Modern, "Companion API". While the game runs, "Open Live Page" there opens the live page.

The game serves a small web API, so that a companion app can follow the game: a live map on a second screen, a tracker, a stream overlay. It only reads the game: an app can't change anything.

- It serves only this computer, at `http://127.0.0.1:<port>/`. Other computers can't reach it.
- `GET /` is a small live page: Link's place on a grid of the world, and his hearts, rupees and progress.
- `GET /state` gives the state as JSON.
- `GET /events` gives the same JSON as a stream of server-sent events: one `data:` line each time the state changes. In a browser: `new EventSource('http://127.0.0.1:48151/events')`.
- Answers carry `Access-Control-Allow-Origin: *`, so a page from any origin can read them.

The JSON:

| Field | What it is |
| --- | --- |
| `api` | The version of this format: `1`. |
| `in_game` | `false` on the title, the file menus and the demo. |
| `module`, `submodule` | The game's mode (`7` dungeon, `9` overworld, `14` menus and maps). |
| `world` | `"light"` or `"dark"`. |
| `indoors` | `true` in dungeons, caves and houses. |
| `area` | The overworld area (Light World `0`–`63`, Dark World `64`–`127`), or `-1` indoors. |
| `room` | The room indoors, or `-1`. |
| `dungeon` | The dungeon's name, as the game counts it, or `null`. |
| `link` | `x`, `y` and `facing` (`up`, `down`, `left`, `right`). Outdoors, `x` and `y` are pixels of the world (`0`–`4095`; an area is 512 pixels). Indoors they are pixels of the room grid. |
| `health`, `health_max` | In eighths of a heart (8 is one heart). |
| `heart_pieces` | Pieces toward the next heart (`0`–`3`). |
| `magic`, `magic_cost` | Magic (`0`–`128`), and the cost: `0` full, `1` half, `2` quarter. |
| `rupees`, `bombs`, `arrows` | The counts. |
| `keys` | Small keys in this dungeon, or `-1` outside dungeons. |
| `items` | Each item as the game stores it: `0` is none. `bow`: 1–2 bow, 3–4 silver arrows. `boomerang`: 1 blue, 2 red. `mushroom`: 1 mushroom, 2 magic powder. `flute`: 1 shovel, 2 flute, 3 the flute calls the bird. `mirror`: 2 mirror. `bottles`: four of `none`, `empty`, `mushroom`, `red_potion`, `green_potion`, `blue_potion`, `fairy`, `bee`, `good_bee`. |
| `equipment` | `sword` (0–4), `shield` (0–3), `armor` (0–2), `gloves` (0–2), and `boots`, `flippers`, `moon_pearl` (true or false). |
| `progress` | `stage` (the game's story stage), `pendants` and `crystals` (counts), and `pendant_bits` and `crystal_bits`. |
| `dungeons` | For each dungeon: `name`, and `map`, `compass` and `big_key` (true or false). |
| `secrets` | `found` and `total`, as in the detailed map. |

The state comes from between two frames, so it is whole. A stream that can't keep up is closed; the browser's `EventSource` opens it again by itself. The API is not on Windows yet.
