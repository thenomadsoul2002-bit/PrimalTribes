# PrimalTribes

**A realistic Stone Age survival city-builder built in Unreal Engine 5.9 with C++.**

Created by **Gideon Joubert** together with **Grok Bot** and **Grok Build**.

PrimalTribes puts you in charge of a prehistoric clan in a living river valley. You lead one of four playable human species (Neanderthal, Sapiens, Denisovan and Floresiensis), each rendered with Unreal MetaHumans. You gather, build, hunt, farm, trade and survive through the seasons while every villager lives out their own life, family and relationships.

> **Status:** Early-access quality work in progress. The development log is in [`GAME_STATUS.md`](GAME_STATUS.md).

---

## Core gameplay systems

- **MetaHuman villagers.** Each person is an individual MetaHuman with their own face, body, hair groom, beard and tribe outfit that changes with the climate. They show live facial emotions and talking (`PTFaceAnim.cpp`), personality traits, moods and friendships.
- **Generational family trees and a universal click inspector.** Villagers are born, grow up, pair, have children and age. The inspector sidebar has a Family Tree tab showing parents, partner, siblings and children with live 3D portraits. You can click almost anything in the world to inspect it: villagers, dogs, wildlife, buildings, trees, rocks, berry bushes, water, stockpiles, river rafts, caravans and meteor craters (`PTInspect.cpp`).
- **Piece-by-piece building.** Construction sites are assembled from real meshes one piece at a time as builders deliver materials. The build catalogue covers huts, longhouses, storage, drying racks, hearths, kennels, fishing camps and more. Buildings wear down, need repairs and can be demolished for a partial refund.
- **Timber palisades and raids.** Sharpened palisade walls defend the camp. Rival warbands raid, and adult chieftains can settle disputes with duels.
- **Neolithic farming and crafts.** Grain plots change with the seasons, livestock pens hold animals, and a pottery kiln supports crafting. Food is stored by type and spoils with the temperature, so villagers smoke and dry it for winter.
- **Festivals, faith and culture.** Solstice, harvest and eclipse festivals, ochre rock art, ancestral boons, five Spirit Paths with unlockable doctrines, and a darker faith path for adult-only rites.
- **Rivers, fishing and megafauna.** Procedural rivers run through the valley, with fishing camps and lashed-log river rafts. Mammoth and aurochs herds migrate with the seasons. The wildlife also includes aurochs, horses, cave lions, leopards, bears, wolves, boars, deer and Nile crocodiles.
- **Four seasons with rain, snow and wetness.** Spring, summer, autumn and winter change the lighting, vegetation and temperature. Rain and snow fall, snow settles on buildings, villagers get wet in the rain, and water drips from eaves, trees and ledges.
- **Disasters and events.** Wildfires, earthquakes, meteor impacts with harvestable star-metal, wandering merchant caravans, sickness and healing, and nomadic camp-packing and migration.
- **Society and progression.** Jobs and work quotas, skills, chiefs, a research tree across eras, morale, a chronicle of births and deaths, clan bonds, domesticated dogs with three roles, diplomacy and trade, and adult-only captives.
- **RTS controls and camera.** Select villagers and squads, give move and context orders, and use a free camera that zooms from a high strategic view down to standing among the people. There is also photo mode and a follow-a-life camera.
- **Original procedural audio.** 14 original sound effects and music tracks (`SW_PT_*`) were synthesised for the game: campfire, rain, wind and thunder ambience, dog barks, chopping, building and demolishing, combat hits, ritual drums, UI clicks and toasts, a dark chant and sacrifice drums. They play spatially in the world.
- **Intro trailer and credits.** A skippable Stone Age startup trailer plays on launch (`PrimalTribes_Intro`). The scrolling credits screen lists the asset attributions from [`ASSET_LICENSES.csv`](ASSET_LICENSES.csv).
- **UI.** A custom Canvas HUD with an obsidian-slate and ochre-gold style, a collapsible people roster, a minimap, build bar, research, jobs, faith, tribes, captives and clan panels, and a main menu with save/load and options. The layout is scaled for 1920x1080, 2560x1440 and 3440x1440.

## C++ codebase overview

The game is one runtime module, `Source/PrimalTribes/`. The UI is a custom Canvas HUD, not UMG.

| File | Responsibility |
| --- | --- |
| `PTEcosystemSubsystem.h/.cpp` | Central world simulation: agents, villagers, wildlife, camps, buildings, disasters, caravans, festivals and migration |
| `PTHUD.h/.cpp` | Canvas HUD and all UI panels, inspectors, menus and overlays |
| `PTAdvancedSystems.cpp` | Captives and thralls, religion and faith, skills, tool tiers, diplomacy |
| `PTCulture.cpp` | Building placement, healers and medicine, religion and culture, dogs, sound, palisades, farming, festivals |
| `PTPerson.h/.cpp` | MetaHuman villagers: bodies, faces, hair grooms, outfits, skin blending |
| `PTPersonAnim.h/.cpp`, `PTFaceAnim.h/.cpp` | Villager animation, locomotion blending, proportions, facial emotions and talking |
| `PTFamily.cpp` | Family life, births, ageing, gatherings and social activities |
| `PTSociety.cpp` | Jobs and skills, chiefs, research and eras, needs and morale, chronicle |
| `PTOrders.cpp` | RTS selection and orders, hauling, stores, spoilage and preservation |
| `PTBuildings.cpp`, `PTInteriorData.inl` | Composite piece-by-piece buildings and hut interiors |
| `PTInspect.cpp` | Universal click-to-inspect for world objects |
| `PTIntroCredits.cpp`, `PTFrontEnd.cpp` | Intro sequence, credits, main menu, options, save/load |
| `PTPlayerController.h/.cpp`, `PTRTSCameraPawn.h/.cpp` | Mouse-driven city-builder controls and free camera |
| `PTCreature.h/.cpp`, `PTCroc.cpp`, `PTSpeciesData.h/.cpp` | Animal behaviour, predator attacks, crocodile ambushes, species data |
| `PTForest.cpp`, `PTMapFix.cpp`, `PTCollision.cpp` | Choppable forest, floating-foliage map fixes, obstacle avoidance and crowd separation |
| `PTWeatherSubsystem.h/.cpp`, `PTTimeSubsystem.h/.cpp` | Rain, snow, drips, wetness, floods, day/night cycle, seasons and lighting |
| `PTSettlementResourceSubsystem.h/.cpp` | Per-tribe stockpiles |
| `PTTribeDataAsset.h/.cpp`, `PTTypes.h`, `PTVillagerCharacter.h/.cpp` | Tribe definitions, shared types and villager needs |
| `PTGameMode.h/.cpp`, `PrimalTribes.h/.cpp` | Game mode and module startup |

Build targets are in `Source/PrimalTribes.Target.cs` and `Source/PrimalTribesEditor.Target.cs`. Project settings are in `Config/` and `PrimalTribes.uproject`.

## Repository contents

This repository holds the **code, configuration and documentation only**:

```
Config/                  Unreal project configuration
Source/                  C++ module, targets and Build.cs
PrimalTribes.uproject    Project descriptor (Unreal Engine 5.9)
GAME_STATUS.md           Development log and build status
ASSET_LICENSES.csv       Asset licence and attribution register
.gitignore
```

The large Unreal binary assets are **not** in git. They are excluded by `.gitignore` and kept in the local Unreal project. That includes `Content/` (MetaHumans, 3D meshes, textures, materials, audio), the intro trailer `.mp4`, and build output (`Binaries/`, `Intermediate/`, `Saved/`). Because of this, cloning the repository alone is not enough to build or run the game.

## Licences and asset compliance

Every third-party and original asset is tracked in [`ASSET_LICENSES.csv`](ASSET_LICENSES.csv), with its author, source, licence and required credit line.

- Only commercial-use-friendly assets are used: CC0, CC BY 4.0, the SIL Open Font License, Fab / Unreal Engine marketplace licences, the MetaHuman licence, and original project work.
- **No NonCommercial (NC), ShareAlike (SA) or GPL assets** are used.
- CC BY 4.0 assets, such as the woolly mammoth models by Vinish Kapoor (Vinish.Dev), are credited in the in-game credits screen.

The game source code is © Gideon Joubert. All rights reserved. No open-source licence is granted for the code unless one is added to this repository.

## Credits

- **Game design, direction and production:** Gideon Joubert
- **Development:** built with Grok Bot and Grok Build
- **Asset authors:** see `ASSET_LICENSES.csv`
