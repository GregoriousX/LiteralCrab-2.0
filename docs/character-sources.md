# Source characters

These names can be used as `Source` in a [custom character](custom-characters.md). The list was made from the files of the Windows Gold Edition: LiteralCrab accepts the skeleton of every model here. Only Zurg has been played in the game so far, so treat the others as candidates.

The closest template is the playable figure whose skeleton matches best. LiteralCrab may choose another one that shares more animations. "Loose fit" means that even the best match differs noticeably, so check hands and feet.

## Test status

| Source | Evidence | Still to check |
| --- | --- | --- |
| `av_zurg` | Played in Toy Box | Repaint, special move, revival and saved level |
| `av_cars_finn` | Registered and listed in a game log | Driving, weapons, damage, swapping and monster truck pickup |
| Other cars below | Loader tests | Handling and template parts in the game |
| Other two-legged sources | Skeleton checks | Animation fit, tools and mission behavior |

See the [car manifest](custom-characters.md#step-2-choose-where-it-comes-from). A matching skeleton alone cannot confirm gameplay.

## Mission givers

| `Source` | Character | Closest template |
| --- | --- | --- |
| `avg_captainmarvelmg` | Captain Marvel | `AVG_BlackWidow` |
| `avg_nickfurymg` | Nick Fury, Avengers look | `GOG_Yondu` |
| `avg_sifmg` | Sif | `AVG_BlackWidow` |
| `avg_waspmg` | Wasp | `MAL_Maleficent` |
| `gog_collectormg` | The Collector | `SPD_Nova` |
| `gog_yondumg` | Yondu | `GOG_Yondu` |
| `spd_blackcatmg` | Black Cat | `AVG_BlackWidow` |
| `spd_lukecagemg` | Luke Cage | `AVG_CaptainAmerica` |
| `spd_whitetigermg` | White Tiger | `AL_Jasmine` |
| `inc_edna` | Edna Mode | `WR_Vanellope` (loose fit) |
| `inc_mirage` | Mirage | `AV_ElastiGirl` |
| `inc_rickdicker` | Rick Dicker | `AVG_CaptainAmerica` (loose fit) |
| `mu_doncarlton` | Don Carlton | `WR_Ralph` (loose fit) |
| `pir_gibbs` | Gibbs | `AV_Dash` (loose fit) |
| `pir_pintel` | Pintel | `PNF_Perry` (loose fit) |
| `pir_ragetti` | Ragetti | `BHS_Hiro` |
| `pir_tia_dalma` | Tia Dalma | `AV_Woody` |
| `lr_red_herrington` | Red Harrington | `AV_ElastiGirl` |
| `lr_sheriff` | Sheriff | `LR_LoneRanger` |
| `lr_train_engineer` | Train engineer | `AV_MrIncredible` |

## Hidden, unfinished and special versions

| `Source` | Character | Closest template |
| --- | --- | --- |
| `av_zurg` | Zurg | `AV_Buzz` (played in the game) |
| `av_sparkman` | Spark, from the introduction | `AL_Aladdin` |
| `avg_captainmarvel` | Captain Marvel | `AVG_BlackWidow` |
| `avg_antman` | Ant-Man | `GOG_Yondu` |
| `avg_wasp` | Wasp | `MAL_Maleficent` |
| `avg_ironpatriot` | Iron Patriot | `AVG_CaptainAmerica` |
| `avg_wintersoldier` | Winter Soldier | `AVG_CaptainAmerica` |
| `trn_clu` | Clu | `AVG_Hawkeye` |
| `spd_mysterionpc` | Mysterio | `AVG_CaptainAmerica` |
| `spd_npc_greengoblin` | Green Goblin, enemy version | `SPD_GreenGoblin` |
| `avg_npc_loki` | Loki, enemy version | `AVG_Loki` |

Ferb has no actor name. Use his file instead: `Source=characters/pnf_ferb.dnax`, with `Template=PNF_Phineas`.

## Enemies and guards

They keep their looks and voice. Their attacks are replaced by the template's.

| `Source` | Character | Closest template |
| --- | --- | --- |
| `avg_fg_grunti` | Frost Giants, small | `AVG_CaptainAmerica` |
| `avg_fg_meleei` | Frost Giants, medium | `AV_MrIncredible` |
| `avg_fg_tankmelee` | Frost Giants, large | `AVG_Hulk` |
| `avg_eim` | Ice monster | `SPD_Venom` (loose fit) |
| `gog_grunt_melee` | Guardians enemy, melee | `AVG_CaptainAmerica` |
| `gog_grunt_ranged` | Guardians enemy, ranged | `AVG_CaptainAmerica` |
| `gog_grunt_elite` | Guardians enemy, elite | `AVG_CaptainAmerica` |
| `gog_tank` | Guardians enemy, large | `AVG_Hulk` |
| `spd_sym_grunt_ranged` | Symbiote | `AVG_CaptainAmerica` |
| `spd_sym_grunt_block` | Symbiote, medium | `AVG_CaptainAmerica` |
| `spd_sym_grunt_dodge` | Symbiote, large | `AVG_CaptainAmerica` |
| `cowboy_1` | Cowboy, first look | `AV_MrIncredible` |
| `cowboy_2` | Cowboy, second look | `AV_MrIncredible` |
| `cowboy_3` | Cowboy, third look | `PNF_Perry` (loose fit) |
| `spiritwarrior` | Spirit warrior | `LR_Tonto` |
| `tangledguard` | Palace guard | `LR_LoneRanger` |
| `tangledguardmelee` | Palace guard, second look | `LR_LoneRanger` |
| `aladdinguard` | Guard from Aladdin | `AV_MrIncredible` |
| `rhinoguard` | Rhino guard | `AV_MrIncredible` |
| `maccus` | Maccus | `AV_MrIncredible` |
| `clam` | Pirate crew, clam | `AV_MrIncredible` |
| `driftwood` | Pirate crew, driftwood | `LR_LoneRanger` |
| `turtle` | Pirate crew, turtle | `PNF_Perry` (loose fit) |
| `brv_be_shielded` | Bear warrior | `AV_MrIncredible` (loose fit) |
| `brv_be_tank` | Bear, large | `AVG_Hulk` |

## Cars

These cars have a model, controls, a voice and a picture, but the game never finished them. They get their skill tree, weapons and broken pieces from the template, `AV_Holly` unless you choose `AV_McQueen`, `AV_Mater` or `AV_Cars_Francesco`. No car has been played in the game this way yet.

| `Source` | Car |
| --- | --- |
| `av_cars_finn` | Finn McMissile |
| `av_cars_luigi` | Luigi |
| `av_cars_ramone` | Ramone |
| `av_cars_flo` | Flo |
| `av_fillmore` | Fillmore |
| `av_cars_chickhicks` | Chick Hicks |
| `av_cars_king` | The King |
| `av_cars_carla` | Carla |
| `av_cars_shu` | Shu |

A car keeps its own model and animations. Cars have no tools, so `Item`, `Prop`, `ToolData` and the other tool settings do nothing.

## Playable figures

Every playable two-legged figure and car can be a source too, for example to give it other tools or a new look. Use its name from the [template list](custom-characters-reference.md#character-settings), such as `gog_yondu` or `avg_thor`.

## What does not work

Vehicles that you drive, mission giver cars, robots, animals and the round townspeople. The log then says `only cars that have player controls and two-legged characters with the player skeleton can be converted`.

## Polski

W Toy Boksie sprawdzono Zurga. Kolor stroju, ruch specjalny, odrodzenie i zapis poziomu czekają na test. Log potwierdza rejestrację Finna w kolekcji. Trzeba jeszcze sprawdzić jazdę, broń, zniszczenie, zmianę postaci i przemianę w monster trucka. Pozostałe źródła wymagają sprawdzenia w grze.

To nazwy, które można wpisać w `Source` [własnej postaci](custom-characters.md#polski). LiteralCrab akceptuje szkielet każdego z tych modeli, ale w grze sprawdzono dotąd tylko Zurga. Kolumna „Closest template” podaje grywalną figurkę o najbliższym szkielecie, a „loose fit” oznacza, że dopasowanie jest luźne. Źródłem może być też każda grywalna figurka.

Samochody z tabeli „Cars” mają w grze model, sterowanie, głos i obrazek, ale nie zostały ukończone. Drzewko umiejętności, broń i części dostają od szablonu, domyślnie od Holley (`AV_Holly`). Nie mają narzędzi, więc `Item` czy `ToolData` nic im nie zmienią. Nie sprawdzono ich jeszcze w grze.

Nie zadziałają pojazdy, do których się wsiada, samochody zleceniodawcy, roboty, zwierzęta i okrągli mieszkańcy miasteczka.

[Back to the guide](custom-characters.md)
