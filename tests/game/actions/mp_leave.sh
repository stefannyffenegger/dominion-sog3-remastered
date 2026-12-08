# a player leaves (MP_MAP_ROW=1, DOMINION_ISO_STATELOG_ORDERS=6 and _UNITS=1): a minute into
# the match the joiner closes its game with Alt+F4. The host plays on alone, and with no
# other player left it wins: the statistics screen follows.
. tests/game/actions/mp_lib.sh
sleep 60
DISPLAY=:98 xdotool keydown alt sleep 0.2 keydown F4 sleep 0.15 keyup F4 sleep 0.2 keyup alt; sleep 3
clean :98 "$O/${C}_leave_j.png"; sleep 10; clean :99 "$O/${C}_leave_h.png"
echo "joiner left"
