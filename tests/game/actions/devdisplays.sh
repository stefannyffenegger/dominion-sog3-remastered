# Interface script for scenario.sh (Darken 12): the developer keys the shipped interface
# script still reaches (tools/iso/keymap.py): Shift+F follows the one selected unit, Print
# Screen saves the screen to DOMInnnn.bmp, O and P switch the engine's debug drawing on and
# off (debug modes 0x4800 and 0x8000). While the game is paused only Pause gets through, so
# each mode is switched on, then the game paused for its screenshot. With
# DOMINION_EXTERN_TRACE=<file> and DEVKEYS_TRACE=<the same file, as a Unix path>, the
# exported functions each key called first are written to $O/keys.txt.
names() { [ -n "$DEVKEYS_TRACE" ] || return; awk -v from="$1" 'NR > from && /^call/ {print $2}' "$DEVKEYS_TRACE" |
    while read -r n; do awk -v n="$n" '$1 == "extern" && $2 == n {printf "%s ", $3}' "$DEVKEYS_TRACE"; done; }
key() { local n=0; [ -n "$DEVKEYS_TRACE" ] && n=$(wc -l < "$DEVKEYS_TRACE")
    DISPLAY=$D xdotool keydown "$1" sleep 0.15 keyup "$1"; sleep "${2:-1.5}"; echo "$1: $(names "$n")" >> "$O/keys.txt"; }
: > "$O/keys.txt"
sleep 5
DISPLAY=$D xdotool mousemove 415 265 sleep 0.3 mousedown 1 sleep 0.1 mouseup 1; sleep 1  # the vehicle by the plant
DISPLAY=$D xdotool mousemove 320 300
key o 2; key Pause; $X shot "$O/d_o.png"; key Pause; key o 2
key p 2; key Pause; $X shot "$O/d_p.png"; key Pause; key p 2
key Print 2
DISPLAY=$D xdotool keydown shift sleep 0.2 keydown f sleep 0.15 keyup f sleep 0.2 keyup shift; sleep 2
echo "shift+f: $(names 0)" | grep -o "IsoSetFollowUnit" | sed 's/^/shift+f: /' >> "$O/keys.txt"
DISPLAY=$D xdotool mousemove 630 200; sleep 4; DISPLAY=$D xdotool mousemove 320 300  # scrolls away; the view follows back
$X shot "$O/d_follow.png"
