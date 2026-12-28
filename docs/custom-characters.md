# Make your own character

[English](#english) | [Polski](#polski)

## English

This guide takes you from an empty folder to a playable character in My Collection, one step at a time. You can stop after any step and play. Every setting is explained in the [reference](custom-characters-reference.md).

> **Before you start:** back up your save folder. Custom figures use numbers the save file has not seen before. The first custom character works in the game, but many details are untested, including textures and models of your own.

### What do you want to make?

| Goal | What you need | Go to |
| --- | --- | --- |
| Play a character the game hides, such as a mission giver | A text editor | [Steps 1 to 3](#step-1-copy-the-template) |
| Give it other tools, skills or more health | A text editor | [Step 4](#step-4-tools-skills-and-stats) |
| Use your own menu picture | A PNG picture | [Step 5](#step-5-your-own-picture) |
| Repaint a character | An image editor that saves DDS | [Step 6](#step-6-your-own-textures) |
| Use your own 3D model | A model already in the game's formats | [Step 7](#step-7-your-own-model) |
| Use your own sounds | FMOD sound banks | [Step 8](#step-8-your-own-sounds) |

DDS is a common format for game textures. Paint.NET opens and saves it, and GIMP can too.

### How a mod folder looks

Only `mod.ini` is required. Add the rest when you need it.

```text
mods/
  my-character/
    mod.ini             settings, always needed
    face.png            menu picture, step 5
    tools.lua           your own tools, see the reference
    files/              files of this character only, steps 6 and 7
      textures/
      characters/
    assets/sound/       your own sound banks, step 8
    exported/           originals written by ExportAssets; delete before sharing
```

`files` belongs to your character and changes nothing else in the game. A folder named `assets` replaces game files for everyone, so do not put textures or models there.

### Step 1: Copy the template

Copy [`examples/mods/my-character`](../examples/mods/my-character/mod.ini) into the `mods` folder beside `LiteralCrab.asi`. Rename the folder as you like. Open its `mod.ini` and set:

```ini
Enabled=1
```

Give the character a name of its own:

```ini
[Character]
Name=MyCharacter
DisplayName=My Character
```

`Name` is internal: letters, digits and `_`. Choose it once, because the game saves progress under a number made from it. `DisplayName` is what players see and can be changed at any time.

### Step 2: Choose where it comes from

```ini
Source=avg_sifmg
```

`Source` gives your character its body and voice. Pick one from the [list of source characters](character-sources.md).

A source that was never playable has no moves of its own. It borrows them from a playable figure, the template. LiteralCrab picks the closest one. You can choose another:

```ini
Template=AVG_BlackWidow
```

Choose a template of similar height and build. A small character with a big hero's moves looks wrong.

**Car example.** Use this complete `mod.ini` in a separate folder. Skip the tool settings in step 4. The loader prepares Finn, but driving, weapons, breaking apart and switching back to a two-legged figure still need gameplay tests.

```ini
[Mod]
Name=Garage
Enabled=1

[Character]
Name=GarageFinn
DisplayName=Finn McMissile
Source=av_cars_finn
Template=AV_Holly
Icon=ui/icons/hud_playericons_finn
```

### Step 3: Start the game and check the log

Start the game and open My Collection. Your character is at the end of the list. Choose it in a Toy Box first.

If it is missing, open `LiteralCrab.log` beside the ASI and search for the name of your character.

- `ready` means that everything was prepared.
- `REJECTED` is followed by the reason, usually with the setting to change.

The reference explains the [common messages](custom-characters-reference.md#log-messages). Restart the game after every change to the mod.

### Step 4: Tools, skills and stats

Borrow the whole kit of another figure, including its skill tree:

```ini
[Character.Gameplay]
InventorySource=SPD_NickFury
```

Or change only the tool it starts with:

```ini
[Character.Gameplay]
Item=ITEM_BLASTER
```

Set starting values:

```ini
[Character.Stats]
health=250
runspeed=7.5
```

Shipped figures have 100 to 250 health and run at 6.5 to 8. For tools and skills of your own, see [ToolData](custom-characters-reference.md#tooldata) and [SkillData](custom-characters-reference.md#skilldata).

### Step 5: Your own picture

Put a PNG file beside `mod.ini` and name it:

```ini
Icon=face.png
```

- 512x512 with a transparent background works best.
- The file name is up to you. It does not have to look like the game's names.
- DDS files (DXT1, DXT3, DXT5 or uncompressed 32-bit) work too.
- Do not rename one of the game's `.mtb` files to make a new picture. It keeps pointing to the old one.

LiteralCrab makes the portal, revive screen, HUD and skill tree pictures from it.

### Step 6: Your own textures

**1. Get the originals.** Add this line below `Source` and start the game once:

```ini
ExportAssets=1
```

The mod folder now has a folder named `exported`. Set the line back to `0`. If you want a fresh export later, delete the folder first.

**2. Find the right texture.** Open the files in `exported/textures`. Their names are numbers, so look at the pictures:

| It looks like | It is | Edit it? |
| --- | --- | --- |
| Normal colors, usually DXT1 | The paint of the character | Yes |
| Orange or pink all over, usually DXT5 | A normal map: bumps and folds | Only if you know how |
| 1x1 pixel or a small gradient | A helper of the shader | No |

`exported/READ ME.txt` lists the size and format of each one.

**3. Copy and edit it.** Make the folder `files/textures` in your mod and copy the texture there. You may add a label after the 16 digits, so you can tell the files apart:

```text
files/textures/cee9ce46486c6ec5_body.dds
```

Keep the digits. They tell the game which texture you replace. Save the file as DDS **in the same size and format, with mipmaps**.

**4. Turn it on:**

```ini
AssetDirectory=files
```

You can leave this line out: a folder named `files` or `character-assets` is found on its own. Copy only the textures you changed. Everything else keeps coming from the game, and the original character keeps its own look. When the character breaks into pieces, the pieces still show the original paint.

### Step 7: Your own model

LiteralCrab cannot import FBX, OBJ, glTF or Blender files. A model must already be in the formats of the PC game, and this project has no converter. If you have such files:

- **To change the source's model,** replace files from `exported/characters` and put them under the same path in `files`, for example `files/characters/ts_zurg/ts_zurg.oct`. The mesh (`.oct`), its buffers (`.vbuf`, `.ibuf`) and its materials (`.mtb`) belong together.
- **For a character that is not in the game,** follow [Characters that are not in the game](custom-characters-reference.md#characters-that-are-not-in-the-game). You write a short DNA file and supply the model under a new name.

The skeleton decides whether it works. The model needs the player's joints with [exactly these names](custom-characters-reference.md#required-skeleton), and proportions close to the template's.

### Step 8: Your own sounds

A character uses one sound bank, an FMOD pair of `.fev` and `.fsb`. Put your files into `assets/sound` of the mod and name the bank without its extension:

```ini
[Character.Gameplay]
Audio=my_bank
```

Use a new file name, because a file of the same name replaces the game's for everyone. The tools of your character ask for events by name, so your bank needs events of the same names. New sound banks have not been tested in the game. To use an existing bank, just name it, for example `Audio=SPD_NickFury`.

### Look inside the game's data

`ExportAssets=1` also writes three readable files to `exported/data`:

- `tools.lua`: all tools your character can use, with their settings
- `skills.lua`: its skill tree
- `dna.lua`: the other properties of the source

They show the exact names to use in your own data files. The game does not read them from there.

### Update an existing character

Keep `Name` and `SkuId` stable and change `DisplayName` for a new label. Preserve skill `BIT` assignments. Keep a backup of the mod and saves. Test loading existing progress, then restart and check it again. Removing a figure from a save that used it remains unverified.

### Share your mod

1. Delete the `exported` folder.
2. Set `ExportAssets=0`.
3. Pack the mod folder into a ZIP. Players unpack it into `mods`.

Share only what you made. Do not include files or textures of the game.

### If something is wrong

| Problem | Try this |
| --- | --- |
| The character is not in the list | Search `LiteralCrab.log` for `REJECTED`. Check `Enabled=1` in `mod.ini` and `[Mods] Enabled=1` in `LiteralCrab.ini`. |
| My picture is rejected | The log says `Icon not found`: check the file name and that it lies beside `mod.ini`. PNG pictures need LiteralCrab 0.9.41 or newer. |
| My texture does not show | Check the 16 hex digits and mipmaps. With no `AssetDirectory` the loader tries `character-assets` before `files`. Use `AssetDirectory=files` to force the latter. |
| Limbs look stretched or feet slide | Choose another `Template`. |
| Letters such as é or ż look wrong | Save `mod.ini` as UTF-16 LE. Windows does not read UTF-8 in INI files. |
| The character is missing in a story play set | Set `[Gameplay] CharactersInAnyPlayset=1` in `LiteralCrab.ini`. |

## Polski

Ten przewodnik prowadzi krok po kroku od pustego folderu do grywalnej postaci w kolekcji. Po każdym kroku można przerwać i grać. Wszystkie ustawienia opisuje [dokumentacja szczegółowa](custom-characters-reference.md#polski).

> **Zanim zaczniesz:** zrób kopię folderu z zapisami. Pierwsza własna postać działa w grze, ale wielu rzeczy nie sprawdzono, w tym własnych tekstur i modeli.

### Co chcesz zrobić?

| Cel | Co jest potrzebne | Krok |
| --- | --- | --- |
| Zagrać postacią, którą gra ukrywa | Edytor tekstu | 1–3 |
| Dać jej inne narzędzia, umiejętności lub więcej zdrowia | Edytor tekstu | 4 |
| Własny obrazek w menu | Obrazek PNG | 5 |
| Przemalować postać | Program graficzny z zapisem DDS | 6 |
| Własny model 3D | Model gotowy w formatach gry | 7 |
| Własne dźwięki | Banki dźwięków FMOD | 8 |

DDS otwiera i zapisuje na przykład Paint.NET. GIMP też to potrafi.

### Krok 1: Skopiuj szablon

Skopiuj [`examples/mods/my-character`](../examples/mods/my-character/mod.ini) do folderu `mods` obok `LiteralCrab.asi`. W jego `mod.ini` ustaw `Enabled=1` i nadaj postaci nazwę:

```ini
[Character]
Name=MojaPostac
DisplayName=Moja postac
```

`Name` to nazwa wewnętrzna: litery bez polskich znaków, cyfry i `_`. Nie zmieniaj jej później, bo od niej zależy numer, pod którym gra zapisuje postęp. `DisplayName` widzi gracz i można ją zmieniać.

### Krok 2: Wybierz postać źródłową

```ini
Source=avg_sifmg
```

`Source` daje ciało i głos. Wybierz ją z [listy postaci źródłowych](character-sources.md). Postać, która nigdy nie była grywalna, pożycza ruchy od grywalnej figurki, czyli szablonu. LiteralCrab dobiera najbliższy, ale możesz wskazać inny:

```ini
Template=AVG_BlackWidow
```

Szablon powinien mieć podobny wzrost i budowę.

**Przykład samochodu.** W osobnym folderze użyj poniższego `mod.ini`. Pomiń narzędzia z kroku 4. Loader przygotowuje Finna. Jazda, broń, rozpad i powrót do postaci dwunożnej wymagają testów w grze.

```ini
[Mod]
Name=Garage
Enabled=1

[Character]
Name=GarageFinn
DisplayName=Finn McMissile
Source=av_cars_finn
Template=AV_Holly
Icon=ui/icons/hud_playericons_finn
```

### Krok 3: Uruchom grę i sprawdź log

Otwórz kolekcję. Postać jest na końcu listy. Wypróbuj ją najpierw w Toy Boksie. Jeśli jej nie ma, poszukaj jej nazwy w `LiteralCrab.log`. `ready` oznacza, że wszystko jest gotowe, a po `REJECTED` jest powód odrzucenia. Po każdej zmianie moda uruchom grę ponownie.

### Krok 4: Narzędzia, umiejętności i statystyki

```ini
[Character.Gameplay]
; caly zestaw innej figurki razem z drzewkiem umiejetnosci
InventorySource=SPD_NickFury
; albo tylko inne narzedzie na start
;Item=ITEM_BLASTER

[Character.Stats]
health=250
runspeed=7.5
```

Figurki z gry mają od 100 do 250 zdrowia i biegają z prędkością od 6,5 do 8.

### Krok 5: Własny obrazek

Włóż plik PNG obok `mod.ini` i wpisz `Icon=face.png`. Najlepszy jest rozmiar 512x512 z przezroczystym tłem. Nazwa pliku jest dowolna. DDS też działa. LiteralCrab zrobi z niego wszystkie obrazki.

Nie zmieniaj nazwy pliku `.mtb` z gry, żeby zrobić nową ikonę, bo nadal wskazuje on stary obrazek.

### Krok 6: Własne tekstury

1. **Wyeksportuj oryginały.** Dopisz pod `Source` linię `ExportAssets=1` i raz uruchom grę. W folderze moda pojawi się folder `exported`. Potem ustaw `0`.
2. **Znajdź teksturę** w `exported/textures`. Nazwy to numery, więc kieruj się wyglądem:

   | Wygląd | Co to jest | Edytować? |
   | --- | --- | --- |
   | Zwykłe kolory, przeważnie DXT1 | Malowanie postaci | Tak |
   | Cała pomarańczowa lub różowa, przeważnie DXT5 | Mapa wypukłości | Tylko jeśli wiesz jak |
   | 1x1 piksel albo mały gradient | Element pomocniczy | Nie |

3. **Skopiuj ją** do `files/textures` i przerób. Po 16 znakach możesz dopisać etykietę, na przykład `cee9ce46486c6ec5_body.dds`. Samych 16 znaków nie zmieniaj, bo wskazują, którą teksturę podmieniasz. Zapisz DDS **w tym samym rozmiarze i formacie, z mipmapami**.
4. **Włącz folder** linią `AssetDirectory=files`. Możesz ją pominąć, bo folder o nazwie `files` albo `character-assets` loader znajdzie sam.

Kopiuj tylko to, co zmieniasz. Reszta pochodzi z gry, a oryginalna postać zachowuje swój wygląd. Gdy postać rozpada się na części, mają one jeszcze stare malowanie.

### Krok 7: Własny model

LiteralCrab nie wczytuje plików FBX, OBJ, glTF ani Blendera, a projekt nie ma konwertera. Model musi już być w formatach gry na PC.

- **Zmiana modelu postaci źródłowej:** podmień pliki z `exported/characters` i umieść je pod tą samą ścieżką w `files`. Siatka (`.oct`), bufory (`.vbuf`, `.ibuf`) i materiały (`.mtb`) tworzą komplet.
- **Postać spoza gry:** opis jest w [dokumentacji szczegółowej](custom-characters-reference.md#characters-that-are-not-in-the-game).

Model musi mieć stawy gracza o [dokładnie takich nazwach](custom-characters-reference.md#required-skeleton) i proporcje podobne do szablonu.

### Krok 8: Własne dźwięki

Włóż parę plików FMOD `.fev` i `.fsb` do `assets/sound` w modzie i wpisz `Audio=nazwa_banku` w `[Character.Gameplay]`. Użyj nowej nazwy pliku, bo plik o nazwie z gry zastąpi oryginał wszystkim postaciom. Bank musi zawierać zdarzenia o nazwach, których używają narzędzia postaci. Nowych banków nie sprawdzono jeszcze w grze.

### Podgląd danych gry

`ExportAssets=1` zapisuje też czytelne tabele w `exported/data`: narzędzia (`tools.lua`), drzewko umiejętności (`skills.lua`) i pozostałe właściwości (`dna.lua`). Są tam nazwy do użycia we własnych plikach. Gra ich stamtąd nie wczytuje.

### Aktualizacja postaci

Zachowaj `Name`, `SkuId` i przypisania `BIT` umiejętności. Widoczną nazwę zmień przez `DisplayName`. Skopiuj moda i zapisy. Sprawdź postępy po wczytaniu i po restarcie. Usuwanie używanej figurki z zapisu wymaga testów.

### Udostępnianie moda

Usuń folder `exported`, ustaw `ExportAssets=0` i spakuj folder moda do ZIP-a. Dołączaj tylko to, co sam zrobiłeś, bez plików i tekstur z gry.

### Gdy coś nie działa

| Problem | Co zrobić |
| --- | --- |
| Postaci nie ma na liście | Poszukaj `REJECTED` w `LiteralCrab.log`. Sprawdź `Enabled=1` w `mod.ini` i `[Mods] Enabled=1` w `LiteralCrab.ini`. |
| Mój obrazek jest odrzucany | Log podaje `Icon not found`: sprawdź nazwę i czy plik leży obok `mod.ini`. PNG wymaga LiteralCrab 0.9.41 lub nowszego. |
| Nie widać mojej tekstury | Sprawdź 16 cyfr szesnastkowych i mipmapy. Bez `AssetDirectory` pierwszeństwo ma `character-assets` przed `files`. Wpis `AssetDirectory=files` wymusza drugi folder. |
| Kończyny są rozciągnięte, a stopy się ślizgają | Wybierz inny `Template`. |
| Polskie litery są zepsute | Zapisz `mod.ini` jako UTF-16 LE. |
| Postaci nie ma w zestawie fabularnym | Ustaw `[Gameplay] CharactersInAnyPlayset=1` w `LiteralCrab.ini`. |

[Back to README](../README.md)
