# Crack the Safe

Open `/Game/Minigames/SafeCracking/L_SafeCracking`. In Play settings select **4 players** and **Play as Listen Server** or **Play as Client** (dedicated PIE server). Each player presses **E** at their assigned station. The countdown begins only after all four are ready.

Hold **A / Left** or **D / Right** to turn. **Enter** confirms. The stronger tick and pointer color are private proximity feedback. Lock three numbers in the order right, left, right. Wrong confirmations remove three seconds. The first server-validated completion ends the race; otherwise the last timeout/forfeit produces NO WINNER. Results remain for seven seconds before controls return.

## Integration

- `ASafeRaceGameMode` extends the project's GameMode and reuses its controller, GameState, PlayerState, Tickets and Joker Cards. The standalone map awards the winner 10 Tickets and one Joker Card, matching the existing first-place reward.
- `ASafeRaceManager` extends `AMinigameBase`; the existing streaming manager can supply four participants and use its normal reward/return flow. This level is intentionally not added to existing level actors' random pick lists: that would change existing levels and could select a four-player race for a smaller match. Add its soft level reference to a four-player-only selection flow when desired.
- The map and asset directory are included in packaging settings. Existing startup maps remain unchanged.
- C++ owns rules and native UMG construction. Blueprint subclasses under the new folder provide editable entry points. The main widget contains the shared leaderboard and results presentation; these are not separate disconnected placeholder assets.

## Authority and timing

`FSafeSecret` is plain server-only storage, never a replicated property. Clients transmit direction and confirmation intent, never positions, stages, targets or success. The server integrates a fixed 12 numbers/second against server time. A 350 ms input lease stops a dial when updates cease. Movement updates are unreliable at 10 Hz plus direction changes; confirmations are reliable, sequenced and limited to four per second. Session identifiers reject stale requests.

All players receive the same three directional travel distances with distinct initial offsets. Tolerance is circular distance <= 2. Each stage requires actual movement in the required final direction. Correct confirmations increase stage; incorrect attempts only affect the player's deadline. Public standings contain names, slots, stages, deadlines, timestamps and statuses, never target values.

Rank order is completed stage descending, stage timestamp ascending, slot ascending. Zero-stage ranks are provisional. Finalization commits Finished before callbacks, animation or rewards. Non-winning placements receive no reward, and a no-winner round clears all placement rewards. Standalone and streamed reward paths are mutually exclusive.

Replication carries the public race state. Owning-client snapshots carry only dial position and coarse proximity; reliable confirmation feedback carries success/error cues. Presentation interpolates locally and uses synchronized GameState time. Failed/disconnected participants retain their standings.

## Assets and maintenance

The safe is assembled from an original beveled low-poly mesh and engine cylinders, with a hollow body, raised door, large numbered dial, handle, hinges and an animated door pivot. Four colors share the painted material. The scene reuses the project's fantasy-forest meshes and carnival stripe motif. Audio consists of original synthesized ticks, locking, error and unlocking cues.

Reproducible authoring scripts are in `scripts/safe_cracking/`. Run `make_sources.py` with Python, then `build_assets.py` in Unreal Python, then `build_level.py`. Level creation refuses to overwrite an existing map. `refine_level.py` edits only the newly created safe level; `preview_level.py` captures it in a rendering editor. No image reference was attached to the request, so the written art direction was used.

## Verification

Run `Automation RunTests ChaosCarnival.SafeCracking` in the editor's Session Frontend or automation console. Tests cover circular wrapping, deterministic ranking, server validation, duplicate/stale inputs, penalties, synchronization, winner finalization, cleanup, timeout and forfeit behavior. Multiplayer PIE tests use four local network players and include listen, dedicated and packet-loss scenarios. Test reports and rendered captures are written beneath `Saved/SafeCracking`.

The installed launcher engine supports dedicated-server PIE; a separate packaged server executable requires a suitable source-engine/server target setup and is not supplied by this project.
