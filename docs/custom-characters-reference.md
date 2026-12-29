# Custom characters: reference

New to this? Start with the step-by-step guide, [Make your own character](custom-characters.md). This page explains every setting. / Zacznij od [przewodnika krok po kroku](custom-characters.md#polski).

[English](#english) | [Polski](#polski)

## English

A mod can add a playable character of its own to My Collection. It gets its own figure, model, tools, skill tree, pictures and texts. The character can be one the game ships but never lets you play, or one that is not in the game at all. Shipped figures and files are never changed.

Everything is described in `mod.ini`. LiteralCrab reads the installed game at startup and fills in the rest, so the smallest character needs two settings.

> **Status.** The loader's work is covered by automatic tests against the installed game's own files. The first character made this way, the Zurg example, has been played in the game and works. Most details have not been checked one by one, see [Limits](#limits). Custom figures use numbers the save file has not seen before, so **back up your save folder before the first test**.

**Contents:** [Quick start](#quick-start) · [What is prepared automatically](#what-is-prepared-automatically) · [Examples](#examples) · [Character settings](#character-settings) · [Gameplay settings](#gameplay-settings) · [Stats and texts](#stats-and-texts) · [ToolData](#tooldata) · [SkillData](#skilldata) · [DNA changes](#dna-changes) · [Pictures](#pictures) · [Private files](#private-files) · [Characters that are not in the game](#characters-that-are-not-in-the-game) · [Play sets](#play-sets) · [Log messages](#log-messages) · [Limits](#limits)

### Quick start

1. Make a folder in `mods` beside `LiteralCrab.asi`, for example `mods/sif`.
2. Put this `mod.ini` in it:

   ```ini
   [Mod]
   Name=Sif
   Enabled=1

   [Character]
   Name=Sif
   Source=avg_sifmg
   ```

3. Make sure `LiteralCrab.ini` has `[Mods] Enabled=1`, which is the default, and restart the game.

That is a complete character. `Source` names the character it is made from: a row of the game's actor lists, such as the mission giver `avg_sifmg`, or a DNA file such as `characters/pnf_ferb.dnax` for a character without a row.

`LiteralCrab.log` lists every decision. This is the log of the [first example below](#examples):

```text
Custom figure zurg: configured Zurg (SkuId 1093675)
Custom character Zurg: AV_Buzz's player body with the model and voice of characters/TS_Zurg.dnax
Custom character Zurg: model characters/TS_Zurg/TS_Zurg gained 8 animation(s) from AV_Buzz
Custom character Zurg: tools of TS_Buzz and 1 own tool(s); starts with LCR_ZURG_BLASTER, PROP_BUZZ, ABILITY_BUZZ, JUMPMODE_SUPERJUMP, POWERUP_BUZZ
Custom character Zurg: skill tree of IN1_TS_Buzz with 1 changed stat(s)
Custom character Zurg: pictures made from ui/icons/npc_mg_zurg
Custom character Zurg: ready
```

### What is prepared automatically

Each step can be changed with the setting in brackets. A character that cannot work is rejected as a whole, with the reason in the log. Other mods and characters continue to load.

| Step | What happens |
| --- | --- |
| Source | The DNA file of the actor row, or the file you name (`Source`). |
| Skeleton check | The source must use the player animation tree, or its model must have the [player skeleton](#required-skeleton). Robots, animals and the round townspeople do not. A car needs a playable actor of its own, see [Cars](character-sources.md#cars). |
| Template | A shipped two-legged figure lends its body, moves, tools and skills. Without `Template`, it is the figure that shares the most animation files with the source, else the one with the closest skeleton (`Template`). |
| Body | A source that is already a player character keeps its own body. Any other source gets the template's player body with its own model, voice, broken pieces and size (`Body`). |
| Model | A player model gets the animations it lacks. Any other model gets the template's whole animation list (`Animations`, `AnimationTemplate`). |
| Tools | A private copy of the character's own tool set, or of the template's (`InventorySource`, `InventoryExclude`, `Tools`, `ToolData`). |
| Starting tools | The ones the owner of that tool set starts with (`Item`, `Prop`, `JumpMode`, `Powerup`, `Ability`, `Ability2`). |
| Skill tree | A private copy of the tree that belongs to those tools (`SkillTree`, `SkillData`, `[Character.Stats]`). Shipped skill texts name the new character instead of the old hero. |
| Sounds | The sound bank of the tools' owner. The source's own voice bank is loaded as well (`Audio`). |
| Vehicle pads | The vehicle summon definition every 2.0 figure has. The pads keep their own locks. |
| Pictures | Portal, revive screen, HUD and skill tree pictures from one image (`Icon`). |
| Identity | A figure number made from `Name` (`SkuId`), and the internal name `LCR_<Name>` (`Gateway`). |

Borrowed animations are played as they are. They look right on a body with similar proportions, so choose a template of similar build.

### Examples

**A character the game cut.** Zurg has a model in the game but no tools, skills or place in the menus. This manifest gives him Buzz's body and skill tree, more health, and a blaster of his own, which `tools.lua` describes. That file is shown under [ToolData](#tooldata).

```ini
[Mod]
Name=Zurg
Enabled=1

[Character]
Name=Zurg
Source=av_zurg
Template=AV_Buzz
Icon=ui/icons/npc_mg_zurg
PortalPosition=after:AV_Buzz
ToolData=tools.lua

[Character.Gameplay]
Item=LCR_ZURG_BLASTER

[Character.Stats]
health=250
```

**A mission giver**, with a template chosen by hand:

```ini
[Character]
Name=TiaDalma
Source=pir_tia_dalma
Template=PIR_Barbossa
DisplayName=Tia Dalma
```

**A playable character with another hero's tools and skills:**

```ini
[Character]
Name=YonduAgent
Source=gog_yondu
DisplayName=Agent Yondu

[Character.Gameplay]
InventorySource=SPD_NickFury
```

**A shipped tool as the starting weapon:**

```ini
[Character.Gameplay]
Item=ITEM_BLASTER
```

A tool of the shared Toy Box set keeps its own unlock. Use [ToolData](#tooldata) for a copy without one.

### Character settings

`[Character]` in `mod.ini`. The names of settings, figures and tools ignore case here. Inside the data files they do not.

| Setting | Meaning |
| --- | --- |
| `Name` | Required. 1 to 63 letters, digits or `_`, unique among installed characters and not the name of a shipped figure. |
| `Source` | Required. An actor name, or a `.dnax` path. |
| `Template` | A shipped figure from the list below. |
| `Body` | `auto` (default), `source` or `template`. `source` needs a source that already is a player character. |
| `Animations` | `auto` (default), `source` (use the model unchanged), `complete` (only add what is missing) or `template` (the template's whole list). |
| `AnimationTemplate` | A figure from the same list that supplies the animations instead of `Template`. |
| `DisplayName`, `Description` | Texts for players. `DisplayName` defaults to `Name`. |
| `Icon` | See [Pictures](#pictures). |
| `Series` | The line under the name: your own text, or `@key` for a text the game has. Defaults to the one of `BaseCharacter`. |
| `PortalPosition` | `last` (default), `first`, `after:<name>` or `before:<name>`, for example `after:AV_Buzz`. Another custom character can be named by its `Name` or `Gateway` if its mod loads earlier. An unknown name puts the figure last. |
| `Playset` | See [Play sets](#play-sets). |
| `ToolData`, `SkillData`, `DNA` | Data files, see below. Each up to 1 MiB. |
| `DNAScript` | An ordinary Lua script that runs on the private DNA, up to 4 MiB. |
| `AssetDirectory` | See [Private files](#private-files). |
| `ExportAssets` | `1` writes the source's model files, textures and readable data tables to the folder `exported` of the mod, once. An existing folder is left alone. `0` is the default. |
| `SkuId` | The figure number, 1000200 to 1999999. The default depends only on `Name`. Set it if two mods collide, or to keep the number when you change `Name`. |
| `Gateway`, `Actor` | The internal name. It must start with `LCR_`, and both must be equal. |
| `BaseCharacter` | A shipped figure whose menu defaults are used. Defaults to the template. |

An unknown key in `[Character]` is ignored and logged. An unknown key in `[Character.Gameplay]` rejects the character, so a typing mistake cannot change it silently.

Save `mod.ini` as plain ANSI text. For letters outside your Windows code page, save it as UTF-16 LE, which older editors call "Unicode". UTF-8 is not read correctly by Windows for INI files.

**Figures that can be a template:**

- Avengers: `AVG_CaptainAmerica`, `AVG_Hulk`, `AVG_IronMan`, `AVG_Thor`, `AVG_BlackWidow`, `AVG_Hawkeye`, `AVG_Falcon`, `AVG_Loki`, `AVG_IronPatriot`, `AVG_WinterSoldier`
- Spider-Man: `SPD_Spiderman`, `SPD_NickFury`, `SPD_IronFist`, `SPD_Nova`, `SPD_Venom`, `SPD_GreenGoblin`
- Guardians: `GOG_StarLord`, `GOG_Gamora`, `GOG_Drax`, `GOG_RocketRaccoon`, `GOG_Groot`, `GOG_Ronan`, `GOG_Yondu`
- Disney Originals: `TB_DonaldDuck`, `AL_Aladdin`, `AL_Jasmine`, `LAS_Stitch`, `BRV_Merida`, `TB_Tinkerbell`, `MAL_Maleficent`, `BHS_Hiro`, `BHS_Baymax`, `TRN_Sam`, `TRN_Quorra`, `TRN_Clu`
- From 1.0: `AV_Buzz`, `AV_Woody`, `AV_Jessie`, `LR_LoneRanger`, `LR_Tonto`, `PIR_JackSparrow`, `PIR_Barbossa`, `PIR_DavyJones`, `AV_MrIncredible`, `AV_ElastiGirl`, `AV_Dash`, `AV_Violet`, `AV_Syndrome`, `MU_Sully`, `MU_Mike`, `MU_Randall`, `TB_MickeyMouse`, `NBC_JackSkellington`, `TAN_Rapunzel`, `FRO_Anna`, `FRO_Elsa`, `WR_Ralph`, `WR_Vanellope`, `PNF_Perry`, `PNF_Phineas`

Most Crystal and costume versions work too, for example `AVG_Hulk_Grey` or `AV_BuzzInfinite`.

**For cars only:** `AV_Holly` (the default), `AV_McQueen`, `AV_Mater`, `AV_Cars_Francesco`. A car keeps its own body, model, animations and handling. The template lends its skill tree, weapons, broken pieces and whatever else an unfinished car lacks. When a custom car does not ship its own `<actor>_engine` sound event, it automatically falls back to its template's engine sound (including preloading `cars_mater_monster.fev` for `AV_Mater`), while custom engine events still take priority. Tool settings are ignored, because cars have no tools.

### Gameplay settings

`[Character.Gameplay]`. Every key is optional and replaces one automatic choice.

| Setting | Meaning |
| --- | --- |
| `Item`, `Prop`, `JumpMode`, `Powerup`, `Ability`, `Ability2` | The starting tool of that group. A tool the character does not carry yet is added. |
| `InventorySource` | A shipped figure (`SPD_NickFury`) or the name of a tool set. A figure brings its tools, starting tools, sounds and skill tree. |
| `InventoryExclude` | Tools to leave out. The empty tool of each group (`ITEM_NONE` and the like) must stay. |
| `Tools` | Further tools to carry. |
| `SkillTree` | A shipped figure, or the file name of a skill tree such as `IN1_TS_Buzz`. |
| `Audio` | The sound bank to load, by its name in `assets/sound` without the extension, optionally with an FMOD group (`project:group`, for example `TB_Modes:BRV_Bears`). |
| `AimOffset` | Three numbers from -10 to 10: where the camera moves while aiming. Many shipped figures use values near `-0.4,2,0`. |
| `PreloadActors`, `PreloadIncludes` | Further actors or groups from the game's dependency lists. Each must exist in every world the character has rows for. |
| `PreloadFiles` | Further files as `Kind\|path`, for example `Cho\|avatarspawn_deathfall`, `Audio\|tb_modes:brv_bears`, `Audio\|in2_witch_brave.dlg` or `Audio\|witch_str.fsb`. Kinds: `DNA`, `Script`, `Entity`, `Cho`, `Audio`, `AnimTreeProject`, `BehaviorMap`, `MaterialBundle`, `FlashImg`, `AssetFile`. |

Lists are separated by commas and hold up to 64 different entries. Preloads are only needed for things that your own scripts or DNA changes name. The files of all tools, animations and skills are found automatically.

### Stats and texts

`[Character.Stats]` sets starting values by attribute name:

```ini
[Character.Stats]
health=250
runspeed=7.5
```

These are attributes that shipped skill trees use, with the usual starting values of shipped figures:

| Attribute | Usual value |
| --- | --- |
| `health` | 100 to 250 |
| `runspeed` | 6.5 to 8 |
| `shield`, `shieldRegenDelay`, `shieldRegen` | 0; 4.5 to 10; 5 to 12.5 |
| `healthRegen` | 0 |
| `meleeDamage`, `rangedDamage`, `sharedRangedDamage` | 0.8 to 1.1 |
| `sharedFireRateMultiplier`, `sharedAmmoMultiplier` | 1; 1 to 4 |
| `flightSpeed`, `maxFlightSpeed`, `hoverSpeed` | 24, 31, 10 |

Any other attribute of a shipped tree is accepted. A name that no tree uses rejects the character. An attribute only has an effect when the body or a tool reads it: `flightSpeed` does not make a walking character fly.

`[Character.Text]` adds texts for your own skills. Keys start with `LCR_`. The text is the same in every language.

```ini
[Character.Text]
LCR_Zurg_Armor=Battle Armor
LCR_Zurg_Armor_desc=More health for the emperor.
```

### ToolData

`ToolData=tools.lua` describes tools of the character's own. The file is a Lua table that may only contain data. It can assign `ToolSetTable` and `MunitionsTable`, in the game's own layout. Every row needs a new name starting with `LCR_`. Two extra fields help:

- `Copy = 'NAME'` starts from a shipped row of the same tab.
- `Remove = { 'Field' }` drops fields of that copy.

Everything else you write replaces the copied value. This is Zurg's `tools.lua`:

```lua
ToolSetTable = {
    Tools = {
        LCR_ZURG_BLASTER = {
            Copy = 'ITEM_BLASTER',
            Remove = { 'Lock', 'LevelPrefix' },
            Actor = 'LCR_ACT_ZURG_BLASTER',
        },
    },
    Actors = {
        LCR_ACT_ZURG_BLASTER = { Copy = 'ACT_BLASTER', ToolType = 'LCR_TYPE_ZURG_BLASTER' },
    },
    ToolType_Gun = {
        LCR_TYPE_ZURG_BLASTER = { Copy = 'TOOLTYPE_BLASTER', fireRate = 2 },
    },
}
```

A gun is a chain of rows, each naming the next one:

| Tab | What it holds | Next row |
| --- | --- | --- |
| `Tools` | Group (`GroupName`), controls (`ControlContext`), hold events, icon, `Lock`, `AutoEquip` | `Actor` |
| `Actors` | The object in the hand: `CreationKey`, attachment, sounds | `ToolType` |
| `ToolType_Gun` | `fireRate`, `Ammo`, muzzle effects | `Munition` |
| `Munition` | Muzzle flash, firing sound, damage upgrade | `MunitionName` |
| `MunitionsTable.MuniType_...` | The projectile: `damage`, `lifetime`, looks, impact effects | |

Copy only the rows you change and the rows that lead to them. To change the damage of the blaster, add a projectile and a munition that names it:

```lua
ToolSetTable = {
    -- Tools, Actors and ToolType_Gun as above, with
    --   LCR_TYPE_ZURG_BLASTER = { Copy = 'TOOLTYPE_BLASTER', Munition = 'LCR_MUNI_ZURG' }
    Munition = {
        LCR_MUNI_ZURG = { Copy = 'MUNI_BLASTER', MunitionName = 'LCR_SHOT_ZURG' },
    },
}
MunitionsTable = {
    MuniType_Widget = {
        LCR_SHOT_ZURG = { Copy = 'WIDGET_BLASTERSHOT', damage = 12 },
    },
}
```

All tools of the file join the character's tool set, and `Item` or another starting setting equips one at the start. Tools named by `AutoEquip` are added too. Do not copy `ITEM_ZURG_BOSS_BLASTER`: it has no player controls, and the Toy Box does not load its parts.

The shipped rows are compiled Lua 5.1 tables. Shared tools are in `gamedb/core/in2_core_toolset.lua` inside `assets/startup2.zip`, together with `munitions_core.lua`. Each character's tools are in `<name>_toolset.lua` inside `assets/gamedb/core/core.zip`, and the other munitions are beside them. Read them for reference, but do not put them in your mod.

### SkillData

`SkillData=skills.lua` changes the private copy of the skill tree. It assigns `ProgressionTable`, and tables are merged by key. Use the names of the shipped tree. The loader gives the finished tree private names, so other characters keep theirs.

```lua
ProgressionTable = {
    Upgrades = {
        BUZZ_HEALTH1 = {
            Cost = 1,
            Value = 75,
            UpgradeName = 'LCR_Zurg_Armor',
            Description = 'LCR_Zurg_Armor_desc',
        },
    },
}
```

A tree has these parts: `Upgrades`, `BaseValues` with `ProgressionGrid.BaseValueList` (starting values), `ProgressionGrid` (cells `X0Y0`, `X1Y0` and so on, with `Upgrade` and `Directions`), and `BitMap`. `BitMap` gives each upgrade its place in the saved progress. A new upgrade needs a cell and a free `BIT` entry. Do not move existing `BIT` entries once players have used your character, or their purchased skills change.

Shipped skill texts keep working in every language, with the hero's name replaced by `DisplayName`. This is a plain replacement: inflected names, as in Polish, stay as they were. Write your own texts where that matters.

### DNA changes

`DNA=dna.lua` changes other properties of the private character. The file may assign two tables:

```lua
DNA = {
    AgentGadgets = {
        Health = { regenerateRate = 3 },
    },
}
Remove = { 'AgentGadgets.SplashFX' }
```

Tables are merged by key. Lists and plain values replace the original. `Remove` lists dotted paths to delete. The game ignores misspelled field names, and the loader cannot check them.

If data is not enough, `DNAScript=script.lua` runs when the game loads the private DNA, like a [patch](modding.md):

```lua
local result, options, log, environment = ...
environment.DNA.AgentGadgets.Health.regenerateRate = 3
```

### Pictures

`Icon` is one image from which all pictures are made: the portal portrait, its selected state, the small one, the revive screen and the HUD icon. It can be

- a picture of the game, such as `ui/icons/npc_mg_zurg`, or
- a `.png` or `.dds` file of your mod, with a transparent background. 512x512 looks best. PNG files must not be interlaced. DDS files can be DXT1, DXT3, DXT5 or uncompressed A8R8G8B8.

Your own file comes first. LiteralCrab looks for the name you wrote, with or without its ending and folder, beside `mod.ini`, in `AssetDirectory` and in `assets`. `Icon=ui/icons/my_icon` therefore finds `my_icon.png` beside `mod.ini`. Then it looks for a picture of the game.

Without `Icon`, the source's own HUD picture is used if it has one, else a neutral one. The visible part is cropped, scaled and centered. To draw a picture yourself, supply it under its final name and the loader keeps it. For a character with `Gateway` `LCR_Zurg`:

```text
assets/ui/virtualreadercharacters/lcr_zurg.mtb      normal, 512x512
assets/ui/virtualreadercharacters/lcr_zurg_s.mtb    selected outline, 512x512
assets/ui/virtualreadercharacters/lcr_zurg_sm.mtb   small, 256x256
assets/ui/icons/hud_playericons_lcr_zurg.mtb        HUD, 128x128
```

### Private files

Files in the mod's `assets` folder replace files of the game for everyone. Files that belong to one character go into a folder of any other name, which `AssetDirectory` names. Without that setting, the loader uses the first existing folder in this order, `character-assets` then `files`. Except for audio, these files are private to the character. Two mods can supply different private files under the same path.

Inside the folder, use the game's paths, and use the same paths in the manifest and DNA. Files you do not supply come from the game.

- At most 4096 files and 512 MiB. ZIP packages in this folder are not unpacked.
- File names use letters, digits, `_`, `-` and `.`. Links and junctions are refused.
- Textures are DDS images named `textures/<16 hexadecimal digits>.dds`, optionally with a label: `textures/<16 digits>_body.dds`. The game's own ending `.tbody` works too. The digits are those of the texture to replace, or the ones your own `.mtb` names. DXT1, DXT3, DXT5 and uncompressed 32-bit images are accepted.
- A texture alone is enough. The loader makes a private copy of the model's materials that uses it.
- Changed mesh files (`.oct`, `.vbuf`, `.ibuf`, `.mtb`) replace the source's under the same path.
- Broken pieces keep the original textures.
- Every shader that an `.mtb` names must exist in this game. Models made for 1.0 often use others and are refused, because a missing shader could crash the game.
- Paths in `.dnax` and `.sx` files are redirected. Other files are served unchanged.
- Audio files under `sound/` (`.fev`, `.fsb`, `.dlg`, `.name`) are mounted at the engine's `assets/sound/` root so FMOD can open them. Use unique paths. Characters can share byte-identical audio files. A conflict with another bank or a shipped file rejects the character. For deliberate global replacements, use the mod's `assets/sound/` folder. Custom `.fev` projects, groups and `.fsb` banks not listed in the executable's static audio memory tables (as well as shipped unlisted banks such as `trn_clu.fev`) load via the audio heap-reserve check. Keep `.fev`/`.fsb` filenames short (under 31 characters).

### Characters that are not in the game

You supply the DNA, mesh, materials and textures. The loader adds the template's player body, animations, tools and skills, as it does for a mission giver. The files must already be in the PC game's own formats. The loader does not convert FBX, OBJ, glTF or console files.

**1. Folder.** Choose a name that no shipped file uses:

```text
mods/myhero/
  mod.ini
  face.dds
  files/
    characters/lcr_myhero.dnax            DNA, step 2
    characters/lcr_myhero/lcr_myhero.oct  mesh, step 3
    characters/lcr_myhero/lcr_myhero.mtb  materials, step 4
    characters/lcr_myhero/...             every buffer file the mesh names
    textures/<16 hex digits>.tbody        every texture the materials name
```

```ini
[Mod]
Name=My hero
Enabled=1

[Character]
Name=MyHero
Source=characters/lcr_myhero.dnax
AssetDirectory=files
Template=AVG_BlackWidow
DisplayName=My Hero
Icon=face.dds
```

**2. DNA.** A text file is enough:

```lua
DNA = {
    AgentGadgets = {
        Identification = { ActorTypeMask = 'LCR_MyHero', Name = 'LCR_MyHero' },
        EntityInstance = { ModelName = 'characters/lcr_myhero/lcr_myhero', RootNode = '' },
    },
}
```

`ModelName` is the mesh path without its extension. Four more things are taken from this file if present: `Identification.DialogID`, `Identification.LoadAudio` (a voice bank), the `dynexp_piece...` fields of `DynamicExploder` (broken pieces; without them the template's are used), and `ActorScaleMedian` with `ActorScaleDeviation`. Everything else comes from the template. Change it with `DNA=`.

**3. Mesh.** An OCT scene of format 1.1, with its vertex and index buffers beside it. Animations drive the mesh by joint name.

#### Required skeleton

These twelve joints must exist with exactly these names:

`Cntrl_Hips`, `Cntrl_Head`, `Cntrl_Clavicle_Left`, `Cntrl_Clavicle_Right`, `Cntrl_Elbow_Left`, `Cntrl_Elbow_Right`, `Cntrl_Hand_Left`, `Cntrl_Hand_Right`, `Cntrl_Knee_Left`, `Cntrl_Knee_Right`, `Cntrl_Ankle_Left`, `Cntrl_Ankle_Right`

This is the minimum, not the whole rig. Build your skeleton from the template's: the same names, hierarchy, rest pose and about the same proportions, including spine, fingers and face. Joints you leave out do not move with an animation. Joints you add stay in their rest pose. Tools attach to joints as well, so a rig without the template's hand and tool joints holds them wrongly.

**4. Materials.** The `.mtb` is a BNDL v1 bundle with a TEXB v3 texture table and a MATP v2 material table. A wrong shader number would crash the game, so the loader checks the table first:

- every shader name is present and names a shader of the game. Reuse those of a shipped model with similar materials;
- each material's shader number is smaller than the number of shaders;
- each texture of the table has its `.tbody` file with a DDS image inside.

**5. Animations.** Without an entity file, the loader builds one from your mesh and the template's animations. To add your own clips, supply `lcr_myhero.bent` with the template's `Channels` block. Your entries are kept and the missing ones are added. An entity with other channels is used exactly as you supply it, and must then name every player animation itself.

### Play sets

The loader prepares every accepted character for Toy Boxes. For the story play sets there are two ways:

- **`[Gameplay] CharactersInAnyPlayset=1`** in `LiteralCrab.ini`, which is the player's choice. Every custom character is then offered in every play set, like the shipped figures. See [Characters in any playset](character-freedom.md). This is the recommended way.
- **`Playset=Avengers`** in the manifest (or `SpiderMan`, `Guardians`, or several separated by commas). This works without that option, but only where the template itself belongs to the play set. `ToyBox` is accepted and changes nothing.

Custom cars use the native `Cars` classification so the game can enforce car restrictions. The loader ignores manual `Playset` assignments for cars. Use `CharactersInAnyPlayset=1` for story worlds.

### Log messages

Lines with `Custom figure`, `Custom assets` and `Custom character` are written at startup. After you open My Collection and enter a world, these should follow:

| Line | Meaning |
| --- | --- |
| `ADDED: Zurg as registry row 91` | The game knows the figure number. |
| `ADDED: LCR_Zurg as figure 37 of 72` | The figure is listed in My Collection. The numbers vary. |
| `ADDED: custom characters skip the store check` | Written for My Collection and for the revive screen. |
| `ADDED: actor lcr_zurg`, `ADDED: dependencies of lcr_zurg` | The world can create the character and load its files. |

Common reasons after `REJECTED`:

| Message | What to do |
| --- | --- |
| `Icon not found` | Neither your mod nor the game has a picture of that name. Put a PNG or DDS file beside `mod.ini`. |
| `the texture of ... is missing` | A `.mtb` file without its texture. Use a PNG or DDS file instead. |
| `Source actor '...' is not in the game's actor lists` | Check the name, or give the DNA file as `Source`. |
| `only cars that have player controls and two-legged characters with the player skeleton can be converted` | The model lacks one of the [twelve joints](#required-skeleton), or the car is not a [playable one](character-sources.md#cars). |
| `Template and AnimationTemplate must name a shipped figure` | Choose one from the [list](#character-settings). |
| `the source is a car, so Template must be one too` | Use `AV_Holly`, `AV_McQueen`, `AV_Mater` or `AV_Cars_Francesco`. |
| `the game has no tool named ...` | A misspelled tool, or a tool of 1.0 that 2.0 does not have. |
| `... belongs to the group ..., so it cannot be the ...` | A starting tool under the wrong setting, for example a `PROP_` tool as `Item`. |
| `InventoryExclude names a tool the character does not have` | Remove it from the list. |
| `... is not a data-only Lua table` | The file contains a call, an expression or a local variable. |
| `ToolData rows need new names that start with LCR_` | Shipped rows cannot be changed, only copied. |
| `uses a shader this game does not have` | The model comes from another game. Remove its folder to use the model of 2.0. |
| `duplicate SkuId, Name or Gateway` | Two mods use the same identity. Change `Name`, or set `SkuId`. |
| `N file(s) referenced by the player entity are missing` | A file that your mesh or entity names is not in the folder. |
| `invalid private MATP v2 metadata` | The material table breaks a rule of step 4. |
| `texture files are named textures/<16 digits>.dds` | Keep the original 16 digits at the start of the name. |
| `save this texture as DXT1, DXT3, DXT5 or uncompressed 32-bit` | Export it again from your image editor in one of these formats. |
| `the texture file is cut off` | Export the DDS again with data for every declared mip level. |
| `too many texture mipmap levels` | Regenerate the mip chain. The smallest level is 1×1. |
| `REJECTED picture` | Check the icon format and path. A failed portrait rolls back that figure’s private resources and redirects. |

Other messages:

| Message | Meaning |
| --- | --- |
| `ignored settings of Disney Infinity 1.0` | The mod still works without them. Describe tools in a [ToolData](#tooldata) file. |
| `has no parts left in 2.0 and is ignored` | That tool cannot be used. The character starts with its usual one. |
| `tool actor ... is unavailable in ...` | That tool will not appear in that world. |
| `no rows to copy in the ... play set` | The template is not at home there. Use `CharactersInAnyPlayset=1`. |
| `SKIPPED: another figure already uses the SkuId of ...` | Another mod added the same number. The character stays locked. |
| `Custom characters unavailable: this build of the game differs.` | Only the Windows Gold Edition is supported. |

### Mods made for Disney Infinity 1.0

A character mod for LiteralCrab 1.0 can be tried as it is. Its `character-assets` folder, picture, name and `SkuId` work the same way. These parts do not carry over:

- `ItemProjectile...`, `ItemDisplayName` and similar settings are ignored. Tools are described in [ToolData](#tooldata).
- `[Character.Audio]`, `[Character.Voice]` and `[Tool]` are ignored.
- Models are refused if they use a shader that 2.0 does not have. Native scripts (`.sx`) of 1.0 have another format and are refused too. If 2.0 has the character itself, move `character-assets/characters` outside a test copy of the mod and [check the remaining files](di1-compatibility.md).

### Limits

- **Not confirmed in the game yet:** special moves, death and revival, saved levels, story play sets, sources other than Zurg, and removing the mod from a save that used the character. Keep the backup of your saves.
- Test a new character in this order: picture and name in My Collection, spawning in a Toy Box, moving, attack and special move, skill tree, death and revival, vehicles, then a play set, and a restart to see whether the level is kept.
- At most 64 custom characters at a time. Each adds about 0.15 seconds to the start, and leaving out `Template` adds about half a second once.
- Changes that other mods make with Lua patches are not visible while a character is prepared. Replaced asset files are.
- New behavior needs scripts the game already has. The game's `.sx` scripts cannot be written with the tools available today.
- Custom figures do not count in the collection gallery.
- `[Tool]` mods and `[Audio]` sections of LiteralCrab for 1.0 are not supported. `ToolData` replaces the first for a character's own tools.
- Do not distribute files of the game with your mod.

## Polski

Mod może dodać do kolekcji własną grywalną postać z osobną figurką, modelem, narzędziami, drzewkiem umiejętności, obrazkami i tekstami. Może to być postać, którą gra zawiera, ale nie pozwala nią grać, albo postać spoza gry. Oryginalne figurki i pliki pozostają bez zmian.

Wszystko opisuje `mod.ini`. LiteralCrab czyta przy starcie dane zainstalowanej gry i uzupełnia resztę.

> **Stan.** Przygotowanie postaci sprawdzają testy automatyczne na plikach zainstalowanej gry. Pierwsza taka postać, Zurg z przykładu, działa w grze, ale większości szczegółów nie sprawdzono osobno. Własne figurki mają numery, których zapis gry wcześniej nie znał, więc **przed pierwszą próbą zrób kopię folderu z zapisami**.

Komunikat `ready` pojawia się po przygotowaniu portretu. Przy `REJECTED picture` loader wycofuje zasoby i przekierowania tej figurki. Przy `the texture file is cut off` lub `too many texture mipmap levels` wyeksportuj DDS ponownie z kompletem zadeklarowanych mipmap, maksymalnie do 1×1. Bez `AssetDirectory` pierwszeństwo ma `character-assets` przed `files`.

### Szybki start

Utwórz folder w `mods` obok `LiteralCrab.asi` i zapisz w nim taki `mod.ini`:

```ini
[Mod]
Name=Sif
Enabled=1

[Character]
Name=Sif
Source=avg_sifmg
```

To jest kompletna postać. `Source` to aktor z list gry (tu zleceniodawczyni `avg_sifmg`) albo plik DNA, na przykład `characters/pnf_ferb.dnax`. W `LiteralCrab.ini` musi być `[Mods] Enabled=1` (tak jest domyślnie). Po zmianach uruchom grę ponownie. Każdą decyzję loader zapisuje w `LiteralCrab.log`.

Większy przykład to [Zurg](#examples) z ciałem i umiejętnościami Buzza, większym zdrowiem i własnym blasterem.

### Co dzieje się automatycznie

- **Szablon** (`Template`) to figurka z gry, która użycza ciała, ruchów, narzędzi i umiejętności. Bez tego ustawienia loader wybiera figurkę z największą liczbą wspólnych animacji albo z najbliższym szkieletem.
- **Ciało** (`Body`): postać, która już jest grywalna, zachowuje swoje. Każda inna dostaje ciało szablonu z własnym modelem, głosem, częściami i skalą.
- **Model** (`Animations`, `AnimationTemplate`) dostaje brakujące animacje albo całą listę szablonu. Animacje nie są dopasowywane do proporcji, więc wybierz szablon o podobnej budowie.
- **Narzędzia i umiejętności** są prywatnymi kopiami. Dźwięki mają wspólny katalog. Używaj unikalnych ścieżek. Postacie mogą współdzielić identyczne pliki. Konflikt z innym bankiem lub plikiem gry powoduje odrzucenie postaci. Celowe globalne podmiany umieść w `assets/sound/` moda. Pliki audio (`.fev`, `.fsb`, `.dlg`, `.name`) umieszczone w `sound/` wewnątrz `AssetDirectory` są udostępniane w korzeniu `assets/sound/`, a banki spoza statycznej tabeli pamięci gry (własne oraz nieujęte fabryczne, np. `trn_clu.fev`) ładują się z kontrolą wolnej pamięci sterty audio. Własne samochody bez własnego zdarzenia `<actor>_engine` automatycznie używają dźwięku silnika z szablonu (z preloadem `cars_mater_monster.fev` dla `AV_Mater`), z zachowaniem priorytetu dla własnych dźwięków silnika.
- **Obrazki** w portalu, na ekranie odradzania i w HUD powstają z jednego pliku (`Icon`).

Postać, która nie może działać, jest odrzucana w całości, a log podaje powód. Pozostałe mody działają dalej.

### Ustawienia

| Ustawienie w `[Character]` | Znaczenie |
| --- | --- |
| `Name` | Wymagane. 1 do 63 liter bez polskich znaków, cyfr lub `_`. Musi być unikalne. |
| `Source` | Wymagane. Nazwa aktora albo ścieżka `.dnax`. |
| `Template`, `AnimationTemplate` | Figurka z [listy](#character-settings). |
| `Body` | `auto`, `source` albo `template`. |
| `Animations` | `auto`, `source` (model bez zmian), `complete` (tylko brakujące) albo `template` (cała lista szablonu). |
| `DisplayName`, `Description`, `Series` | Teksty dla gracza. `Series` to podpis pod nazwą, `@klucz` wskazuje tekst z gry. |
| `Icon` | Obrazek z gry (`ui/...`) albo plik `.dds` z folderu moda. |
| `PortalPosition` | `last`, `first`, `after:<nazwa>` albo `before:<nazwa>`. |
| `Playset` | `Avengers`, `SpiderMan`, `Guardians`. Toy Box działa zawsze. |
| `ToolData`, `SkillData`, `DNA`, `DNAScript` | Pliki Lua z własnymi narzędziami, umiejętnościami i właściwościami. |
| `AssetDirectory` | Folder z plikami tylko dla tej postaci. |
| `ExportAssets` | `1` jednorazowo zapisuje model, tekstury i czytelne tabele postaci źródłowej w folderze `exported` moda. |
| `SkuId` | Numer figurki od 1000200 do 1999999, domyślnie wyliczany z `Name`. |
| `Gateway`, `Actor`, `BaseCharacter` | Nazwa wewnętrzna z początkiem `LCR_` i figurka z domyślnymi danymi menu. Zwykle zbędne. |

| Ustawienie w `[Character.Gameplay]` | Znaczenie |
| --- | --- |
| `Item`, `Prop`, `JumpMode`, `Powerup`, `Ability`, `Ability2` | Narzędzie startowe danej grupy. |
| `InventorySource` | Figurka albo zestaw, z którego postać bierze narzędzia, dźwięki i umiejętności. |
| `InventoryExclude`, `Tools` | Narzędzia do pominięcia i do dodania. |
| `SkillTree`, `Audio` | Inne drzewko umiejętności i inny bank dźwięków (obsługuje też zapis `projekt:grupa`, np. `TB_Modes:BRV_Bears`). |
| `AimOffset` | Trzy liczby: przesunięcie kamery przy celowaniu. |
| `PreloadActors`, `PreloadIncludes`, `PreloadFiles` | Dodatkowe zależności (`Audio\|...` obsługuje `.fev`, `projekt:grupa`, `.dlg` i `.fsb`). Zwykle zbędne. |

`[Character.Stats]` ustawia wartości początkowe, na przykład `health=250` albo `runspeed=7.5`. `[Character.Text]` dodaje własne teksty z kluczami `LCR_...`.

Polskie litery w `mod.ini` wymagają zapisu w UTF-16 LE („Unicode” w starszych edytorach) albo ANSI z polską stroną kodową. Windows nie odczytuje poprawnie plików INI w UTF-8.

### Pliki z danymi

- **`ToolData`** opisuje własne narzędzia w układzie tabel gry (`ToolSetTable`, `MunitionsTable`). Każdy wiersz ma nową nazwę z początkiem `LCR_`. `Copy='NAZWA'` zaczyna od wiersza z gry, a `Remove={'Pole'}` usuwa z kopii pola, na przykład blokadę `Lock`. Broń to łańcuch wierszy: `Tools`, `Actors`, `ToolType_Gun`, `Munition` i pocisk w `MunitionsTable`. [Przykłady](#tooldata).
- **`SkillData`** zmienia prywatną kopię drzewka (`ProgressionTable`). Używaj nazw z oryginalnego drzewka. Nie przestawiaj wpisów `BitMap`, gdy gracze już używają postaci, bo zmienią się ich wykupione umiejętności. [Przykład](#skilldata).
- **`DNA`** zmienia inne właściwości, a `Remove` usuwa ścieżki. [Przykład](#dna-changes).

Te pliki to same dane. Wywołania i wyrażenia są odrzucane. Zwykły skrypt można podać w `DNAScript`. W opisach z gry imię bohatera jest zamieniane na `DisplayName` dosłownie, więc odmienione formy zostają. Tam, gdzie to ważne, podaj własny tekst.

### Postacie spoza gry

W folderze `AssetDirectory` dostarczasz DNA, siatkę, materiały i tekstury w formatach gry na PC. Loader nie konwertuje FBX, OBJ, glTF ani plików z konsol. Układ folderu, minimalne DNA i zasady materiałów opisuje [część angielska](#characters-that-are-not-in-the-game).

Siatka musi mieć dwanaście stawów o dokładnie takich nazwach: `Cntrl_Hips`, `Cntrl_Head` oraz `Cntrl_Clavicle_`, `Cntrl_Elbow_`, `Cntrl_Hand_`, `Cntrl_Knee_` i `Cntrl_Ankle_`, każdy z końcówką `Left` i `Right`. To minimum. Najlepiej zbudować szkielet na podstawie rigu szablonu: te same nazwy, hierarchia, poza spoczynkowa i podobne proporcje.

Bez własnego pliku `.bent` animacje pochodzą z szablonu. Własny `.bent` z blokiem `Channels` szablonu zostaje uzupełniony o brakujące animacje.

### Zestawy fabularne

W Toy Boksie działa każda własna postać. W zestawach fabularnych najlepiej włączyć `[Gameplay] CharactersInAnyPlayset=1`. Bez tej opcji postać można wpisać do zestawu przez `Playset=`, ale tylko tam, gdzie należy jej szablon. Samochody automatycznie dostają oznaczenie `Cars`, żeby gra mogła stosować ograniczenia dla aut. Dla nich loader ignoruje ręczne `Playset`. W zestawach fabularnych użyj `CharactersInAnyPlayset=1`.

### Ograniczenia

- W samej grze nie potwierdzono jeszcze ruchów specjalnych, śmierci i odradzania, zapisu poziomu, zestawów fabularnych, postaci innych niż Zurg ani usunięcia moda z zapisu, w którym postać była używana. Zachowaj kopię zapisów.
- Kolejność próby: obrazek i nazwa w kolekcji, pojawienie się w Toy Boksie, ruch, atak i ruch specjalny, drzewko umiejętności, śmierć i odrodzenie, pojazdy, zestaw fabularny, a na końcu ponowne uruchomienie gry.
- Limit to 64 własne postacie. Każda wydłuża start o około 0,15 sekundy.
- Własne figurki nie liczą się w galerii kolekcji.
- Sekcje `[Tool]` i `[Audio]` z LiteralCraba dla 1.0 nie są obsługiwane.
- Nie dołączaj do moda plików gry.

[Back to README](../README.md)
