say "Closing Animal Company"
am force-stop --user all "$GAME" >/dev/null 2>&1

say "Putting the game's own file back"
put "$WORK/libmain_original.so" "$LIBS/libmain.so" "$(owner "$LIBS")" "$(label "$LIBS")"
rm -f "$LIBS/libmain_original.so"

say "Removing Hamburbur.AC"
for PLAYER in "$DATA"/*/"$GAME"; do
    rm -f "$PLAYER/files/nativemods/libHamburburAC.so"
done
echo "done"
