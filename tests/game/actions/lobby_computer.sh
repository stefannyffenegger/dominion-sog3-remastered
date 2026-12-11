# a computer player (sourced by tools/mp_test.sh as MP_LOBBY_ACTIONS, before Go): the host
# scrolls the map list down to the three-player maps, picks the first (3_Death Valley), adds
# a computer player in row 3 of the player list and clicks its race once (Darken). With
# LOBBY_SHOTS=DIR, screenshots of both lobbies go there.
for _ in $(seq 14); do host click 553 320; sleep 0.5; done; sleep 2
host click 420 281; sleep 6
host click 130 123; sleep 3
host click 215 123; sleep 3
if [ -n "$LOBBY_SHOTS" ]; then
    host shot "$LOBBY_SHOTS/lobby_computer_h.png"
    join shot "$LOBBY_SHOTS/lobby_computer_j.png"
fi
