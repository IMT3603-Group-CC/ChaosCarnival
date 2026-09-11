# Chaos Carnival - Game Design Document

| | |
| --- | --- |
| Team | TBD |
| Members & roles | msmadhun(Bear), frikkb(Owl), eyobmb(Wolf), arpitsa(Puppy), bihoie(Cat), simengud(Rabbit)|
| Engine / platform | Unreal Engine / PC |
| Repo | https://github.com/IMT3603-Group-CC/Chaos-Carnival |
| Doc version | v0.1 |
| Last updated | 2026-09-04 |

## Changelog

| Version | Date | Change | Who |
|---|---|---|---|
| v0.1 | 2026-09-04 | Initial structured concept for Chaos Carnival based on the original game idea. | msmadhun |

---

# 1. Page One - The Core

## 1.1 Hook

Chaos Carnival is a multiplayer party game inspired by *Mario Party* and *Pummel Party*. Players travel around a carnival-themed board using a slot-machine-style movement mechanic, collect tickets, spend them on useful or dangerous items, compete in random minigames, sabotage opponents, and attempt to collect Joker Cards while surviving the chaos.

A player wins by having the most Joker Cards at the end of the match or by becoming the last player standing.

## 1.2 Design pillars

| Pillar | What it means | Consequences |
|---|---|---|
| 1. Chaos and unpredictability | The board, minigames, and random events should create unexpected situations. | Random events and changing hazards are central to the experience. |
| 2. Player sabotage | Players should be able to interfere directly with opponents. | Weapons, traps, damage, and other disruptive tools are core systems. |
| 3. Variety | Gameplay should regularly change between board movement, minigames, shopping, and combat. | Both 2D and 3D minigames may be used through Unreal Engine. |

## 1.3 Core loop

```mermaid
flowchart LR
    A[Start Turn] --> B{Use an Item?}

    B -->|Yes| C[Use Item]
    C --> D[Use Movement Reel]

    B -->|No| D

    D --> E[Move Across Board]

    E --> F{What Tile Did You Land On?}

    F -->|Normal Tile| G[Collect Tickets / Resolve Space]
    F -->|Shop Tile| H[Buy Items]
    F -->|Player Sabotage Tile| I[Sabotage Opponent]
    F -->|Random Event Tile| J[Play Random Event]
    F -->|Minigame Tile| K[Play Minigame]

    G --> L[Earn Rewards / Pursue Joker Cards]
    H --> L
    I --> L
    J --> L
    K --> L

    L --> A
```

- Moment loop: Use the movement reel, travel across the board, and resolve the landed space.
- Round loop: Players take turns, interact with the board, and periodically enter minigames after all players have played there turn.
- Session loop: Collect Tickets, improve tactical options, sabotage opponents, survive, and obtain Joker Cards.
- Session length: TBD.

## 1.4 Audience & genre

Genre: multiplayer party game (type of board game).

Target audience: Players who enjoy social multiplayer games with randomness, minigames, rivalry, and direct sabotage.

Primary references:

- Mario Party: board movement, minigames, social competition, collectible victory objectives.
- Pummel Party: weapons, traps, player damage, sabotage, and aggressive interaction.

Chaos Carnival should use these ideas as references rather than copying either game's exact systems.

## 1.5 Look, feel, and tone

The game takes place in a colourful but dangerous carnival themed board. Attractions, rides, prize booths, lights, and playful decorations contrast with traps, hazards, monsters, and player sabotage.



## 1.6 Scope: goals and non-goals

### Goals

- Build a playable multiplayer board-game loop.
- Implement a slot-machine-style movement mechanic.
- Let players collect and spend Tickets.
- Let players buy utilities, weapons, traps, and potentially shortcuts.
- Include player-versus-player sabotage and damage.
- Include random minigames.
- Support both 2D and 3D minigames where practical in Unreal Engine.
- Implement Joker Cards as the main victory resource.
- Include random board-wide events.

### Non-goals

- No large story campaign.
- No open world.
- No real-money economy.
- No requirement for a large number of boards or minigames in the first version.
- No permanent progression system unless time allows after the core game works.

### MoSCoW scope table

| Feature | Priority | Milestone | Owner | Status |
|---|---|---|---|---|
| Board movement + slot-machine mechanic | Must | Vertical slice | TBD | not started |
| Ticket collection | Must | Vertical slice | TBD | not started |
| Basic shop | Must | Vertical slice | TBD | not started |
| Player damage / sabotage | Must | Vertical slice | TBD | not started |
| Joker Card victory condition | Must | Vertical slice | TBD | not started |
| One minigame | Must | Vertical slice | TBD | not started |
| One random event | Must | Vertical slice | TBD | not started |
| Multiple weapons / traps / utilities | Should | Full build | TBD | not started |
| Multiple minigames | Should | Full build | TBD | not started |
| Shortcuts | Could | Full build | TBD | not started |
| Additional boards | Could | Final | TBD | not started |
| Large story campaign | Won't | Out of scope for this release | N/A | excluded |
| Open world | Won't | Out of scope for this release | N/A | excluded |
| Real-money economy | Won't | Out of scope for this release | N/A | excluded |
| Large number of boards or minigames | Won't | Out of scope for this release | N/A | excluded |
| Permanent progression system | Won't | Out of scope for this release | N/A | excluded |

---

# 2. Gameplay & Mechanics - owner: TBD

## 2.1 Player verbs & controls

Exact controls are TBD. Core player actions are:

- Activate the movement reel.
- Move along the board.
- Choose a route where the board branches.
- Collect Tickets and rewards.
- Buy items.
- Use utilities, weapons, and traps.
- Attack or sabotage opponents.
- Participate in minigames.

## 2.2 Systems & rules

### 2.2.1 Movement reel

At the beginning of a board turn, the player uses a slot-machine-style mechanic to determine how far they can move. The exact reel symbols, movement range, and probability distribution are TBD.

### 2.2.2 Tickets

Tickets are the main match currency. Players earn them through board spaces, minigames, and events. Tickets can be spent on:

- Utilities.
- Weapons.
- Traps.
- Potential shortcuts.
- Potential Joker Card opportunities.

Players starts with 0 tickes. Reward amounts, and prices are TBD.

### 2.2.3 Items

The game should contain three main item categories:

- Utilities: tools that help the user move, defend, or gain an advantage.
- Weapons: tools used to damage or disrupt opponents.
- Traps: objects placed to punish players later.

The exact item list and inventory rules are TBD.

### 2.2.4 Combat and elimination

Players can sabotage and damage one another. A player who loses all health may be eliminated from the match. Exact health values, damage values, combat controls, revival rules, and elimination behaviour are TBD.

### 2.2.5 Minigames

Random minigames occur during the match. Because the project uses Unreal Engine, minigames may be created in both 3D and 2D formats.

Minigames should:

- Be short.
- Have clear objectives.
- Reward performance.
- Provide Tickets or other useful rewards.

The exact minigame pool is TBD.

### 2.2.6 Joker Cards

Joker Cards are the primary high-value objective. Players can earn rewards that give them opportunities to obtain or buy Joker Cards.

The exact method of acquiring Joker Cards is TBD.

## 2.3 Random events

| Event | Intended effect |
|---|---|
| Squall | Moves players a random number of spaces forward or backward. |
| Double Tickets | Players earn double Tickets for a limited period. |
| First-Place Hunting | The player currently in first place becomes a target. |
| Danger Spots | Some normal landing spaces temporarily become dangerous. |
| Monster Hunt | A monster enters the board and hunts players. |

Exact event durations, probabilities, targeting rules, and numerical values are TBD.

## 2.4 Win conditions

A player wins by either:

1. Having the most Joker Cards when the match reaches its end condition; or
2. Becoming the last player standing if all other players are eliminated.

The exact round limit and tie-break rules are TBD.

---

# 3. Screen Flow & Game States - owner: TBD

Planned states:

```mermaid
flowchart TD

    A[Title Screen] --> B[Lobby / Match Setup]

    B --> C[Board Gameplay]

    C --> D[Item Use]
    D --> C

    C --> E[Shop]
    E --> C

    C --> F[Random Event]
    F --> C

    C --> G[Minigame]
    G --> C

    C --> H[Player Sabotage]
    H --> C

    C --> I[Match Results]

    I --> B
```

Detailed menus and transitions are TBD.

---

# 4. Story, Setting & Characters - owner: TBD

## 4.1 Narrative

The game is set inside a dangerous carnival competition. A detailed story is not required for the first playable version.

## 4.2 World & areas

The main environment is a carnival/funfair board containing attractions, shops, hazards, branching routes, and dangerous areas.

## 4.3 Characters

Playable character designs, abilities, and animation requirements are TBD. Unique character abilities are not required for the first version.

---

# 5. Levels & Content Plan - owner: TBD

Initial target content:

- One playable carnival board.
- At least 1-2 complete minigame for the vertical slice.
- More minigames if the core systems are stable.
- A small set of weapons, utilities, and traps.
- At least one functioning random event.

---

# 6. Interface - owner: TBD

The HUD should eventually communicate:

- Player health.
- Ticket count.
- Joker Card count.
- Held items.
- Turn order / active player.
- Current random event.
- Movement reel result.

Exact visual design is TBD.

---

# 7. Controls & Accessibility - owner: TBD

Accessibility targets should include:

- Readable UI text.
- Information that does not rely only on colour.
- Adjustable screen shake / intense visual effects where possible.
- Clear minigame instructions.
- Input remapping if practical within project scope.

Final accessibility targets are TBD.

---

# 8. Artificial Intelligence - owner: TBD

The main AI feature currently identified is the Monster Hunt event. The monster should be able to select and pursue a player target. Exact behaviour and pathfinding implementation are TBD.

No generative AI is planned at runtime, but could be changed further in development.

---

# 9. Art Direction - owner: TBD

The intended style is a colourful, stylised, chaotic carnival. Visual design should clearly separate safe spaces, hazards, shops, Tickets, Joker Cards, traps, and other important gameplay information.

Reference images, palette, asset style, and production method are TBD.

---

# 10. Technical - owner: TBD

- Engine: Unreal Engine.
- Exact Unreal version: 5.8.
- Target platform: PC.
- Player count: 2-8.
- Networking model: TBD.
- Board movement architecture: TBD.
- 2D/3D minigame transition architecture: TBD.

Major technical risks include switching reliably between board gameplay and minigames, preserving player state, and handling multiplayer interactions between items, damage, traps, and events.

---

# 11. Playtesting Plan - owner: TBD

The first tests should determine:

- Whether the board turn loop is understandable.
- Whether the movement reel feels entertaining rather than frustrating.
- Whether Tickets are earned and spent often enough.
- Whether sabotage is useful without dominating the game.
- Whether Joker Cards create a clear objective.
- Whether random events feel exciting and understandable.
- Whether minigames interrupt the board at a good pace.

Exact playtest cadence and measurements are TBD.

---

# 12. Production Notes - owner: TBD

## 12.1 Cultural material

No specific real-world cultural material is currently required.

## 12.2 AI use declaration

AI assistance used during drafting, code development, or asset creation should be documented according to course requirements. Team members remain responsible for reviewing and understanding submitted work.

## 12.3 Document practice

The GDD should be updated whenever the team makes a meaningful design decision or changes project scope.

## 12.4 Monetisation & compliance

No real-money monetisation is currently planned. Tickets and Joker Cards are gameplay resources only.

---

# 13. Competence Evidence - owner: each team member

To be completed after team roles and system ownership are assigned.

---

# Open Design Decisions

1. Exact Unreal Engine version.
2. Target platform.
3. Player count.
4. Local multiplayer, online multiplayer, or both.
5. Board size and round limit.
6. Movement reel range and probabilities.
7. Exact Ticket rewards and prices.
8. Exact combat and health rules.
9. Exact Joker Card acquisition method.
10. Minigame list.
11. Final random-event rules.
12. Elimination and spectator behaviour.
