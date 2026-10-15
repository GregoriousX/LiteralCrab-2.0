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

Choose a character through the usual virtual portal. Visitors use their Toy Box form, with the supporting tools, projectile definitions and effects loaded for the destination playset. Characters native to that playset retain their normal form.

Character swapping, movement, camera control, Perry's returning hat, Buzz's ball and visitor visual effects have been checked in gameplay. The unwanted blue team-color overlay in story playsets is corrected.

This feature does not unlock catalogue items or grant upgrades. Required abilities, character-specific mission checks, vehicle restrictions and other native gameplay rules still apply. Seeing a character in the list does not guarantee that every mission can be completed with it.

## Current limitations

- **Civilian hit reactions remain under investigation.** Foreign characters can produce attack contacts, but some bystanders do not react as they do to native Avengers. This is not marked fixed.
- Not every character, special ability, vehicle interaction or mission has been tested across all three story playsets.
- Imported Toy Boxes can have their own character and gameplay requirements.
- This does not add multiplayer or restore Disney's online services.

If you report a problem, include the playset, character, action and whether the same action works with a native character. Keep `LiteralCrab.log` before the next launch replaces it. Bounded combat diagnostics are recorded automatically while this feature is active.

## Disable it

Set `CharactersInAnyPlayset=0` and restart. The native character-selection rules return. The feature does not rewrite the executable, original archives or character ownership data.

[Back to README](../README.md)
