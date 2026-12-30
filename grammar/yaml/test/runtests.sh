#!/bin/sh
#
# Runs the YAML grammar's test cases.
#
#   test/runtests.sh PROGRAM [NAME.yaml ...]
#
# PROGRAM is parseyaml.lm, compiled. Without names, it runs every case: the
# NAME.yaml files here and in invalid/. What the program prints for NAME.yaml
# has to be the same as NAME.exp.
#
#  * A case here is valid YAML. The program has to exit with 0, and with -p it
#    has to print the input back as it was.
#  * A case in invalid/ isn't. The program has to exit with 1, and NAME.exp is
#    the error, with the line and the column.
#
# In both, the colm runtime must have nothing to say about lost memory.
#

if [ $# -eq 0 ]; then
	echo "usage: $0 PROGRAM [NAME.yaml ...]" >&2
	exit 2
fi

program=$1
shift

if [ ! -x "$program" ]; then
	echo "$0: can't run $program" >&2
	exit 2
fi

dir=$(dirname "$0")
[ $# -gt 0 ] || set -- "$dir"/*.yaml "$dir"/invalid/*.yaml

work=$(mktemp -d) || exit 2
trap 'rm -rf "$work"' EXIT

COLM_LEAK_CHECK=1
export COLM_LEAK_CHECK

cases=0
failed=0

fail()
{
	echo "FAIL $case: $1"
	ok=no
}

for case; do
	cases=$((cases + 1))
	ok=yes

	case $case in
		*invalid/*) want=1 ;;
		*) want=0 ;;
	esac

	"$program" < "$case" > "$work/out" 2>&1
	status=$?

	[ $status -eq $want ] || fail "exit status $status, not $want"
	diff -u "${case%.yaml}.exp" "$work/out" || fail "not the expected output"

	if [ $want -eq 0 ]; then
		"$program" -p < "$case" > "$work/out" 2>&1
		cmp "$case" "$work/out" || fail "-p doesn't give the input back"
	fi

	[ $ok = yes ] || failed=$((failed + 1))
done

echo "$cases cases, $failed failed"
[ $failed -eq 0 ]
