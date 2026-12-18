# Second party re-check, TLA eight members (2026-12-18)

State `tla.party8` (7700): state1 + all eight joined (joined bits and order
poked; records as the game filled them). Order 0x02000458 = 04 05 06 07 |
00 01 02 03: Felix, Jenna, Sheba, Piers in front, Isaac's four in reserve.

## 1. Who is shown

| where | members |
|---|---|
| party panel (`[party]` log) | Felix Lv5 77/77 27/27, Jenna Lv5 65/65 43/43, Sheba Lv5 50/50 60/60, Piers Lv18 179/179 65/65; standby 1/0/0/0 |
| the game's "Whose item?" / "Which Psynergy?" heads | Felix, Jenna, Sheba, Piers |

The game's field menus offer the front four only; the panel shows the same
four. The reserve has no field menu in the game, so none on the panel.

## 2. Member pages (panel taps at 7720.., `[items]` log) vs the game

| member | panel | game |
|---|---|---|
| Felix / Jenna / Sheba | items, equipment, stats and Psynergy as on 12-07 (`tla.state2`) | unchanged records |
| Piers items | Battle Mace E, Chain Mail E, Iron Shield E, Bronze Helm E, Herb, Antidote, Elixir | same seven icons, E on the first four; list view names the same |
| Piers equipment | Battle Mace / Bronze Helm / Iron Shield / Chain Mail; Lv 18, Atk 129, Def 95, Agi 63, Luck 3 | Lv 18, Attack 129, Defense 95, Agility 63 (item list side box) |
| Piers Psynergy | Frost 5, Ply 4, Ply Well 8, Cure Poison 2, Douse 5 | same five, same PP, one page |

Game screens from the mirror: A (main menu), Right ×2, A ("Whose item?"),
Right ×3 (Piers), A (his list); Psynergy: A, A, Right ×3, A. Panel: tap row
y 150/315/465/615, tabs at (420,40) / (636,40), Back (930,40).

Equipment slots follow the item types (weapon 1, head 4, shield 3, chest 2);
the hold-R "View equipment" screen was not shot for Piers.

## 3. Result

No mismatch; no change. Record index = hero id from the order bytes, which
holds for ids 4–7 (Piers is id 7, the first member past the 12-07 three).

## 4. Open

- TBS second party (Mia joins): not run; `tbs.party4` holds four members,
  not a reserve. TBS has no reserve.
