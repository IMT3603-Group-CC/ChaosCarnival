# Chaos-Carnival

## Git setup

Install [Git LFS](https://git-lfs.com/) before cloning, then run these commands
from the repository to enable LFS and download binary assets:

```sh
git lfs install --local
git lfs pull
```

Unreal assets, maps, and common source art/media formats use LFS through
`.gitattributes`. Commit and push them normally.

Keep `Content`, `SourceArt`, `Config`, `Source`, project/plugin descriptors,
and platform resources in `Build` under version control. Generated engine
directories and IDE project files are ignored; regenerate project files from
`ChaosCarnival.uproject` after cloning.

## Continuous integration

The [CI workflow](.github/workflows/ci.yml) runs on GitHub-hosted Ubuntu runners
for pull requests, pushes to `main`, and manual runs from the Actions tab.
No Unreal installation, self-hosted runner, or repository secrets are required.

It checks:

- JSON syntax, including Unreal project/plugin descriptors and UTF-16 config files.
- Required game/editor target files and module build rules are tracked.
- Unresolved merge-conflict markers in tracked source, configuration, and documentation.
- Committed Git LFS pointers with `git lfs fsck --pointers HEAD`.
- GitHub Actions workflow syntax with actionlint 1.7.12.

Binary LFS assets are not downloaded. These checks do not verify that LFS objects
have been uploaded, compile C++, validate Blueprints, or run/package the game.
Unreal Engine 5.8 is required to add those checks later.

Run the repository checks locally with Python 3 and Git LFS installed:

```sh
python scripts/ci/check_repository.py
git lfs fsck --pointers HEAD
```

The Python check reads tracked files from your working tree; the LFS check
examines the committed `HEAD`. New files must be staged to be included in the
Python check. Once the workflow is pushed and has run, `Repository checks` can
be required in the branch protection rule for `main`.

## Packaging

Unreal Engine cannot build a Windows executable on a Mac, or a Mac app on
Windows. Linux builds can be made on Linux, or cross-compiled on Windows, but
not on a Mac. All builds use the same project settings, so a package made on
any machine includes the same maps and assets.

| Platform | Requirements | Command | Output |
| --- | --- | --- | --- |
| macOS | UE 5.8, Xcode | `scripts/package/package-mac.sh` | `Packaged/Shipping/Mac/ChaosCarnival.app` |
| Windows | UE 5.8, Visual Studio 2022 with *Game development with C++* | `scripts\package\package-windows.bat` (or double-click) | `Packaged\Shipping\Windows\ChaosCarnival.exe` |
| Linux (on Linux) | UE 5.8 for Linux | `UE_ROOT=/path/to/UE_5.8 scripts/package/package-linux.sh` | `Packaged/Shipping/Linux/ChaosCarnival.sh` |
| Linux (on Windows) | Windows requirements, Linux target support, Linux cross-compile toolchain | `scripts\package\package-linux-from-windows.bat` (or double-click) | `Packaged\Shipping\Linux\ChaosCarnival.sh` |

Pass `Development` as the first argument for a build with logging and the console.
Set `UE_ROOT` if the engine is not in the default Epic Games Launcher location
(on Linux the default is `~/UnrealEngine`).
Packaging from the editor (**Platforms → Windows/Mac/Linux → Package Project**) uses the
same settings.

To package for Linux on Windows:

1. In the Epic Games Launcher, open **UE 5.8 → Options** and tick **Linux**.
2. Install the Linux cross-compile toolchain listed for UE 5.8 on Epic's
   *Linux Development Requirements* page. The installer sets
   `LINUX_MULTIARCH_ROOT`; open a new terminal so it is picked up.
3. Run `scripts\package\package-linux-from-windows.bat`.

The Linux build needs a GPU and driver with Vulkan (Shader Model 6). Start it with
`./ChaosCarnival.sh`. Use a `.tar.gz` to share a build made on Linux, because it
keeps the files executable. A build made on Windows has no executable flags, so
after unpacking it on Linux, run
`chmod +x ChaosCarnival.sh ChaosCarnival/Binaries/Linux/ChaosCarnival*` once.
Unreal has no microphone support on Linux, so the microphone minigames get no
microphone input there.

The Windows package includes the Unreal prerequisites installer (Visual C++
runtime, DirectX). On first launch Windows asks for firewall access: allow it
on private networks to host or join LAN games. Microphone minigames need
microphone access for desktop apps to be on in Windows privacy settings.

To give the Windows build an icon, set **Project Settings → Platforms → Windows
→ Game Icon** and commit the generated `Build/Windows/Application.ico`.

## Online play

LAN games work without setup. To play with friends in other homes, run the
[ChaosCarnival-Server](https://github.com/IMT3603-Group-CC/ChaosCarnival-Server)
with Docker, then set its address in **Project Settings → Game → Chaos
Carnival → Multiplayer → Online Server Address** (`OnlineServerAddress` in
`Config/DefaultGame.ini`). The server lists games and relays their traffic, so
no player has to open ports. The hosting player's PC still runs the game.

The main menu's **Multiplayer** button opens the multiplayer screen with LAN
games (`ShowLanMenu`). An **Online** button calling the online subsystem's
`ShowOnlineMenu` opens the same screen with Host, Refresh and the game list
using the server. An optional CheckBox named `OnlineToggle` in `WBP_LanMenu`
lets players switch on the screen itself. Join by address always connects
directly. For testing, use the console commands
`online.host`, `online.find` and `online.join <n>`, and start the game with
`-OnlineServer=host[:port]` to use another server. Only builds with the same
**Project Version** see each other's games.

## Chaos shop

Landing on a brown shop tile (a `BP_Tile` with the `ShopTile` tag) opens the
native shop for that player. The turn waits while the shop is open. Press **Esc**
or the back button to close it, and the turn passes to the next player 2 seconds
later (`AutoEndTurnDelay` on the `TurnManager`), as after any other tile. In
non-shipping builds **B** opens the shop anywhere for testing.
Players start with zero tickets. Minigames pay 10, 5, 3 and 1 tickets for first
to fourth place, and ticket tiles give or take 3. When testing, add tickets
through `TicketComponent`.

| Item | Tickets | Effect |
| --- | ---: | --- |
| Confetti Cannon | 8 | Deal 25 damage to a rival |
| Spring-Loaded Surprise | 10 | Push a rival back 5 spaces |
| Ticket Tornado | 12 | Steal 15 tickets from a rival |
| Popcorn Mine | 7 | Trap dealing 25 damage |
| Glue Geyser | 14 | Trap making its victim skip 2 turns |
| Runaway Rocket Skates | 9 | Gain 5 movement steps this turn |
| Bubble of Trouble | 8 | Block the next weapon or trap hit |
| Rigged Reel | 11 | Spin the slot machine again up to 2 times this turn |
| Chaos Juice | 8 | Get 25 health back, up to the maximum |

Players have 100 health (**Project Settings → Game → Chaos Carnival → Max
Health**). A player who drops to 0 is knocked out of the match, so four hits
from the Confetti Cannon or Popcorn Mine take out a player at full health. The
values and descriptions are in `Source/ChaosCarnival/Shop/ChaosShopCatalog.cpp`.

Knocked-out players still watch the minigames, through the camera of a player
who is in them. So do players who join after the first turn and players who
sit a minigame out.

### Using items

At the start of their turn, before spinning, the active player can use one item
from their inventory or spin straight away. **Use item** is greyed out when the
inventory is empty. The server checks every use:

- **Weapons** hit a rival who is still in the match.
- **Traps** are left on the tile the player stands on, one trap per tile. The
  first rival to land there sets it off. A player's own trap doesn't hit them
  and stays where it is.
- **Utility items** help the player who uses them. The Bubble of Trouble lasts
  until it has blocked a hit. Chaos Juice can't be used at full health.

Every effect is shown to all players in the sabotage feed at the top of the
screen. The `TurnManager` applies the effects (`TurnManagerItemEffects.cpp`).
`ItemUseComponent.OnItemUsed` still fires for every use, for other systems that
want to react.

The catalog uses native item class defaults with stable object identities for
inventory replication, so no extra data assets are required. `ShopTile` exposes
the same nine entries through `AvailableItems`, including existing Blueprint
row field names. `OpenShopInterface` opens the shop for the local player and
`OpenShopFor` for a given player, on their own machine. `PurchaseItem` buys on
the server, or asks the server when called on the buyer's client. The old
`BP_ShopTile`, `WBP_ShopMenu` and `WBP_ShopItem` assets are kept but are not
used on the board.

Purchases run through the replicated controller shop component. The server
accepts catalog items only, ignores client-supplied prices, checks capacity
before spending, and refunds if delivery fails. The controller also supplies
an inventory and item-use component. Custom controllers must provide these
components themselves.

Run the Unreal automation test `ChaosCarnival.Shop.CatalogAndTransactions`
for catalog size, valid purchases, tampered prices, stacking, full inventory,
invalid items and legacy shop purchase routing. The `ChaosCarnival.Items` tests
cover using items and every effect: `UseInventoryItem`, `WeaponEffects`,
`WeaponKnockout`, `TrapEffects`, `UtilityEffects`, `HealEffect` and
`SabotageFeedback`.
