# HUD panels

Interactive HUD panels (ActionUI, InventoryUI, PathDecisionUI, ShopUI, ...) are separate widgets.
`AChaosCarnivalHUD` creates them from the project settings and adds them on top of the player cards.

**Rule: never edit `WBP_CarnivalHud` to add a panel.** It is a binary asset that can't be merged, and
its root is Hit-Test Invisible, so nothing inside it can be clicked anyway.

## Making a panel

1. Create a Widget Blueprint whose parent class is `HudPanelWidget` (or a C++ subclass of it).
   Put it in `content/UI/HUD/Panels/<Name>/`, for example `content/UI/HUD/Panels/Shop/WBP_ShopPanel`.
2. Make the root a **Canvas Panel** with Visibility **Not Hit-Testable (Self Only)**.
   The panel covers the whole screen and places its own content. With this setting only the content
   catches clicks, so the game and the other panels still get clicks outside it.
   Buttons and other content that should be clickable keep Visibility **Visible**.
3. In the Class Defaults, set:
   - `Takes Mouse Input` (default on): showing the panel shows the cursor.
   - `Start Visible` (default off): show the panel as soon as it is created.
4. Register it in **Project Settings > Game > Chaos Carnival > HUD | Panels** (Action, Inventory,
   Path Decision or Shop Panel Class). The setting is saved to `Config/DefaultGame.ini` under
   `[/Script/ChaosCarnival.ChaosCarnivalSettings]`, so commit that file with the panel.
   A slot left empty means that panel is not created.

## Showing and hiding

- The HUD creates each panel once, **collapsed**, at Z-order 10. The panel decides when to appear.
- Call `Show Panel` and `Hide Panel`, not `Set Visibility`. Calling either one twice does nothing the second time.
  `On Panel Shown` and `On Panel Hidden` fire after each change.
- While at least one panel with `Takes Mouse Input` is shown, the PlayerController switches to
  Game and UI input and shows the cursor. When the last one hides, it goes back to Game Only without a cursor.
  Keyboard input still reaches the game (e.g. keys 1-9 for path choice).
  This goes through `AChaosCarnivalPlayerController::AddUIInputRequest` and `RemoveUIInputRequest`.
  Use those for other widgets too, instead of calling Set Input Mode yourself.

## Reacting to the turn

The turn state replicates through `AChaosCarnivalGameState` (phase, active player index, round).
Override the **On Turn State Changed** event (`NativeOnTurnStateChanged` in C++, call Super).
It fires on every change. It also fires once when the panel starts, as soon as the game state and
your PlayerState have arrived on this machine.

Useful getters on every panel:

| Node | Returns |
|---|---|
| `Get Turn Phase`, `Get Active Player Index`, `Get Round Number` | current turn state |
| `Is Local Players Turn` | true if it is this machine's player's turn |
| `Get Local Board Player Index` | this player's turn index (-1 if not on the board) |
| `Get Local Chaos Player State`, `Get Chaos Player Controller`, `Get Chaos Game State` | the owning objects |

Example (Blueprint): `On Turn State Changed`, then if `Is Local Players Turn` AND `Phase == Item Choice`,
call `Show Panel`; otherwise call `Hide Panel`.

## Reaching other panels

`ChaosCarnivalHUD` → `Find Panel By Class` (Blueprint) or `GetPanel<T>()` (C++), for example
to refresh the inventory after buying something in the shop. Get the HUD with `Get Owning Player` → `Get HUD`.
