#!/bin/sh
#
# Usage: test/run.sh PROGRAM
#
# Runs PROGRAM, parsemakefile.lm compiled, on each makefile in this directory.
# Its output has to be the .exp file, with exit status 0, or 1 for a makefile
# named err_*, which make rejects too. With -p, it has to print the others back
# as they are. The runtime's leak reports go to the output, so they fail a test.
#

prog=$1
dir=$(dirname "$0")
failed=0
total=0

COLM_LEAK_CHECK=1
export COLM_LEAK_CHECK

out=$(mktemp) || exit 1
trap 'unlink "$out"' EXIT

fail()
{
	echo "FAILED: $1: $2"
	failed=$((failed + 1))
}

for mk in "$dir"/*.mk; do
	total=$((total + 1))
	exp=${mk%.mk}.exp

	case $mk in
		*/err_*) status=1 ;;
		*) status=0 ;;
	esac

	"$prog" < "$mk" > "$out" 2>&1
	got=$?
	if [ $got -ne $status ]; then
		fail "$mk" "exit status $got, not $status"
	elif ! diff -u "$exp" "$out"; then
		fail "$mk" "output differs"
	elif [ $status -eq 0 ]; then
		"$prog" -p < "$mk" > "$out" 2>&1
		cmp "$mk" "$out" || fail "$mk" "not printed back as it is"
	fi
done

echo "$((total - failed)) of $total passed"
[ $total -gt 0 ] && [ $failed -eq 0 ]
