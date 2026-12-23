[ -f "$LIBS/libmain.so" ] || fail "This Animal Company version keeps its files somewhere else, so it can't be patched"

say "Closing Animal Company"
am force-stop --user all "$GAME" >/dev/null 2>&1

FOUND=0
for PLAYER in "$DATA"/*/"$GAME"; do
    [ -d "$PLAYER" ] || continue
    FOUND=1
    say "Copying Hamburbur.AC"
    OWNER=$(owner "$PLAYER")
    LABEL=$(label "$PLAYER")
    for FOLDER in "$PLAYER/files" "$PLAYER/files/nativemods"; do
        [ -d "$FOLDER" ] && continue
        mkdir "$FOLDER" && chown "$OWNER" "$FOLDER" && chmod 755 "$FOLDER" && chcon "$LABEL" "$FOLDER" || fail "Could not make $FOLDER"
    done
    put "$WORK/libHamburburAC.so" "$PLAYER/files/nativemods/libHamburburAC.so" "$OWNER" "$LABEL"
    for MOD in "$PLAYER/files/nativemods"/*.so; do
        NAME=${MOD##*/}
        case "$NAME" in
            libHamburburAC.so) ;;
            libHamburburAC*) rm -f "$MOD" ;;
            *) say "Kept your other mod $NAME" ;;
        esac
    done
done
[ "$FOUND" = 1 ] || fail "Open Animal Company once, close it, then press Patch again"

say "Adding the loader"
OWNER=$(owner "$LIBS")
LABEL=$(label "$LIBS")
put "$WORK/libmain_original.so" "$LIBS/libmain_original.so" "$OWNER" "$LABEL"
put "$WORK/libmain.so" "$LIBS/libmain.so" "$OWNER" "$LABEL"
echo "done"
