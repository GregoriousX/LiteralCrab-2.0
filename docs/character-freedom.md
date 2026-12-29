# Characters in any playset

This optional feature lets characters enter story playsets and Toy Box Games outside their original world. Inside a playset, **My Collection** in the virtual portal offers the catalogue's All Characters list instead of restricting it to that playset's cast; inside Disney and Marvel Toy Box Games (Brave Forest Siege, Stitch's Tropical Rescue, Assault on Asgard, Escape from the Kyln), all character categories, playable cars and custom figures are selectable while Power Disc SKU checks remain.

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

Open the virtual portal and select **My Collection → All Characters**. Visitors use their Toy Box form and bring their tools, projectiles and effects. Local characters keep their story form. Visitors on foot can use vehicle summon pads. The game decides which vehicles are available.

| Scenario | Evidence | Limits |
| --- | --- | --- |
| Avengers | Character swaps, controls, several Crystal and Glow variants and playable cars have worked in gameplay. | Some civilians still ignore visitor attacks. |
| Spider-Man and Guardians | Tests cover story data and visitor dependencies. | Individual missions, vehicles and abilities still need gameplay checks. |
| Toy Box Games (Brave, Stitch, Asgard, Kyln) | Native SKU admission, playable cars (`AllowCars`) and shared visitor sound groups are opened; Power Disc SKU checks stay intact. | Verify all categories, cars and custom characters in gameplay. |
| Toy Box with visitors enabled | The loader skips incomplete story records for Loki and Green Goblin so their skill trees stay intact. | Verify names, purchased skills, staff, grenades and attacks in the game. |
| Custom figures | The loader prepares [playset rows](custom-characters-reference.md#play-sets). | Try the figure in a Toy Box first. Story missions remain unverified. |

This switch grants no ownership or upgrades. Missions can still require a particular ability, vehicle or character. The optional [skill key](configuration.md#gameplay) changes saved progress separately.

## Current limitations

- **Civilian hit reactions remain under investigation.** Foreign characters can produce attack contacts, but some bystanders do not react as they do to native Avengers. This is not marked fixed.
- Not every character, special ability, vehicle interaction or mission has been tested across all three story playsets.
- Imported Toy Boxes can have their own character and gameplay requirements.
- This does not add multiplayer or restore Disney's online services.

If you report a problem, include the playset, character, action and whether the same action works with a native character. Keep `LiteralCrab.log` before the next launch replaces it. For a detailed report, set `[Gameplay] TraceCharacterFreedom=1`: the log then records each character change, combat contacts and passive exception details after a swap. The default `0` installs no diagnostic hooks or exception handlers.

## Disable it

Set `CharactersInAnyPlayset=0` and restart. The native character-selection rules return. The feature does not rewrite the executable, original archives or character ownership data.

## Polski

Włącz `[Mods] Enabled=1` i `[Gameplay] CharactersInAnyPlayset=1`. Po restarcie otwórz portal i wybierz **Moja kolekcja → Wszystkie postacie**. Opcja otwiera także wszystkie kategorie postaci, grywalne samochody oraz własne figurki w Toy Box Games (Brave Forest Siege, Stitch's Tropical Rescue, Assault on Asgard, Escape from the Kyln), z zachowaniem sprawdzania SKU dla Power Disców. Goście korzystają z wersji z Toy Box, a miejscowe postacie zachowują wersje fabularne. Gra nadal sprawdza wymagania misji i dostęp do pojazdów. Opcja nie odblokowuje umiejętności.

W Avengers sprawdzono zmianę postaci, sterowanie, samochody oraz wybrane warianty Crystal i Glow. Część cywilów nie reaguje na ataki. Dane Spider-Mana i Strażników sprawdzono automatycznie. W Toy Boksie warto jeszcze potwierdzić drzewka, nazwy, broń i ataki Lokiego oraz Zielonego Goblina. Własne figurki wypróbuj najpierw w Toy Boksie.

Przy problemach podaj świat, postać, akcję i wynik porównania z miejscową postacią. [Instrukcja diagnostyki](troubleshooting.md#polski). Ustaw `CharactersInAnyPlayset=0` i zrestartuj grę, aby przywrócić zwykłe zasady.

[Back to README](../README.md)
