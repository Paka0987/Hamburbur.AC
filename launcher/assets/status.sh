if cmp -s "$WORK/libmain.so" "$LIBS/libmain.so" && [ -f "$LIBS/libmain_original.so" ]; then
    echo "loader: yes"
fi
for PLAYER in "$DATA"/*/"$GAME"; do
    MOD="$PLAYER/files/nativemods/libHamburburAC.so"
    [ -d "$PLAYER" ] || continue
    if [ -f "$MOD" ]; then
        set -- $(sha256sum "$MOD")
        echo "menu: $1"
    else
        echo "menu: none"
    fi
done
echo "done"
