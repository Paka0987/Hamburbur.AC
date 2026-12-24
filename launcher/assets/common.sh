say() { echo "step: $1"; }

fail() {
    echo "error: $1"
    exit 1
}

label() {
    set -- $(ls -Zd "$1")
    echo "$1"
}

owner() { stat -c %u:%g "$1"; }

put() {
    rm -f "$2.new"
    cp "$1" "$2.new" && chown "$3" "$2.new" && chmod "${5:-755}" "$2.new" && chcon "$4" "$2.new" && cmp -s "$1" "$2.new" && mv -f "$2.new" "$2" && return
    rm -f "$2.new"
    fail "Could not write $2"
}
