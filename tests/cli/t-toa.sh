set -u

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
TOA=$ROOT/build/toa
MKPNG=$ROOT/build/test/tools/mkpng
VERSION=$1
WORK=$(mktemp -d /tmp/toa-test.XXXXXX)
trap 'rm -rf "$WORK"' EXIT
PASS=0
FAIL=0

ok() {
	PASS=$((PASS + 1))
	printf 'ok - %s\n' "$1"
}

not_ok() {
	FAIL=$((FAIL + 1))
	printf 'not ok - %s\n' "$1"
}

run() {
	want=$1
	shift
	"$TOA" "$@" >"$WORK/out" 2>"$WORK/err"
	got=$?
	if [ "$got" != "$want" ]; then
		echo "#   toa $*: status $got, $want expected"
		sed 's/^/#   err: /' "$WORK/err"
		return 1
	fi
}

check() {
	desc=$1
	shift
	if "$@"; then ok "$desc"; else not_ok "$desc"; fi
}

has() { grep -qxF -- "$1" "$WORK/out"; }
says() { grep -qF -- "$1" "$WORK/err"; }

mkdir -p "$WORK/src/art" "$WORK/elsewhere"
cat >"$WORK/src/pic.toas" <<'TOAS'
size = 10 9

palette {
	. = clear
	k = 101820
	a = accent ff9900
}

base {
	row = kk........
	row = ..........
	row = ..........
	row = ..........
	row = ..........
	row = ..........
	row = ..........
	row = ..........
	row = a.........
}

anim {
	name = blink
	loop = yes
}

frame {
	ms = 100
}

frame {
	ms = 50
	set = k ff0000
}
TOAS
cat >"$WORK/src/sheet.toas" <<'TOAS'
size = 16 8

palette {
	. = clear
	k = 101820
}

base {
	png = art/sheet.png
}
TOAS
"$MKPNG" "$WORK/src/art/sheet.png" || not_ok "mkpng writes the PNG"

check "--version says the version" \
	eval 'run 0 --version && has "toa $VERSION"'
check "no arguments is a usage error" eval 'run 2 && says "usage:"'
check "an unknown command is a usage error" eval 'run 2 draw x'
check "build writes the .toa next to the .toas" \
	eval 'run 0 build "$WORK/src/pic.toas" && [ -s "$WORK/src/pic.toa" ]'
check "info describes it" eval 'run 0 info "$WORK/src/pic.toa" &&
	has "size: 10x9, 2x2 cells" && has "bits per pixel: 2" &&
	has "tiles: 2" && has "  0 clear" && has "  1 101820" &&
	has "  2 accent, else ff9900" && has "  blink: 100 50 ms, loop"'
check "-o names the output" \
	eval 'run 0 build "$WORK/src/pic.toas" -o "$WORK/other.toa" &&
	cmp -s "$WORK/src/pic.toa" "$WORK/other.toa"'
check "a PNG is found next to the .toas, from anywhere" \
	eval '(cd "$WORK/elsewhere" && run 0 build ../src/sheet.toas) &&
	run 0 info "$WORK/src/sheet.toa" && has "tiles: 1"'
sed 's/row = kk......../row = kk.../' "$WORK/src/pic.toas" >"$WORK/bad.toas"
check "an invalid source is a usage error, with its line" \
	eval 'run 2 build "$WORK/bad.toas" && says "bad.toas: line 10:" &&
	[ ! -e "$WORK/bad.toa" ]'
check "a source that cannot be read fails" \
	eval 'run 1 build "$WORK/none.toas" && says "cannot read"'
sed 's#art/sheet.png#art/none.png#' "$WORK/src/sheet.toas" >"$WORK/src/lost.toas"
check "a PNG that cannot be read fails, with its line" \
	eval 'run 1 build "$WORK/src/lost.toas" && says "lost.toas: line 9: png"'
check "an output that cannot be written fails, and leaves nothing" \
	eval 'run 1 build "$WORK/src/pic.toas" -o "$WORK/no/dir/x.toa" &&
	says "cannot write" && [ ! -e "$WORK/no" ]'
check "info on what is not a .toa is a usage error" \
	eval 'run 2 info "$WORK/src/pic.toas" && says "not a toa file"'

echo "# $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
