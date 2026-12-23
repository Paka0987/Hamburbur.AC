if cmp -s "$WORK/libmain.so" "$LIBS/libmain.so" && [ -f "$LIBS/libmain_original.so" ]; then
    echo "loader: yes"
fi
if [ -f "$LIBS/libHamburburAC.so" ]; then
    set -- $(sha256sum "$LIBS/libHamburburAC.so")
    echo "menu: $1"
fi
echo "done"
