[ -f "$LIBS/libmain.so" ] || fail "This Animal Company version keeps its files somewhere else, so it can't be patched"

say "Closing Animal Company"
am force-stop --user all "$GAME" >/dev/null 2>&1

say "Copying Hamburbur.AC"
OWNER=$(owner "$LIBS")
LABEL=$(label "$LIBS")
put "$WORK/libHamburburAC.so" "$LIBS/libHamburburAC.so" "$OWNER" "$LABEL"

say "Adding the loader"
put "$WORK/libmain_original.so" "$LIBS/libmain_original.so" "$OWNER" "$LABEL"
put "$WORK/libmain.so" "$LIBS/libmain.so" "$OWNER" "$LABEL"
echo "done"
