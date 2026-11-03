# Characters in any playset

This optional feature lets characters enter story playsets outside their original world. Inside a playset, **My Collection** in the virtual portal offers the catalogue's All Characters list instead of restricting it to that playset's cast.

## Enable it

Edit `LiteralCrab.ini` while the game is closed:

```ini
[Mods]
Enabled=1

[Gameplay]
CharactersInAnyPlayset=1
```

The feature is **off by default** and requires the mod loader. Restart after changing it.

## What to expect

Choose a character through the usual virtual portal. Visitors use their Toy Box form, with the supporting tools, projectile definitions and effects loaded for the destination playset. Characters native to that playset retain their normal form. From version 0.9.14 this also applies to the playable cars (Lightning McQueen, Crystal McQueen, Mater, Holley and Francesco). Earlier versions loaded their Cars playset form in story playsets, where Francesco could lose control and switching to Holley could crash the game. This correction has been confirmed in gameplay in Avengers, including Crystal Agent P after car changes. From version 0.9.17 story playsets also keep the Toy Box engine and car-body sound banks loaded, so these cars have their own engine and impact sounds there.

From version 0.9.15, visiting characters on foot can also use the story playsets' vehicle summon pads, such as the S.H.I.E.L.D. pad in Avengers. They receive the same vehicle-summon definition as the native Marvel characters; which vehicles are offered and whether they are unlocked is still decided by the game.

Character swapping, movement, camera control, Perry's returning hat, Buzz's ball and visitor visual effects have been checked in gameplay. The unwanted blue team-color overlay in story playsets is corrected.

Version 0.9.10 supplies the missing appearance definitions for all eight Crystal variants when this feature is enabled and keeps them available across world changes. Crystal McQueen's appearance has been confirmed in gameplay. Crystal and Glow characters, including Crystal Agent P, Jack Sparrow, Sulley and Mr. Incredible, have since spawned in Avengers without crashes. The earlier Crystal Agent P crashes followed a car change in the same session and have not recurred since the car correction in 0.9.14.

This feature does not unlock catalogue items or grant upgrades. Required abilities, character-specific mission checks, vehicle restrictions and other native gameplay rules still apply. Seeing a character in the list does not guarantee that every mission can be completed with it.

## Current limitations

- **Civilian hit reactions remain under investigation.** Foreign characters can produce attack contacts, but some bystanders do not react as they do to native Avengers. This is not marked fixed.
- Not every character, special ability, vehicle interaction or mission has been tested across all three story playsets.
- Imported Toy Boxes can have their own character and gameplay requirements.
- This does not add multiplayer or restore Disney's online services.

If you report a problem, include the playset, character, action and whether the same action works with a native character. Keep `LiteralCrab.log` before the next launch replaces it. For a detailed report, set `[Gameplay] TraceCharacterFreedom=1`: the log then records each character change, combat contacts and passive exception details after a swap. The default `0` installs no diagnostic hooks or exception handlers.

## Disable it

Set `CharactersInAnyPlayset=0` and restart. The native character-selection rules return. The feature does not rewrite the executable, original archives or character ownership data.

[Back to README](../README.md)
