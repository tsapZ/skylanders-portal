# Artwork

## The menus' frame, by morpheus284

`menu_frame.png` is the stone frame of the in-game menus (the portal menu, F4 and the other panels). It is cut from
`card_base.png`, original artwork by [morpheus284](https://github.com/morpheus284) made for Core of Light's start
screen ([Core of Light #78](https://github.com/tsapZ/SkylandersCoreOfLight/issues/78)) and licensed under
[Creative Commons Attribution 4.0 International (CC BY 4.0)](https://creativecommons.org/licenses/by/4.0/).

Changed for the menus: only the card's rim and its shadow are kept (the inside made transparent), and its bottom edge
is the top edge mirrored (the card's bottom carries an emblem). It is built into the games (CMakeLists.txt makes the
bytes `portal_menu.cpp` includes) and drawn as a 9-slice around each panel (`menu_draw.cpp`, DrawPanel).

`menu_bar.png` is his `option_bar.png` from the launcher, unchanged: the bar at the bottom of the portal menu that
holds the buttons (`portal_look.cpp`, DrawMenuBar).

## The menus' symbols

`menu_symbols.png` holds six symbols made for these menus with an image generator (ChatGPT, 2026-12-22) and cut out by
hand: a magic item, a level, a trap, a vehicle, a sidekick, a random Soul Gem. White with an alpha channel, 128 pixels
each in the upper row and 48 in the lower one (`portal_menu.cpp`, DrawSymbol). Nothing in them comes from a game.

## The Light Shards

`light_shards.png` is the symbol of a run's Light Shards, the currency of the run's shop: three crystals, 128x128 with an
alpha channel. Made for these menus with an image generator (ChatGPT, 2026-12-26) (`portal_menu.cpp`, DrawShards). Nothing
in it comes from a game.

## The settings' example picture

`setting_resolution.png` shows what the steps of *Resolution* do (F4 > Graphics): a corner of morpheus284's
background from Core of Light (`assets/ui/morpheus284/background.jpg` there, CC BY 4.0) at 1x to 4x, two by two. It is
not a picture of a game.

## The PlayStation button prompts, by Laytonator2

`prompts_playstation/` holds the PlayStation buttons the games' prompts show with the PlayStation setting (cross,
circle, square, triangle, Start, Select, L1/R1, L2/R2 and the stick presses L/R). Original artwork by
[Laytonator2](https://github.com/Laytonator2), drawn in the PS3's style for these ports
([Core of Light #112](https://github.com/tsapZ/SkylandersCoreOfLight/issues/112)) and licensed under
[Creative Commons Attribution 4.0 International (CC BY 4.0)](https://creativecommons.org/licenses/by/4.0/).

Changed: each picture cropped to what it shows and scaled from 2048 to 256 pixels on its longer side. They are built
into the games the same way (`prompt_art_png.inc`, included by `button_prompts.cpp`) and drawn in place of the icons
`prompt_icons.cpp` draws; the d-pad is still one of those.
