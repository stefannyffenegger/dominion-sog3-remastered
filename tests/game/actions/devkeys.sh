# Interface script for scenario.sh: which keys reach which exported function of the game
# (the developers' boxes of HIDDEN_AND_UNUSED.md). Needs DOMINION_EXTERN_TRACE=<file> and
# DEVKEYS_TRACE=<the same file, as a Unix path>. Selects the units in the middle of the
# screen, then presses every letter, digit and function key, alone and with Shift, Ctrl and
# Alt (not Alt+F4 and not Escape), and writes "KEY: functions first called" for each key
# that called something new to $O/keys.txt, with a screenshot (a developer box pauses the
# game; Return closes it). Uses $X, $O, $D from scenario.sh; under mpstate.sh (MP_ACTIONS) it
# plays the joiner (:98) and adds DEVKEYS_GAMES=2 (games that must keep running).
D=${D:-:98}
shot() { if [ -n "$X" ]; then $X shot "$1"; else DISPLAY=$D timeout 10 magick import -window root "$1"; fi; }
sleep ${DEVKEYS_WAIT:-5}
DISPLAY=$D xdotool mousemove 200 120 sleep 0.3 mousedown 1 sleep 0.3 mousemove 320 200 sleep 0.2 mousemove 440 280 sleep 0.4 mouseup 1
sleep 1; DISPLAY=$D xdotool mousemove 320 300
names() { awk -v from="$1" 'NR > from && /^call/ {print $2}' "$DEVKEYS_TRACE" | while read -r n; do awk -v n="$n" '$1 == "extern" && $2 == n {printf "%s ", $3}' "$DEVKEYS_TRACE"; done; }
: > "$O/keys.txt"
for mod in "" shift+ ctrl+ alt+; do
    for k in a b c d e f g h i j k l m n o p q r s t u v w x y z 0 1 2 3 4 5 6 7 8 9 F1 F2 F3 F4 F5 F6 F7 F8 F9 F10 F11 F12; do
        [ "$mod$k" = alt+F4 ] && continue
        n=$(wc -l < "$DEVKEYS_TRACE")
        DISPLAY=$D xdotool key "$mod$k"; sleep 1.2
        got=$(names "$n")
        if [ -n "$got" ]; then
            echo "$mod$k: $got" | tee -a "$O/keys.txt"
            shot "$O/key_$mod$k.png"
            DISPLAY=$D xdotool key Return; sleep 1
        fi
        [ "$(pgrep -cx dominion)" -ge "${DEVKEYS_GAMES:-1}" ] || { echo "$mod$k: a game ended" | tee -a "$O/keys.txt"; break 2; }
    done
done
