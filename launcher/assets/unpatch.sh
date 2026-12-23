say "Closing Animal Company"
am force-stop --user all "$GAME" >/dev/null 2>&1

say "Putting the game's own file back"
put "$WORK/libmain_original.so" "$LIBS/libmain.so" "$(owner "$LIBS")" "$(label "$LIBS")"

say "Removing Hamburbur.AC"
rm -f "$LIBS/libmain_original.so" "$LIBS/libHamburburAC.so"
echo "done"
