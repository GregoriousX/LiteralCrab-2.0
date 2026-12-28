# Toy Box limit scaling

## English

Start with a copy of a world. If a threshold is 100, `LimitScale=1.5` raises it to 150 and `2` raises it to 200. This does not predict how many toys will fit. In a 32-bit process, large worlds can exhaust address space before the meter fills. Test saving and reloading the copy before using the setting on an important world. For importing packages use [Toy Box Share](toyboxes.md).

Version 0.7.0 adds an optional multiplier for the Toy Box meter's seven thresholds: system RAM, GPU skin memory, GPU RAM, animation headers, graphics primitives, performance time and network traffic. The shipped PC file `toyboxstats_limits.lua` defines these in the `ToyBoxLimits` table.

```ini
[ToyBox]
LimitScale=2
```

The default is `1`, which installs no built-in limit patch. Values from 1 through 4 are accepted, including fractions such as `1.5`; other values fall back to 1. Restart after changing the option. `[Mods] Enabled=0` disables folder mods but does not disable an explicitly configured limit multiplier.

The patch runs after the game chunk and third-party patches, in the chunk's own Lua environment. It scales existing thresholds, rounds down to whole units and leaves per-toy costs and unknown fields intact. It validates every field before writing any; missing, invalid or overflowing fields leave the whole table unchanged and log `REFUSED`. A successful application logs `limit thresholds scaled by ...` under `LiteralCrab/ToyBoxLimits`. A startup request alone does not prove application.

This changes placement/meter thresholds, not physical memory capacity, native allocation limits, editor dimensions or every hard object cap. Larger worlds may consume more memory and lower FPS. It does not edit game archives or player save files. Returning to 1 restores native thresholds at the next start; it does not remove toys already saved in a world.

Validation covers the loader with named and unnamed chunks, data-only Lua states, default and fractional multipliers, unchanged return values, third-party patch ordering and complete refusal on malformed/overflowing tables. The local validation also scales all seven fields of the table read from the installed PC archive. That fixture stays in the ignored build directory and is not distributed. **In-game placement and save/reload behavior still require player verification.** No gameplay test was launched automatically.

## Polski

Zacznij od kopii świata. Dla progu 100 ustawienie `LimitScale=1.5` daje 150, a `2` daje 200. Liczba zabawek zależy od ich kosztu. W grze 32-bitowej przestrzeń adresowa może się skończyć przed zapełnieniem wskaźnika. Sprawdź zapis i wczytanie kopii. Do importu paczek służy [Toy Box Share](toyboxes.md#polski).

Wersja 0.7.0 dodaje mnożnik siedmiu progów wskaźnika Toy Boxa: RAM systemowego, pamięci skórek GPU, RAM GPU, nagłówków animacji, prymitywów grafiki, czasu wykonania i ruchu sieciowego. Dane pochodzą z tabeli `ToyBoxLimits` w pliku PC `toyboxstats_limits.lua`.

Domyślne `LimitScale=1` nie dodaje łatki limitów. Zakres 1–4 dopuszcza ułamki, np. `1.5`; błędne wartości zachowują 1. Powyższy przykład podwaja progi. Opcja wymaga restartu i działa niezależnie od włączenia modów folderowych przez `[Mods] Enabled`.

Łatka wykonuje się po oryginalnym skrypcie i łatkach modów. Zachowuje koszty poszczególnych zabawek oraz obce pola. Zanim zapisze cokolwiek, sprawdza wszystkie siedem wartości. Błędne, brakujące lub przepełniające się dane powodują odmowę całej zmiany z wpisem `REFUSED`. Potwierdzenie zastosowania w logu zawiera `LiteralCrab/ToyBoxLimits: limit thresholds scaled by ...`; samo zgłoszenie opcji przy starcie nie jest potwierdzeniem.

Mnożnik podnosi progi wskaźnika, a nie fizyczną pojemność pamięci, limity alokatora, wymiary edytora ani wszystkie sztywne ograniczenia liczby obiektów. Większe światy mogą zużywać więcej pamięci i obniżać FPS. Archiwa i zapisy gracza nie są edytowane przez wtyczkę. Powrót do 1 przywraca progi po restarcie, ale nie usuwa już zapisanych zabawek.

Testy obejmują loader, stan Lua bez bibliotek, nazwy i dopasowanie treści, mnożniki ułamkowe, wyniki oryginalnego skryptu, kolejność łatek oraz odmowę całej zmiany przy wadliwych danych. Lokalny test obejmuje też rzeczywistą tabelę z archiwum PC. **Stawianie obiektów oraz zapis i ponowne wczytanie większego świata wymagają jeszcze weryfikacji w grze.** Gry nie uruchamiano automatycznie.
