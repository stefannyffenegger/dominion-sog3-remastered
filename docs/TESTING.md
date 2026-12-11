# Testing the rewrite against the original

How each rewritten part is checked, what the numbers mean, and what the tests do not reach. The scripts are in `tests/game/` (whole-game runs under Wine on a hidden display) and `tests/` (byte-exact unit comparisons for the engine); analysis helpers are in `tools/iso/`.

Everything here needs the player's own installed game in `work/` (never committed): `work/dh` (the main test install), `work/dh2` and `work/dh3` (640x480 installs whose `game/` folder links to `work/dh/game`), and reference output in `work/cmp/`.

## 1. The test round
After a change to the game logic or the engine, `tests/game/round.sh NAME` runs the full round: it installs the current build, then plays every whole-game check below, ours against the original, and prints one line per check (output in `work/cmp/round_NAME/`, about 3-4 hours, on an otherwise idle machine). A round passes when:
* **single player** (section 3): the three runs of ours agree with the saved original runs at least as far as those agree with each other, and the all-original run does too;
* **two players** (section 4): no faults in any match; the build chain differs between host and joiner only in the same short windows as the original's own match and agrees at the end; structures, the fight, the Recon, destroying a structure and boarding stay within the ranges the all-original matches show (the unit set, type, owner and health, position gaps);
* **the base and save checks** (section 4) split no earlier than the original's runs split from each other;
* **the computer players** (`aicheck.sh`, section 4): on each of the four missions, ours equals the saved original runs about as far as those equal each other (around tick 900), and no faults;
* **the network extras and leaving** (section 4): no faults; host and joiner of the extras match in agreement; the leave match equal at every tick;
* **the developer keys** (`devcheck.sh`, section 4): the O, P and Shift+F views equal the original's, apart from a few pixels of animation.

The rewrite was done in parts (`PHASE1B_MODULES.md`). Each part was checked with a round (since part 231; earlier with the state check and the screenshot tour below) and `python3 tools/iso/convcheck.py`, which compares the calling convention of every `ORIG` macro and ported function with the original's `ret`.

**The original in tests (since step 3a):** `ISO.R32` runs none of the original's code. Runs with `DOMINION_ISO_ORIGINAL` set (the reference runs, the "o" side of a two-player pairing, bisecting) load the test-only `ISO_shell.R32` instead: our engine picks it when the variable is set and the file is in the game folder (`rt_plugin.c`). `tools/install_modules.sh` installs both. The shell is the old stage-1 module: the original's code, with our rewrites patched in for the functions not listed in the variable, and our state log and clock. `DOMINION_ISO_TRACE` and `DOMINION_ISO_CRTCHECK` (which compares our copies of the C library functions with the original's) only work in the shell.

### The screenshot tour
```
tests/game/shots.sh work/cmp/p_menu;  tools/xvfb_session.sh stop
tests/game/mission.sh work/cmp/p_mis; tools/xvfb_session.sh stop
```
then compare the screenshots with `compare -metric AE` against `work/cmp/o_menu` (menus) and `work/cmp/m_orig2`, `m_orig3` (mission), and run `tests/game/exit.sh` (to the main menu, then Alt+F4: it must print 2 processes running, then 0).

Normal differences in pixels (animation phase, not errors):

| Screenshot | Normal values |
|---|---|
| menus | 0-40 |
| `1_briefing` | 2763, 1614 or 3790 (a frame of the intro movie) |
| `2_paused` | about 2170, 2740 or 14 |
| `3_mission` | 55-140 |
| `4_moved` | 50-80, sometimes about 350-365 |
| `5_scrolled` | 0 or 1 against one reference and about 5527 against the other (the edge scroll stops at one of two positions, also in the original) |
| `6_scrolled_left` | 0-115 |

A value outside these, or a "page fault" line in `$DOMINION_HOME/xvfb_game.log`, means something is wrong. Rerun once before suspecting the code: a slow start shifts the animation phase.

The reference screenshots were recorded with the all-original game, before the engine was replaced. They can only be recorded again after `tools/install_modules.sh --restore`.

## 2. Special runs
| Script | What it exercises | Compare with |
|---|---|---|
| `tests/game/groups.sh OUT` | drag-select, Ctrl+1, a right click on a unit (it opens the selection's popup menu, also in the original), 1; idle poses vary by up to about 300 pixels | two runs with `DOMINION_ISO_ORIGINAL=all` |
| `tests/game/hover.sh OUT` | cursors and the unit name popup | the same |
| `tests/game/keys.sh OUT` | arrow-key scrolling; needs `KeyboardScrolling=1` under `[Dominion]` in the test install's `Dominion.ini` (restore it afterwards) | the same |
| `tests/game/chat.sh OUT` | two-player match, chat lines (start positions are random: compare the text area only; either player's screenshot can come out as garbage, in any run, also with the original: rerun) | the same |
| `tests/game/popup.sh OUT` | the right-click popup menu: on the ground (a long click, the command points), on a unit and on the selection (the animated pool at the bottom left differs by about 50-90 pixels) | two runs with `DOMINION_ISO_ORIGINAL=all` |
| `tests/game/orders.sh OUT` | Ctrl+click (force attack: the infantry destroy the Recon) and Alt+click (guard) with the infantry selected; the keys: Ctrl force, Shift add to the selection, Alt order | two runs with `DOMINION_ISO_ORIGINAL=all` |
| `tests/game/recon.sh OUT` | double click on the Recon unit (its goal is random by wall clock: check that it runs, not pixels) | - |
| `tests/game/radar.sh OUT` | radar clicks; does nothing in mission 1, which has no radar | - |
| `tools/mp_test.sh start|shot|stop` | two players on one machine | by eye |

Idle animations differ by a frame from run to run, also between two runs of the same build. When a screenshot differs, look at what differs (positions and selections, or only poses) and run again.

## 3. The unit state log: checking game logic exactly
Screenshots cannot tell a logic change from timing. `statelog.c` in our `ISO.R32` writes one line per game tick with a hash of every unit's state, taken just before the tick's logic runs.

| Variable | Effect |
|---|---|
| `DOMINION_ISO_STATELOG=<Windows path>` | writes "tick units hash" lines |
| `DOMINION_ISO_STATELOG_UNITS=1` or `=from-to` | also each unit's fields (a range disturbs timing less) |
| `DOMINION_ISO_STATELOG_ORDERS=1` | scripted input for Human mission 1: all own units move into the enemy at tick 40 and on at tick 500; kneel at 60, crawl at 120, stand at 200 (with the interface's buttons, `IsoProcessAction`) |
| `DOMINION_ISO_STATELOG_CLOCK=15` | `timeGetTime` for the game logic advances 15 ms per displayed frame instead of real time |
| `DOMINION_ISO_ORIGINAL=name,name` / `all` / `all,-name` / `@lo-hi` | keeps those functions original; `@lo-hi` (hex) every rewritten function with its original address in that range, for bisecting. In a match, `MP_JOIN_KEEP` (and `MP_HOST_KEEP` for the host) gives the joiner its own list (`tests/game/mpstate.sh`) |
| `DOMINION_WAVE_LOG=<Windows path>` | our `WAVEPLAY.R32` writes "name volume pan" for each wave played by name; compare a run of ours with a `DOMINION_ISO_ORIGINAL=all` run (the orders run plays 59 waves) |
| `DOMINION_ISO_TRACE=<Windows path>` | a list of original addresses; logs "first call" for each that runs (needs `DOMINION_ISO_ORIGINAL=all` and `WINEDEBUG=+debugstr`) |

`tests/game/statecheck.sh` runs ours with the scripted input and the virtual clock and compares it with four saved original runs, `work/cmp/state_o1.log` to `state_o4.log`. It prints up to which tick ours equals each of them and up to which tick they equal each other.

* **Reading the result:** original runs agree with each other up to about tick 950-1000, varying from run to run. Ours must agree at least that far. One low value is not an error (single runs have come out as low as 857 with no code change). **A busy machine pulls this down a lot**: with another heavy process running, even all-original runs (`DOMINION_ISO_ORIGINAL=all,-IsoDisplayLoop` at the time) came out at 718, and runs of ours at 246 and 718. When values are low, run the all-original configuration at the same time to compare, or wait for an idle machine; three runs of ours all diverging earlier than any pair of originals is.
* **The saved original runs** were recorded again on 2026-12-01, wholly original (`DOMINION_ISO_ORIGINAL=all`, through the shell; the earlier ones are in `work/cmp/state_o_pre3a/`). Three of them agree with the earlier ones up to ticks 970-989; the fourth took the tick-847 path (below), so the originals now agree with each other only up to 847. Read the values for the three others.
* **Fork points:** all runs, original or ours, take the same path up to tick 970, then one of a few: some fork there, others at 980 or 1002. A run reported as 970 against all four reference runs (which happen to have taken another branch) is one of these forks: compare it with an all-original run made at the same time (`tools/iso/statecmp.py A.log B.log`), which usually took the same branch.
* **The tick-847 path:** a structure (unit 4, type 0x74) takes a 16-point hit at tick 847 instead of 848, and everything after follows from that. Shots are stepped by `IsoWeaponMovementLoop` once per displayed frame, as many steps as game ticks have passed, so a hit can land a tick earlier or later depending on frame timing. Since 2026-11-29 it shows up on the original too (in the base test's original runs, and in one of the new saved runs), so it is timing, not a logic difference.
* **A split at tick 949** was seen three times in runs of ours (parts 139, 141, 230, each the first run after an install; the reruns reached 980-990), never in an all-original run and not in 14 targeted runs. If it comes back more often, bisect it with `DOMINION_ISO_ORIGINAL`.
* **Battery power** slows the machine like a busy one: on 2026-12-02 a state check on battery came out at 718, and 950-951 once plugged in. Run the checks on mains power.
* **One game at a time:** with a second game running on another display (its own `DOMINION_HOME` copy and `XVFB_DISPLAY`), every state check, the all-original one included, forked at tick 656, and the screenshots differed more (tested 2026-11-21 on 8 cores). The engine's timers run on real time, so the state checks need an otherwise idle machine. `exit.sh` counts only its own install's game processes, so it can run beside another install.
* **When it diverges early:** `DOMINION_ISO_STATELOG_UNITS=from-to` around the tick on both builds, then `python3 tools/iso/statediff.py A.log B.log` shows the unit fields that differ; then bisect with `DOMINION_ISO_ORIGINAL`.
* **Recording the original runs again** (after changing the scripted input; about 12 minutes, run it in the background):
  ```
  export DOMINION_ISO_STATELOG_ORDERS=1 DOMINION_ISO_STATELOG_CLOCK=15
  for r in 1 2 3 4; do
    DOMINION_ISO_ORIGINAL=all tests/game/statelog.sh work/cmp/state_o$r.log 90
  done
  ```
  The game folder must have our current build installed (`tools/install_modules.sh`), because the virtual clock comes from it. Until 2026-12 the original runs kept our `IsoDisplayLoop` (`all,-IsoDisplayLoop`) because our display loop drove the virtual clock. With direct calls (step 3a), that loop would call our code instead of the original's, so the original's own `IsoDisplayLoop` now drives the clock through an entry stub (`clock_original_frames` in `statelog.c`), and the original runs are wholly original.
* **Why only 950 ticks:** some game logic runs per displayed frame rather than per tick. What differs first is a power-state flag on all of one player's structures flipping a tick earlier or later, after which the enemy AI reacts differently. Giving the engine the virtual clock too did not change it. Open.
* Fields left out of the hash because the display writes them every frame: 0x2d, bit 0x40 of 0x3e, bit 0x100 of 0x10e.

## 4. Scenarios beyond mission 1
`tests/game/scenario.sh SCENARIO OUTDIR [SECONDS]` plays any mission through the normal menu, from a throwaway install of symlinks (`work/dhs`) in which `Human01.sdc` is the chosen scenario, so no game file changes. It writes screenshots and `OUTDIR/reached.txt`, the functions not yet rewritten that ran. `python3 tools/iso/coverage.py report DIR...` adds these up. `DOMINION_ISO_ORIGINAL=all` runs the same scenario on the original code.

`SCENARIO_ACTIONS=tests/game/actions/base.sh` also drives the interface on Darken 12: it builds and places a Power Plant, trains units, moves a group, and uses repair, upgrade and sell. These clicks land in real time, so such a run shows what is reached and whether it crashes, but it cannot be compared tick by tick: fights differ between two runs even on the original.

`tests/game/basecheck.sh OUTDIR` is the exact version for structures. On Darken 12, with the virtual clock (`DOMINION_ISO_STATELOG_ORDERS=2`), it starts a Power Plant at tick 100, places it at 300, damages it and another plant at 320, sends an engineer at 330, uses the repair button at 340 and the upgrade button at 400, and sells at 560, all through the interface's own calls. It runs the original three times and ours twice. At part 223 the original runs split from each other at ticks 843 to 844 and ours split from them at 843 to 850, so ours is within the original's own variation. Rare runs split earlier, on the original too (tick 736 in 12 original runs at part 224, tick 764 in 8 of ours). Finishing a build through the production bar is not in this test. Neither is boarding: Darken 12 starts without a carrier, and of the types with passenger room that were tried, 0x25 deploys in place and 0x35 flies off.

`tests/game/savecheck.sh OUTDIR` tests saved games on the same mission and orders. The game is saved at tick 600 by the original (twice) and by ours, then an original's save and our save are each loaded by both, through the menu, and the state is compared from tick 600 on. At part 223 our save differs from an original's by 2,654 of 2,048,045 bytes and two original saves differ from each other by 2,705. All four loads continue from tick 600. The loaded runs agree up to tick 2053 at least, and the run that splits there is one of the original's, so ours stays within the original's own variation. The virtual clock follows real time when no frame is shown for half a second, because loading waits on the clock with nothing displayed.

**Save check forks:** a single load can fork at about tick 974, like the single-player runs fork at 970-1002. Rounds 29 and 32 showed the original loading our save split from its load of its own save at 974. In round 32, two more loads of the same file agreed to the end (2,053), as did the original loading its second save. So a lone 974 there is a timing fork, not a save difference: rerun the load before looking further. `savecheck.sh` now also loads the second original save (`oo2`) as a control.

`tests/game/aicheck.sh OUTDIR [SECONDS]` checks the computer players. `tests/game/coverage_ai.sh` played all 48 missions for 5 minutes each with the local player's units sent against the nearest enemy structure every 400 ticks (`DOMINION_ISO_STATELOG_ORDERS=3`, from tick 100), and found that Human 4, Scorpion 7, Mercenary 2 and Darken 12 together run 118 of the 128 AI functions any mission runs (Human 4 alone 86 of those that vary). `aicheck.sh` plays these four for 180 seconds each with those orders and the virtual clock, and compares ours tick by tick with two saved original runs of each (`work/cmp/ai_o/`, recorded with `AICHECK_ORIGINAL=2`). As in single player, the original runs agree with each other only up to about tick 900: on 2026-12-07 they split at 903, 817, 1113 and 941, and ours equalled them up to 903-938, 817-1705, 1113-1116 and 941-943. Mercenary 2 ends after about 2,800 ticks (the mission is lost). The first 900 ticks hold the first two attacks, the computer player's losses and its first moves. A Human 4 run that seemed to split from the original at 903 where two original runs agreed up to 1194 turned out to be a lucky original pair: two more original runs split at 902.

`tests/game/devcheck.sh OUTDIR` checks the developer keys the interface script still reaches (`tools/iso/keymap.py` lists all keys, and the developer handlers no key reaches; see `HIDDEN_AND_UNUSED.md`). On Darken 12, `tests/game/actions/devdisplays.sh` selects the vehicle by the plant, switches the debug drawing of O and then of P on, pausing for a screenshot of each, presses Print Screen, and follows the vehicle with Shift+F after scrolling away. The original and ours play it; the three screenshots are compared pixel by pixel. On 2026-12-08 they were equal (once 110 pixels of the plant's smoke differed). With `DOMINION_EXTERN_TRACE` and `DEVKEYS_TRACE` set, `keys.txt` shows what each key called first: `IsoResetTileSet` (O), `IsoCaptureScreen` (Print Screen), `IsoSetFollowUnit` (Shift+F).

`tests/game/mpcoverage.sh OUTDIR [SECONDS]` measures a two-player match on one machine (2_2Prong, both players idle). It is for coverage only, with no state comparison yet. The multiplayer lobby and its options screen offer no computer players, so the AI is only exercised by the campaign missions.

`tests/game/mpstate.sh OUTDIR PAIRING [SECONDS]` is the strongest check. In a two-player match both games compute the same battle, so one side can run the original and the other ours (`op`, `po`; also `oo`, `pp`), and their unit state must agree on every tick, with no run-to-run noise. Selection is left out of the hash in a match, because it is each player's own. It covers idle matches and selecting units (about 985 ticks, no difference in any pairing) and the scripted matches below. `MP_ACTIONS=<script>` runs interface clicks during the match.

Multiplayer matches cannot be saved, so scenarios cannot start from a checkpoint. With `DOMINION_ISO_STATELOG_ORDERS=5` both games instead give every player full tech, plenty of men and materials, and every build prerequisite from tick 60. Only the Main Plant must still be built, because the first one is exempt from the power range only while the player has none; once it stands, all four build tabs are full. This is test code only. The real build order needs its own scenario. While a new structure goes up, the two sides differ on 9 ticks spread over about 14 and then agree again; the all-original match does the same.

The real build order is `tests/game/actions/mp_chain.sh`: Main Plant, Power Plant, the next building and an upgrade of the Main Plant, all through the interface. Run it with `MP_ACTIONS=tests/game/actions/mp_chain.sh tests/game/mpstate.sh OUTDIR PAIRING 240` and without the unlocked start. The start side changes between matches, so the script reads the view first. A pass means the pairing has the same three 9-tick windows and the single tick during the upgrade as `oo`, and agrees at the end.

`tests/game/actions/mp_structures.sh` places a Main Plant on the unlocked start, then upgrades, repairs and sells it. After any move, such as the men leaving a sold building, even the original's two sides stop being bit-identical: moving units differ in one flag and briefly in position. Run it with `DOMINION_ISO_STATELOG_UNITS=1` and compare with `tools/iso/mpcheck.py HOST.log JOINER.log`. Over three all-original runs the unit set differed on 3 ticks, type, owner and health never differed, the largest position gap was 36 to 39 pixels and the gap at the end was 0 to 2. Both original-against-ours pairings fall inside that range.

`tests/game/actions/mp_fight.sh` is an infantry fight on `2_Backwoods` (`MP_MAP_ROW=1`; the default map `2_2Prong` is split by a river). Run it with `DOMINION_ISO_STATELOG_ORDERS=6 DOMINION_ISO_STATELOG_UNITS=1` for 330 seconds. Both players box-select their starting units and walk them toward the other start in hops through the interface. Moves onto unexplored ground are refused, so the test keeps the view on the units (mode 6) and each hop clicks seen ground just ahead, aside every other time in case of trees. The groups meet around tick 3,500. Health then differs between the two sides even on the original, so this run checks that nothing crashes, the fight takes place and both sides agree on which units exist. Exact combat is covered by the single-player state checks. `mpcheck.py` prints each player's units at the last common tick; in two all-original runs and in both original-against-ours pairings host and joiner agreed. The match runner starts the whole setup over once if no tick is logged, because the menus occasionally miss a click.

`tests/game/actions/mp_recon.sh` has both players double-click their Recon unit (type 0x3c, found on screen from the state log by `spot` in `mp_lib.sh`), on Backwoods with modes 6 and units on, for 180 seconds. Each Recon sets off on its own toward fog; the original picks the sector with a wall-clock seed, so the routes differ from match to match, but within a match host and joiner agree. In all four pairings both Recons drove off, the unit set never differed, the largest position gap was 9 to 10 pixels (up to 20 in later runs, the all-original one included), and the Recons' final positions agreed on both sides.

`tests/game/actions/mp_board.sh` (modes 7 and units on, Backwoods, 520 seconds) has the joiner build a Main Plant, a Power Plant, a Hover Pad and a Hover APC (unit type 0x34, logged as t52), box five soldiers into group 1, send the APC to them, board them, fly them off and unload them. What it takes in the interface: a click on an APC docked on its pad picks the pad, so a box over the pad selects the APC; the APC hovers about 35 pixels above its ground position, so the click must hit the sprite (the load cursor), as a click on its ground spot is a plain move and the soldiers only gather under it; with the APC alone selected, a click on it unloads. The Recon is moved aside first, as one sent scouting reached the other base and got into a fight. In all four pairings the APC landed once (action 71), five soldiers boarded (action 80) and all were out at the end, the unit set and types, owners and health agreed between host and joiner, and there were no faults.

Screen captures run under a 10-second timeout: once, a hung capture stalled the match for 43 minutes. `place` counts the green already on screen (a selected unit's ring) before it hovers, with the pointer over the bar's message line: over the playfield, a structure already being carried draws its own outline there, and when that spot is free the outline's green raised the baseline so far that no spot could beat it.

**Clicks are held** for a tenth of a second (`ck` in `mp_lib.sh`, and the Ctrl+clicks). The game samples the mouse button once a frame, and a press and release sent together (`xdotool click`) can fall into one frame and be lost, more often in a busy game such as the unlocked start. The click that picks up a finished structure was lost that way, so the next click on the ground was taken as a move order.

**Rounds before 2026-12-07 did not build in the destroy and boarding matches.** In every round kept from 2026-11-30 on (`work/cmp/round_*`), the joiner never got past the Main Plant (lost clicks and the placement baseline above, and the Main Plant's fixed spot could be blocked by the starting units). No Power Plant, beacon, Hover Pad or APC was built, and both sides agreed on the idle match, so the round passed. The last run that built everything is from 2026-11-25. "beacon destroyed" was also printed when no beacon had ever stood; it now needs one, and the scripts print "no beacon", "no bomber" or "no free spot" when a step fails, which the round shows. The Main Plant is now placed by its outline like the other structures.

`tests/game/actions/mp_destroy.sh` (modes 7 and units on, Backwoods, 780 seconds) has the joiner build a Main Plant, a Power Plant and an Energy Beacon, switch the beacon's automatic repair off and destroy it with its own soldiers (box select, Ctrl+click). Structures repair themselves by default (flag bit 1 of +0x3e), faster than infantry hurt them, and with the unlocked start's money there is no end to it. The switch is the Auto Repair item of the structure's right-click menu; the bar's wrench button only starts a repair. The menu opens on whichever side has room, so `checkbox` in `mp_lib.sh` finds its yellow tick box. The beacon's placement outline is too small to see, so it goes beside the Power Plant until the log shows it. The beacon (1,000 health) takes about 8,700 ticks. In all four pairings it was destroyed, both sides removed it one tick apart, the unit set agreed and there were no faults. Health differs on the ticks of hits, as in the fight: each side applies a hit a tick apart.

`tests/game/actions/mp_air.sh` (modes 7 and units on, Backwoods, 600 seconds) is the air strike: the joiner builds a Main Plant, a Power Plant, a Hover Pad, a Hover Bomber (unit class 0x30, logged as t48; slot 305 of the vehicle tab, the Hover APC is 353) and an Energy Beacon, switches the beacon's repair off, boxes the bomber on its pad and sends it against the beacon with Ctrl+click. The bomber takes off, makes its runs, flies back and lands on its pad, and the beacon is gone in about 90 seconds. The bomber flies only against a unit: a plain move or a forced attack on bare ground leaves it on its pad.

`tests/game/actions/mp_extras.sh` (mode 6 and units on, Backwoods, 900 seconds, `MP_TASKSWITCH=1`) is the network extras, with the keys of `tools/iso/keymap.py`:

* The joiner sends a chat line (T, text, Return) and the host answers.
* The host changes the game speed (Num+, Num-; the script lets only the host) and presses Pause twice, which does nothing in a network game. `IsoPauseGame` ignores a network game, and nothing in the game sends the network pause request (0xc60), so `netpause.c` can't be reached.
* The joiner opens the network player window (F1).
* The joiner's window is unmapped and mapped again, so the game loses and regains the focus (`IsoTaskSwitch`). The others wait for it only with `[Dominion] PauseNetForTaskSwitch=1`, which is off by default; `MP_TASKSWITCH=1` makes `tools/mp_test.sh` set it in both installs (otherwise it writes 0).
* The joiner's units walk to the host's (several minutes), and the joiner selects one of the host's units and offers an alliance (A); the host accepts (Y). With two players that ends the match: everyone left is allied, and both see "MISSION ACCOMPLISHED". The script counts the alliance as made when the joiner's state log stops growing, and tries up to four times. Breaking an alliance needs a third player. The alliance is best effort: the walk to the host's units still fails in about half the runs (the round prints the outcome, not a failure), and `MANUAL_TESTS.md` has it as a quick check by hand.

Computer players in a match: `MP_LOBBY_ACTIONS=tests/game/actions/lobby_computer.sh MP_HOST_NATIVE=... MP_JOIN_NATIVE=... DOMINION_ISO_STATELOG_UNITS=1 tools/mp_test.sh start` (with `MP_HOST_LOG` and `MP_JOIN_LOG`), then let it play 13-15 minutes and compare the logs with `mpcheck.py`. The host adds a computer player on 3_Death Valley; both humans stay idle. On 2026-12-11 (native 32-bit Linux both sides): the computer built its base, scouted, attacked from about tick 4,500 and destroyed 9 of one human's 10 starting units; host and joiner agreed on every unit at the end (largest position gap 387 pixels, in the fight; 0 at the end). Before the attack wave marched in hops, one computer vehicle chasing a target across the map (`unit_attack_move`) ran ahead on the host by up to 2,466 pixels for a few thousand ticks, the joiner's copy following leg by leg; with the hops, 320 pixels for about 800 ticks in one run, but 2,466 again in another (open, `ROADMAP.md`).

`tests/game/solo_skirmish.sh OUTDIR [SECONDS]` is single-player skirmish: one native game hosts alone on 2_2Prong with a computer player, the clock running fast. On 2026-12-11, three runs: the computer bridged the water, marched over and destroyed the idle host's 10 units by tick 16,000 to 27,000 (the clock's speed varies); the statistics screen followed. The 3-player maps' start positions are dealt at random, so which human it meets first varies.

`mp_leave.sh` (120 seconds) is a player leaving: the joiner closes its game with Alt+F4 after a minute; the host plays on alone and wins. On 2026-12-08, against the original both ways: the leave matches equal at every tick; the extras matches without faults and with host and joiner in agreement at the end; the alliance made in about half the runs, at the first try when the joiner got a host unit in sight.

Lessons from making the walk reliable, for any script that must find the other player's units:

* In modes 6 and 7 the view follows the local player's first soldier, which is not at the screen's centre, and the view can't be scrolled away from it. Clicks "ahead" of the screen centre drift the group sideways.
* A click on ground the units can't reach doesn't move them at all. The script plans a path over the walkable cells (the `# row` lines that `MP_MAP_ROW` logs; the map is a staggered grid, cell col, row at x = col·64 + (row odd)·32 − 4096, y = row·16 − 1028 on Backwoods, from `tilepos.c`) and clicks the path's farthest point in view.
* The selection gets lost on the way; box-select the units before every walking click, and steer by the units in view, the only ones a box selects.
* The state log has every unit, seen or not; the screen position is the map position minus the view's corner minus 128. The first fight starts as soon as the groups are in range and can kill a group within seconds, so look for the other side every second.
* A run stopped by hand can leave a game and its Xvfb displays behind; the next match then never starts ("no tick logged"). Check for leftover `dominion` and `Xvfb` processes.

`tests/game/actions/mp_colour.sh` (same settings, 100 seconds) builds a Main Plant on the joiner and counts the red pixels of its trim: 0 on the original, 525 with ours before the fix of 0x10076e53, which returned 0 instead of -1 and so drew idle structures with a shaded blit. The state logs cannot see such a thing. It was found by bisecting with `MP_JOIN_KEEP=@lo-hi` (ten matches).

`MP_TRACE=1` on `mpstate.sh` writes `OUTDIR/PAIRING_reached.txt`, the functions not yet rewritten that either side ran. Each scenario run that way, ours on both sides, after part 224 (of 1,092 left): the build chain 66, structures 113, the fight 112, the Recon 75, boarding 154, destroying a structure 100; with the idle match of earlier 246 together. Boarding alone adds 106 the others miss. To pick the tests for a part, `python3 tools/iso/coverage.py which LO-HI DIR...` lists the runs that reached a function in the range. The lists are kept in `work/cmp/mpcov/<scenario>/` and `work/cmp/scn/<name>/`; a function drops out of new lists once it is ported, so keep the old ones.

Parts were tested in batches from part 231 on (the round of section 1 grew out of this): several parts are ported, then one round runs every scenario `coverage.py which` lists for any of them (with ours both hosting and joining where a function runs on one side only), plus two single-player runs. Most of a round is the matches playing in real time (about 75 minutes for parts 231-237), so batching saves most of the waiting. When a round fails, `MP_HOST_KEEP`/`MP_JOIN_KEEP` with `@lo-hi` keeps parts of the batch original to find the culprit. Boarding's position gaps are large in every run (up to about 200, up to about 150 at the end): judge it by faults, the unit set, and type, owner and health.

At part 223, reached without player input, 240 seconds each (Human 7 for 60), of 1,099 functions not yet rewritten at part 223: Human 7 84, Human 12 102, Scorpion 12 114, Mercenary 12 132, Darken 12 179, together 189 (19% of their bytes). With the scripted interface session on Darken 12: 210 (21%). With a two-player match as well: 262 (28%).

## 5. What the tests do not reach

**The 2026-12-05 measurement left out every two-player match:** the match runner stops the games with SIGTERM, which ended the coverage build without gcov writing its counts (it now writes them on SIGTERM, `main_native.c`), and the boarding, Recon and destroy matches ran without `DOMINION_ISO_STATELOG_UNITS=1`, so their scripts found no units. The figures below are from then and too low; `coverage_round.sh` is fixed.

**Measured again (2026-12-07)** with the fixes, the coverage round alone (no campaign runs): 2,197 of 3,792 functions run (1,939 before); the game logic 1,441 of 2,160 (1,249 before). By cluster, before and after: aircraft and transports 39 to 77 of 104, multiplayer (`net*.c`) 16 to 103 of 195, computer players 65 of 184 (unchanged), developer displays 5 to 6 of 85. Results in `work/cmp/coverage2/`.

**Measured (2026-12-05)** with the native coverage build (`-DDOM_COVERAGE=ON`, `build-cov`): `tests/game/coverage_round.sh` plays the round's scenarios and section 4's, `tests/game/coverage_campaign.sh` all 48 campaign missions for 3 minutes each, and `tools/coverage_report.py build-cov [--unreached]` sums them up. Together they run 2,006 of our 3,792 functions; the game logic 1,314 of 2,160 (the campaign added only 65: missions left alone stay quiet). The 846 game-logic functions no test runs, by cluster, with the scenarios planned for them in this order:
1. **Aircraft and transports** (`flight.c`, `aircraft.c`, `vehcargo.c`, `netcargo.c`, 104 functions): the air strike (`mp_air.sh`) and boarding together run 69 of them (2026-12-07, up from 39). Still unreached: the computer players' transport orders (`aircraft_to_cargo`, `aircraft_to_drop`), circling when the pad is taken (`flight_circle_pad`, `hover_pad_free`), turning home, firing over the network, and small setters of the flight record that only those paths call.
2. **Computer players** (184 functions in `ai*.c`, `squad*.c`, `terrain.c`): `aicheck.sh` (2026-12-07) plays the four missions that together run 118 of the 128 any mission runs with attack orders. No mission runs the other 94 (`work/cmp/coverage_ai/unreached_all.txt`): all of `terrain.c` (the terrain analysis, run by the map editor, so with skirmish in Phase 2), saving and loading the AI's tables, the switched-off AI footprints cheat (`aifoot.c`), and task types no mission script asks for (strike, sell, cure, suppress, transport) with the script calls that make them.
3. **Multiplayer extras** (about 150, `net*.c`): `mp_extras.sh` and `mp_leave.sh` (2026-12-08) run chat, the game speed, the player window, the focus change, an alliance offered and accepted, and a player leaving. The network pause (`netpause.c`) can't be reached (see above). Still to do: breaking an alliance, and three and four players (two more installs); for now these are quick checks by hand in `MANUAL_TESTS.md`.
4. **Developer displays** (about 75: `smallexp.c`, `devinfo.c`, `records.c`, `selhandlers.c`): `devcheck.sh` (2026-12-08) runs the keys the shipped script still has: the debug drawing (O, P), Print Screen and following a unit (Shift+F). The developer boxes of `devinfo.c` (unit, sector, computer player, men and material, all players, power) and the other debug modes can't be reached: the script has handlers for them that nothing names (`tools/iso/keymap.py`). They stay untested, like the map editor.
* Left to the Phase 2 map editor: its logic (about 80: `pathtable.c`, `editpath.c`, `mapgen.c`, `maptiles.c`, `mapedit.c`). The rest are special units and odd paths (`walls.c`, `effecthit.c`, `aim.c`, `targets.c`, the C library copies in `crt.c`).
* **The code ported without a test (parts 330-460):** every part in `PHASE1B_MODULES.md` that says "Not reached by a test". These are mostly the map editor (tile tools, path editing, the path table, saving maps), developer and debug displays, network-only functions, AI task types and terrain analysis that the test missions don't use, and the random map generator.
* **Seen on screen, not only in the state log:** the radar's drawing (the test missions have no radar station), the countdown clock some missions show.
* **Game modes:** campaign missions other than Human 1 and Darken 12 (and the reach runs of Human 7 and 12, Scorpion 12, Mercenary 12); skirmish-like games, which the original only offers through mission scripts; matches with more than two players; matches over a real network.
* **Quick checks by hand** for what the automated tests can't do reliably: `MANUAL_TESTS.md`.
* **The two-player chat test** (`tests/game/chat.sh`) is unreliable: either player's screenshot often comes out as garbage, also with the original. A chat check through the game's state would be better.

To find which test reaches a function: `python3 tools/iso/coverage.py which LO-HI DIR...` over the reach lists of section 4 (made in the shell, with `DOMINION_ISO_TRACE`).

## 6. How the parts were ported
The method used for parts 1-460 (`PHASE1B_MODULES.md`), kept for reference and for fixes.

1. `python3 tools/iso/extract.py LO HI work/tmp/iso/pN.c` and read the decompile.
2. `python3 tools/iso/retinfo.py work/dh/game/ISO.R32.orig ADDR...` for the part's functions **and every function they call**: many `Iso*` exports and some internals are stdcall. `tools/iso/proto.py ADDR...` prints the decompile's prototypes.
3. Read the assembly (`work/tmp/iso/iso.asm`) wherever the decompile shows `__ftol`, `extraout_`, `CONCAT`, `fastcall` or a 64-bit return: Ghidra hides x87 arithmetic, invents register arguments for plain cdecl functions, and has dropped whole computations (the attacker's health in the damage formula).
4. Write the C in `src/iso/`, add `PORTED(address, name)` lines to `ported.h`, test as in section 1, add the part to `PHASE1B_MODULES.md`, commit. Since step 3a, our code calls our functions directly, code addresses used as values go through `FN()`, and the C library functions are ours (`crt.c`).
5. Before claiming a test reaches a function, check `work/tmp/iso/live.txt` (or trace it with `DOMINION_ISO_TRACE`).
6. A very large function can be ported a piece at a time: our function handles the cases rewritten so far and hands the rest to the original's body through a naked trampoline that replays the original's prologue (the bytes the hook overwrote) and jumps past it (see the history of `sdlexec.c`).

Traps met so far:
* a wrong calling convention unbalances the stack and crashes much later;
* `**(int **)(g + off)` in the decompile is `*I(int *, off)`, one dereference less than it looks;
* jump tables after an indirect `jmp` are disassembled as code and can look like a `ret N`;
* some calls pass a byte with whatever was above it in a register or on the stack; where that is the unit's own address our code can pass the same bits, otherwise it passes the clean value;
* a crash's location: `WINEDEBUG=+loaddll,+seh` gives the faulting address and the modules' load addresses.

The analysis inputs in `work/` come from the player's `ISO.R32`: `work/decomp/ISO.c` (Ghidra's decompile, one `// ==== name @ address` header per function, exported with the scripts in `tools/ghidra/`), `work/tmp/iso/iso.asm` (`objdump -d -M intel --no-show-raw-insn`), `work/tmp/iso/by_addr.txt` (address, name, size of every function) and `work/tmp/iso/live.txt` (the functions a trace saw running).
