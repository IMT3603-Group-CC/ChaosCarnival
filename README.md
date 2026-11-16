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

## Chaos shop

Press **B** in a game using `ChaosCarnivalPlayerController` to open the native
shop; press **Esc** or the back button to close it. This shortcut currently
allows shopping anywhere. Players start with zero tickets; earn tickets or
add them through `TicketComponent` when testing.

| Item | Tickets | Effect definition |
| --- | ---: | --- |
| Confetti Cannon | 8 | Deal 2 damage |
| Spring-Loaded Surprise | 10 | Push a rival back 3 spaces |
| Ticket Tornado | 12 | Steal 6 tickets |
| Popcorn Mine | 7 | Trap dealing 2 damage |
| Glue Geyser | 14 | Trap skipping 1 turn |
| Runaway Rocket Skates | 9 | Gain 3 movement steps |
| Bubble of Trouble | 8 | Block 1 hit |
| Rigged Reel | 11 | Gain 1 movement reroll |

The catalog uses native item class defaults with stable object identities for
inventory replication, so no extra data assets are required. `ShopTile` exposes
the same eight entries through `AvailableItems`, including existing Blueprint
row field names. Existing `OpenShopInterface` Blueprint overrides still run;
call the parent implementation (single local player) or the owning player's
`Shop.OpenShop` to show the new menu. Multiplayer UI should be opened on the
buyer's client. Existing widget assets are not modified by this change.

Purchases run through the replicated controller shop component. The server
accepts catalog items only, ignores client-supplied prices, checks capacity
before spending, and refunds if delivery fails. The controller also supplies
an inventory and item-use component. Custom controllers must provide these
components themselves.

These are effect **definitions** using the existing weapon, trap and utility
schema. `ItemUseComponent.OnItemUsed` remains the integration point for gameplay
handlers; this shop change does not implement damage, trap spawning, movement,
shield or reroll handlers. Buying adds the selected definition to inventory.

Run the Unreal automation test `ChaosCarnival.Shop.CatalogAndTransactions`
for catalog size, valid purchases, tampered prices, stacking, full inventory,
invalid items and legacy shop purchase routing.
