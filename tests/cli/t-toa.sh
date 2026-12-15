set -u

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
TOA=$ROOT/build/toa
MKPNG=$ROOT/build/test/tools/mkpng
MKTOAP=$ROOT/build/test/tools/mktoap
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
check "a .toap builds into the same .toa as its .toas" \
	eval '"$MKTOAP" "$WORK/src/pic.toa" "$WORK/src/copy.toap" &&
	run 0 build "$WORK/src/copy.toap" && cmp -s "$WORK/src/pic.toa" "$WORK/src/copy.toa"'
head -c 100 "$WORK/src/copy.toap" >"$WORK/cut.toap"
check "an invalid .toap is a usage error" \
	eval 'run 2 build "$WORK/cut.toap" && says "cut.toap: 100 bytes," &&
	[ ! -e "$WORK/cut.toa" ]'
check "info on what is not a .toa is a usage error" \
	eval 'run 2 info "$WORK/src/pic.toas" && says "not a toa file"'

shown() {
	want=$1
	shift
	TERM=frost "$TOA" "$@" >"$WORK/out" 2>"$WORK/err"
	[ "$?" = "$want" ]
}

payload() {
	tr '\033' '\n' <"$WORK/out" | sed -n 's/^_frost image [0-9]* \(part\|data\) //p' |
		sed 's/\\$//' | tr -d '\n' | base64 -d >"$WORK/payload" 2>/dev/null
	cmp -s "$WORK/payload" "$1"
}

check "show out of frost says the terminal shows no graphics" \
	eval 'TERM=xterm run 1 show "$WORK/src/pic.toa" &&
	says "does not show graphics"'
check "in frost, show sends the drawing whole, in base64" \
	eval 'shown 0 show "$WORK/src/pic.toa" blink && payload "$WORK/src/pic.toa"'
check "and a layer that draws it, 8 by 4, with the animation named" \
	eval 'grep -q "_frost layer \([0-9]*\) above; draw \1 0 0 8 4 anim blink" "$WORK/out"'
check "leaving the cursor under it" \
	eval '[ "$(tr -cd "\n" <"$WORK/out" | wc -c)" -eq 4 ]'
check "a PNG too, in the cells given" \
	eval 'shown 0 show "$WORK/src/art/sheet.png" 10 5 &&
	payload "$WORK/src/art/sheet.png" && grep -q "draw [0-9]* 0 0 10 5" "$WORK/out"'
{ printf 'TOA'; head -c 120000 /dev/urandom; } >"$WORK/big.toa"
check "a big one goes in pieces, which put together are the file" \
	eval 'shown 0 show "$WORK/big.toa" &&
	[ "$(grep -o "_frost image [0-9]* part" "$WORK/out" | wc -l)" -eq 2 ] &&
	payload "$WORK/big.toa"'
check "what is not a .toa, a PNG or a JPEG is a usage error" \
	eval 'shown 2 show "$WORK/src/pic.toas" && grep -q "not a .toa" "$WORK/err"'
check "one number alone is a usage error" \
	eval 'shown 2 show "$WORK/src/pic.toa" 8'
check "a file that cannot be read fails" \
	eval 'shown 1 show "$WORK/none.toa" && grep -q "cannot read" "$WORK/err"'

echo "# $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
