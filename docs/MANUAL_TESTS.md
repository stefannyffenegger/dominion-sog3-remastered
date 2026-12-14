# Manual tests

Quick checks by a person, for what the automated tests (`TESTING.md`) can't do reliably or
at all. Each takes a few minutes. Write the date and the result in the last column when you
check one; a failure goes into an issue.

For two-player checks on one machine: `tools/mp_test.sh setup` once, then two games (or two
machines on one network, which is better). "A" and "B" are the two players.

## Multiplayer

| # | Check | How | Expected | Last checked |
|---|---|---|---|---|
| 1 | Alliance | A selects exactly one of B's units and presses A; B presses Y. | Both see "A requesting alliance with B" and "B formed alliance with A"; with two players the match ends, "MISSION ACCOMPLISHED" for both. (Automated only as a best-effort step of `mp_extras.sh`: the walk to the other side's units fails too often.) | |
| 2 | Breaking an alliance | Three players. A and B ally (as in 1), then A selects one of B's units and presses A again. | "breaking alliance"; B's units take the enemy colour again and the two sides fight. | |
| 3 | Three and four players | Start a match with three, then four players. One leaves (Alt+F4). | All see each other in the lobby and the match; the others play on and the last left wins. | |
| 4 | A real network | Two machines, Linux and Windows if possible; one hosts, the other joins with the "Enter host address" box. | The match starts (several times in a row: the start used to fail when the network was slower than the host's loading), units move in step on both, chat arrives. | |
| 5 | Sending a custom map | Host a custom map the other player doesn't have. | The map is sent (`DPSendFile`) and the match starts on both. | |
| 6 | Waiting for a player | `PauseNetForTaskSwitch=1` under `[Dominion]` in both `Dominion.ini`. During a match B switches to another window for ten seconds. | A's game waits until B comes back, then both go on. Without the setting, nobody waits. | |
| 7 | Chat | T, a line of text, Return, on each side. | The line shows on both screens, in the sender's colour. (`mp_extras.sh` sends chat, but its screenshots are often garbled.) | |
| 8 | Computer players | The host picks a map for three or more, clicks an empty row of the player list, clicks the new player's race twice and its name once (Hard AI), then Go. Play 15 minutes. | A "Hard AI" row appears on both sides with the chosen race; in the match it builds a base, scouts and attacks; both players see its units in the same places. A right click on its name in the lobby removes it. | |

## Single player

| # | Check | How | Expected | Last checked |
|---|---|---|---|---|
| 8 | Radar | A mission where you have a radar station. | The radar shows the map and the units. | |
| 9 | Countdown clock | A mission with a time limit. | The clock counts down on screen; at zero, what the briefing says happens. | |
| 10 | Unit menu | Open the unit menu with several units selected, and on one of your structures. | The several-units title; Sell and Upgrade with their prices. | |
| 11 | Windows | Install with the Windows installer and play the first mission for a few minutes. | Starts, plays, saves and loads like the Linux build. | |
