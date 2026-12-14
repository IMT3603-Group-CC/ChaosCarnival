# Chaos Carnival - Game Design Document

| Project | Details |
| --- | --- |
| Team | IMT3603 Group CC |
| Members | msmadhun (Bear), frikkb (Rabbit), eyobmb (Cat), arpitsa (Wolf), bihoie (Puppy), simengud (Owl) |
| Engine and platform | Unreal Engine 5.8 for desktop PC, with packaging scripts for Windows, macOS and Linux |
| Multiplayer | 2 to 4 players over LAN or online. One player hosts. |
| Match length | 10 rounds by default. The host can also choose 15 or 20. |

## Changelog

| Version | Date | Change | Author |
| --- | --- | --- | --- |
| v0.2 | 2026-12-13 | Recorded the 12 design decisions for the island, lobby, match rules and game content. Added examples of team contributions and a playtest plan. | msmadhun |
| v0.1 | 2026-09-04 | First draft of the game concept. | msmadhun |

## 1. Game overview

### 1.1 Hook

In Chaos Carnival, players spin a slot machine to move around a carnival island. They collect Joker Cards and spend Tickets on items to help themselves or sabotage their rivals. Each round ends with a minigame and another chance to win a card.

Say the reels land on 1, 2, 3 and 7 while Gallowgrin is chasing you. Do you move three spaces to the shop and buy a shield for next turn, or go seven spaces to a rescue tile and end the hunt for everyone?

The last player standing wins. If several players survive the final round, whoever has the most Joker Cards wins. Ties go to the player with more health, then to the one with more Tickets. If all three totals match, the players share first place.

### 1.2 Design pillars

| Pillar | How it shapes play |
| --- | --- |
| Chance and choice | The spin decides which distances are available. Players can check the map before choosing how far to go and which route to take. |
| Player sabotage | A rival can steal the Tickets someone saved for the shop, push them away from a Joker or trap a busy route. A shield can block any of these tricks. |
| Variety | The board rewards planning. The five minigames test aim, speed, timing, balance and voice control. |

### 1.3 Core loop

```
flowchart TD
    A[Next eligible player] --> B[Use up to one item or go straight to Spin]
    B --> C[Spin four reels and choose a distance]
    C --> D[Follow the route and choose at forks]
    D --> E[Resolve trap, monsters and landing effect]
    E --> F{More turns this round?}
    F -->|Yes| A
    F -->|No| G[Play the round minigame if eligible and award prizes]
    G --> H{Final round?}
    H -->|No| I[Advance the round and update blocked paths]
    I --> A
    H -->|Yes| J[Cannon show and standings]
    B -->|Last player standing| J
    E -->|Last player standing| J
```

Characters move automatically and stop for directions at forks. The turn stays open while a player makes a choice or visits the shop. Pending monster attacks finish before the next turn starts.

Players take turns in board order. Anyone who is out, suspended or due to miss a turn sits it out. The final round’s minigame still counts towards the result.

The host sets the number of rounds. Match length also depends on player count, time spent on decisions and ready checks, and early eliminations.

### 1.4 Audience and genre

Chaos Carnival is a multiplayer party game for friends who enjoy competitive board games and short skill challenges. *Mario Party* inspired the mix of board turns and shared minigames. *Pummel Party* inspired the use of weapons and traps to sabotage rivals.

### 1.5 Look, feel and tone

The carnival sits on a forested island. The slot machine spins at the start of each move. A tent curtain closes between games, and the match ends with a human cannonball show. Even a bad turn can get a laugh when an anvil drops on a player. Whoever gets hit should know what caused it and how much it cost.

### 1.6 Scope and priorities

Section 11 covers the playtests planned for the current build.

| MoSCoW priority | Feature | Current scope |
| --- | --- | --- |
| Must | Multiplayer board and movement | Players join a lobby, spin four reels and use the map to choose a route. |
| Must | Tickets, shopping and sabotage | The shop sells nine items. Players can stack duplicates, set traps, block hits, deal damage and heal. |
| Must | Joker Cards and victory | Players earn cards from pickups, jackpots and round rewards. Eliminations affect the final standings. |
| Must | Minigames and random events | Minigames rotate each round. Landing on certain tiles can wake a monster or drop an anvil. |
| Should | Multiple items and minigames | Three weapons, two traps, four utilities and five games in rotation. |
| Could | Shortcuts and additional boards | The island has one compulsory portal. There are no paid shortcuts or other playable boards. |
| Won’t | Campaign, open world, real-money economy, permanent progression or a large content library | Outside the scope of this release. |

## 2. Gameplay and mechanics

### 2.1 Player actions

Everyone starts on the same tile with 100 HP, 0 Tickets and 0 Joker Cards. Before spinning, the active player can check the map and use one item. They can also strike a nearby Gallowgrin during item choice. After spinning, they choose a distance and a route. See section 7 for controls.

### 2.2 Movement reel

Each of the four reels spins independently with the same odds. The player picks one of the displayed values. Sometimes the shortest move is the one that gets them where they want to go.

| Symbol | Spaces | Weight out of 40 | Chance per reel |
| --- | ---: | ---: | ---: |
| Apple | 1 | 10 | 25% |
| Lemon | 2 | 9 | 22.5% |
| Strawberry | 3 | 8 | 20% |
| Grape | 4 | 6 | 15% |
| Watermelon | 5 | 4 | 10% |
| Clover | 6 | 2 | 5% |
| Seven | 7 | 1 | 2.5% |

- If exactly three symbols match, the player can move any distance from 1 to 10 spaces.
- Four of a kind awards 2 Joker Cards immediately. The player still moves the distance shown on the reels.
- Rigged Reel lets the player spin again up to twice. Each new spin replaces the previous result, so they can’t go back to an earlier roll.
- Runaway Rocket Skates add 5 spaces after the player chooses a distance. With three of a kind, the player can move up to 15 spaces in a single spin.

In the opening example, Apple, Lemon, Strawberry and Seven give a choice of 1, 2, 3 or 7 spaces. Strawberry takes the player to the shop three spaces away, safely past any trap on the second space.

### 2.3 Board movement and landing order

Paths run one way. At a fork, left and right depend on the direction the character arrived from. After choosing a route, the player uses the rest of their steps. The west portal takes them to the east exit in the same step. If they stop there, the exit tile takes effect.

Most tile effects require an exact landing. Rescue tiles also work when a player passes through. Once movement stops, the game follows this order.

1. A rival’s trap goes off first. If it knocks the player out, their turn ends.
2. The game checks whether the tile wakes a monster. Monsters act in order, starting with the newest. If a monster launches the player away, the original tile has no further effect.
3. If the player is still there, the tile takes effect. The game waits for shopping, a swap decision or an anvil impact to finish.
4. The turn normally ends after two seconds. Any pending monster attacks finish before the next player takes over.

| Space | Effect |
| --- | --- |
| Blue / red | Blue gives 3 Tickets. Red takes up to 3, so the balance never drops below zero. |
| Shop | The player can keep buying items until they close the shop. Everyone else waits. |
| Joker | Landing on the active tile earns 1 Joker Card. The game then picks one of the other three sites at random. |
| Swap | Trade places with a rival who is still in the match and on a different tile. Neither player gets a second landing reward. |
| Anvil | An anvil has a 50% chance to fall and deal 20 damage. A shield blocks the hit. |
| Suspension | Sit out the whole next round, including the minigame. This has no effect in the final round. |
| Monster activation | The game tries to wake one of the three monsters in section 2.5. Several can be on the board at once. |
| Rescue | Defeat every Gallowgrin on the board. The shield symbol goes dark when the last one is gone. |

### 2.4 Tickets, inventory and the Chaos Shop

Players earn Tickets on blue tiles and in minigames. They can also steal them from rivals. Spending Tickets buys an advantage now, while saving them could break a tie at the end of the match. The shop doesn’t sell Joker Cards.

| Item | Type | Tickets | Effect |
| --- | --- | ---: | --- |
| Confetti Cannon | Weapon | 8 | Deal 25 damage to a rival. |
| Spring-Loaded Surprise | Weapon | 10 | Push a rival back up to 5 spaces, stopping at Start. Where paths meet, the game picks an incoming path at random. |
| Ticket Tornado | Weapon | 12 | Steal up to 15 Tickets from a rival. |
| Popcorn Mine | Trap | 7 | Deal 25 damage to the first rival who lands here. |
| Glue Geyser | Trap | 14 | The first rival to land here skips their next 2 board turns. They can still play minigames. |
| Runaway Rocket Skates | Utility | 9 | Add 5 steps to this turn’s move. |
| Bubble of Trouble | Utility | 8 | Gain one shield charge. It lasts until it blocks a hit from a weapon, trap or anvil. |
| Rigged Reel | Utility | 11 | Spin again up to 2 times this turn. |
| Chaos Juice | Utility | 8 | Restore up to 25 HP without going over 100. Players at full health can’t use it. |

Identical items stack, with no limit on the number of stacks by default. Each successful use consumes one copy.

Weapons can target any rival still in the match, regardless of distance. Utilities affect the player who uses them. Players set traps on their own tile, one per tile. The owner can land there without setting off the trap.

### 2.5 Random events and monster encounters

When a player lands on an activation tile, each monster has a one-in-three chance of being picked first. If it can’t spawn, the game tries the other types in random order, once each. If none can spawn, a message appears in the feed and play continues.

| Monster | What it does | How the encounter ends |
| --- | --- | --- |
| Gallowgrin | Chases whoever woke it, moving up to 3 spaces at a time. A bite costs 10 HP even through a shield. It must wait two landings between bites. | Each hunter has 30 HP. During item choice, players on the same or an adjacent tile can strike it for 10 damage. Each player gets one strike per hunter per round. A rescue tile defeats all hunters. |
| Knellmare | Charges whoever woke it and launches them to a random empty tile up to 12 spaces ahead. It skips activation tiles and the portal entrance. | The launch costs no HP. Knellmare leaves after the launch or if it loses its route or can’t find a landing spot. |
| Thornmantle | Randomly picks a branch it can safely block, forcing players to take another route. | The branch reopens after the rest of the current round and 2 more full rounds. |

The three monsters grew out of the original Monster Hunt idea. Squall, Double Tickets, First-Place Hunting and Danger Spots were early proposals that aren’t in the current game.

### 2.6 Minigame rewards and Joker Cards

The server draws a random eligible game and takes it out of the rotation until the list runs out. It then refills the list. Each participant reads the instructions and selects Ready before play begins. See section 5 for individual games.

| Placement | Tickets | Joker Cards |
| --- | ---: | ---: |
| 1st | 10 | 1 |
| 2nd | 5 | 0 |
| 3rd | 3 | 0 |
| 4th | 1 | 0 |

Players who tie get the same place and the full prize for it. If two players tie for first, each gets 10 Tickets and a Joker Card. The next player comes third. Crack the Safe ranks players separately and awards no prizes if nobody opens a safe.

If suspensions leave just one player eligible for the minigame, that player gets 1 Joker Card and no Tickets without having to play. If everyone is suspended, the round ends without prizes.

On the board, players can also earn cards by landing on the active Joker tile (+1) or rolling four of a kind (+2).

### 2.7 Elimination, spectators and victory

At 0 HP, a player is out for the rest of the match. There’s no revival. Anyone who leaves also drops out of turn order. The last player standing wins immediately, regardless of card count.

Eliminated players, suspended players and anyone who joins late as a spectator watch minigames through another player’s camera. They don’t need to select Ready and earn no prizes while watching. Suspended players return after the round they missed.

After the final round, survivors rank above eliminated players. Within each group, the game compares Joker Cards first, then HP, then Tickets. Higher totals win. Players tied on all three share their place, even first. Board order only affects how tied players appear on screen. Players who joined solely to watch stay off the scoreboard.

## 3. Screen flow and game states

```
flowchart TD
    A[Main menu] --> B[LAN or Online]
    A --> C[Tutorial, settings or credits]
    C --> A
    B --> D[Host or join a session]
    D --> E[Lobby]
    E -->|Host starts| F[Island board]
    F -->|Round complete| G[Curtain and ready screen]
    G --> H[Minigame]
    H --> I[Placements and prizes]
    I -->|More rounds| F
    I -->|Final round| J[Cannon show]
    F -->|Last player standing| J
    J --> K[Match standings]
    K -->|Back to Main Menu| A
    F --> L[Pause menu]
    L -->|Resume| F
    L -->|Leave| A
```

Players enter a display name and can then host a game, refresh the session list or join a game from the list. Entering an address connects them directly. Each player chooses a character on their own lobby platform. Only the host can change the round count or start the match. The first turn begins once everyone has registered on the board.

Players stay on the board while they check the map, pick a reel value or route, choose a target, swap places or shop. A tent curtain closes as they enter and leave each minigame. After the cannon show, players can check the final standings and return to the main menu.

## 4. Setting and characters

### 4.1 Premise

The players are carnival performers competing on a dangerous island midway. Their rivalries and narrow escapes during the match make up the story. There’s no separate campaign.

### 4.2 World

Paths from Start branch towards the inner and outer rings, the central stairs and the upper terrace circuit. A one-way portal connects the western approach to the eastern return. When players circle back, they may find a trap someone left several turns earlier.

### 4.3 Cast

The lobby randomly assigns each player an available character. Players can switch to anyone still free. The choices are Jinx the jester, Baron the ringmaster, Vesper the fortune teller and Patches the rabbit. Each has a different model, portrait and animations. Character choice has no effect on gameplay.

Simen, Bjørn, Frikk and Arpit also appear as secret characters. A player can unlock them in the lobby by entering ↑ ↑ ↓ ↓ ← → ← → on the arrow keys or D-pad. The lobby never picks them at random.

## 5. Levels and playable content

### 5.1 Island board

Players can reach 131 of the 132 tiles on the [island map](content/FAB/Maps/RPGTinyFantasyForest/MP_Island.umap), including Start. With all routes open, there are four two-way forks and one three-way fork.

| Tile assignment | Count |
| --- | ---: |
| Start | 1 |
| Blue Ticket | 46 |
| Red Ticket | 45 |
| Anvil | 8 |
| Suspension | 8 |
| Monster activation | 6 |
| Rescue | 5 |
| Shop | 4 |
| Swap | 4 |
| Joker candidate | 4 |
| **Connected total** | **131** |

The portal entrance counts as one of the 46 blue tiles and the exit as one of the 45 red tiles. Players travel straight through the entrance, so they miss its Ticket reward.

One untagged tile, `Tile_EastPortalReturn_23_SouthEast_Slope`, has no paths leading in or out. It doesn’t count towards the connected total.

### 5.2 Active minigame rotation

| Game | Objective and scoring | Controls |
| --- | --- | --- |
| Duck Shooting | Score the most points in 30 seconds. Everyone shares the same targets, which reappear after a hit. Regular ducks are worth 1 point and golden ducks 3. Three misses in a row cost 1 point. | Aim with the mouse and left-click to shoot. |
| High Striker | After GO, the first player to reach 100 presses rings the bell and wins. If nobody rings it within 30 seconds, the highest ball wins. | Tap Space or click the left mouse button repeatedly. |
| Shrinking Carousel | Shove rivals off the spinning platform as the outer rings fall away one by one. Players rank by how long they stay on, up to 60 seconds. | Move with WASD or the left stick. Shove with Space, left-click or the bottom gamepad face button. |
| Scream Coaster | At full volume, players earn 100 points per second downhill and 25 on flat track, but lose 40 uphill. Quieter sounds count for less. The highest score at the finish wins. | Scream into the microphone on drops and stay quiet on climbs. |
| Crack the Safe | Open three locks in 60 seconds. Turn right, left, then right and confirm at the loudest click. Each miss costs 3 seconds. First to open wins. The others rank by locks opened, then by who reached that stage first. Station order breaks any remaining tie. | Turn with A/D or the left/right arrows. Press Enter to confirm. |

On the island, minigames start at the end of a round. The turn system can also start one when a player lands on a tile, though the island has no tiles tagged `MinigameTile`.

### 5.3 Supporting levels

The main menu, multiplayer lobby, tutorial cinema and cannon show each have their own map. The [packaging configuration](Config/DefaultGame.ini) includes all four alongside the island and minigames.

## 6. Interface

| Moment | What players see |
| --- | --- |
| Board turn | Player cards show names, portraits, HP in numbers and as a bar, Tickets and Joker Cards. An arrow marks whose turn it is and a stamp shows who’s out. The round counter shows the current round and total. |
| Item choice | Spin is always available during item choice. Use Item shows held items and valid targets. It’s disabled when the inventory is empty. |
| Reel and route selection | The reel panel shows possible moves, any jackpot or reroll options and the distance to the next shop. Direction buttons appear at forks. |
| Map | Players can zoom in and out of an overhead view. Reel choices disappear while the map is open and return when it closes. |
| Shop and sabotage | The shop shows item icons, descriptions, prices and the outcome of each purchase. Everyone sees item hits, turn penalties and monster events in the shared feed. |
| Minigame | The ready screen shows a preview, the objective, controls and how many players are ready. Each game has its own display during play. The results screen shows placements and prizes. |
| Match end | The cannon show leads into the final standings, with each player’s place and resource totals. |

## 7. Controls and accessibility

| Input | Board or menu action |
| --- | --- |
| Mouse and left-click | Navigate menus, cycle through characters with the arrows, choose items and targets, spin the reels, pick a distance or path and buy items. |
| M and mouse wheel | Press M to open or close the map and scroll to zoom. Players can check the map before spinning and while choosing a distance or path. |
| Number keys | Select a numbered route at a fork. |
| Esc | Close the shop or open the in-game menu to resume, change settings, leave the match or quit. |

Section 5 lists the controls for each minigame. The HUD uses numbers, symbols, labels and status indicators alongside colour. In Crack the Safe, the pointer changes width and colour as the clicks grow louder. Players can adjust display mode, resolution, graphics quality, frame rate and music volume.

Scream Coaster is the only minigame that needs a microphone. Linux builds [can’t capture microphone input](README.md#packaging). Planned accessibility options include an alternative to the microphone, full control remapping and a camera shake toggle.

## 8. Monster behaviour and pathfinding

The host calculates monster routes using the same one-way paths players follow. A breadth-first search finds which tiles a monster can reach and which step to take next. It accounts for blocked paths and the compulsory portal.

- Gallowgrin chases whoever woke it. Other players can block its path. If its target leaves play, it switches to the nearest survivor it can reach.
- Knellmare looks for a clear run at its target. It speeds up as it goes and checks for a landing spot at the moment of impact.
- Before blocking a branch, Thornmantle checks the routes from Start and from each surviving player’s tile. It leaves the branch open if blocking it would create a dead end or cut off an essential location.

## 9. Art and audio direction

Character portraits and HUD frames use a [shared palette](Source/ChaosCarnival/UI/CarnivalPalette.h) of crimson, aged ivory, tarnished gold and midnight purple. Symbols on the board distinguish shops, hazards, swaps and pickups. Joker and rescue tiles change appearance when they become active or inactive.

Menu music continues into the lobby. Board music fades out for minigames and restarts when players return. Sound cues accompany each reel stop, item animation, monster reveal, countdown and cannon landing.

The team made the Ticket artwork. The [HUD credits](content/UI/HUD/CREDITS.md) list the Kenney assets used for panels and Joker Cards.

## 10. Technical design

| System | Implementation |
| --- | --- |
| Engine and targets | [Unreal Engine 5.8](ChaosCarnival.uproject) with C++, Blueprints, UMG and Enhanced Input. Desktop packaging scripts cover Windows, macOS and Linux. |
| Multiplayer | One player’s machine runs the authoritative listen server. LAN games use local session discovery. [ChaosCarnival-Server](https://github.com/IMT3603-Group-CC/ChaosCarnival-Server) lists online games and relays traffic. Each player needs a separate client. There’s no shared-screen mode. |
| Match state | The host uses seamless travel to take everyone from the lobby to the board. The turn manager handles phases, turn order, rounds and eliminations. The HUD reads replicated game and player state. |
| Movement | The server checks the chosen path against the tile links and sends the route and timing to each client. The board pawn handles movement between tiles, including portal trips and forced moves. |
| Transactions | The server checks the item, catalogue price, balance and inventory space. If delivery fails, it refunds the buyer. Before applying an item’s effect, it checks whose turn it is, who owns the item and whether the target is valid. |
| Minigames | The manager streams a level into the board world, keeps board pawns in place and assigns minigame pawns and spectator cameras. After scoring, it restores the board view and unloads the temporary level. Players keep their positions, HP, inventory, Tickets and Joker Cards. |

## 11. Playtesting and verification

The repository includes [turn and board automation tests](Source/ChaosCarnival/TurnSystem/Testing), [shop transaction tests](Source/ChaosCarnival/Shop/ChaosShopTest.cpp) and [safe race tests](Source/ChaosCarnival/Minigames/SafeCracking/SafeRacePIETest.cpp).

### Planned multiplayer playtests

| Scenario | What to record or verify |
| --- | --- |
| Play with 2, 3 and 4 players over LAN and online | Time each match, the wait between turns and the delay on ready screens. Check that every client agrees on which round is the last. |
| Put a shop or Joker within reach of a new player | Without coaching, can they find the map, choose a reel value, work out which way to go at a fork and land where they intended? |
| Compare spending with saving | Count Tickets earned, shop visits, purchases and unused items. Note which tie-break, if any, decides the match. |
| Compare Glue Geyser with suspension | Check which turns and minigames the player misses and when they return. If only one player can enter the minigame, check that they get their card. |
| Have several monsters active at once | Pass through a rescue tile mid-move and check that all hunters disappear. Verify that Thornmantle’s route reopens after two full rounds. |
| Play through the minigame rotation | Look for repeats before the rotation ends. Compare board positions, HP, inventory and balances before and after each game. Record any missing microphone input separately. |
| Test the final standings | Try an early knockout, a player leaving mid-match, a spectator joining late, an exact tie for first and a final minigame that changes the winner. |

## 12. Production notes

The carnival and its performers are fictional. The setting doesn’t depend on any specific real-world culture.

When the lobby, island, catalogue, minigame rotation or victory rules change, update the decision record and changelog. Check the settings in the level as well as the class defaults.

Tickets and Joker Cards last for one match and have no real-money value.
