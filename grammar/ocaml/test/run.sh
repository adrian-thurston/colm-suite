#!/bin/sh
#
# Runs the tests: test/run.sh PROGRAM. Run it from the folder above this one,
# where "make check" does. PROGRAM is parseocaml.lm, compiled.
#
#   NAME.ml, NAME.mli, NAME.mlt   An implementation, an interface or a script.
#                                 The program must print NAME.exp, and with -p,
#                                 if it takes the input, the input itself.
#   NAME.txt                      Each line is an implementation, or for
#                                 NAME_interface.txt an interface, which the
#                                 program must reject. NAME.exp has each line
#                                 with its error message.
#
# What the program printed in a test that fails is left in test/working. When a
# change to it is right, copy it from there to the .exp file.

program=$1
dir=`dirname "$0"`
working=$dir/working
failed=0
count=0

# The program must also not lose any memory of colm's.
COLM_LEAK_CHECK=1
export COLM_LEAK_CHECK

rm -rf "$working"
mkdir -p "$working" || exit 1

# check EXPECTED OUTPUT
check()
{
	count=$((count + 1))
	if diff -u "$1" "$2" > "$working/diff" 2>&1; then
		rm -f "$2"
	else
		failed=$((failed + 1))
		echo "FAILED: $2 differs from $1"
		head -n 20 "$working/diff"
	fi
}

for input in "$dir"/*.ml "$dir"/*.mli "$dir"/*.mlt; do
	file=${input##*/}
	name=${file%.*}
	case $file in
		*.ml)  kind= ;;
		*.mli) kind=-i ;;
		*.mlt) kind=-s ;;
	esac

	"$program" $kind < "$input" > "$working/$name.exp" 2>&1
	status=$?
	case $name in
		bad_*) test $status -eq 1 || echo "exit status $status" >> "$working/$name.exp" ;;
		*) test $status -eq 0 || echo "exit status $status" >> "$working/$name.exp" ;;
	esac
	check "$dir/$name.exp" "$working/$name.exp"

	case $name in
		bad_*) ;;
		*)
			"$program" -p $kind < "$input" > "$working/$file" 2>&1
			check "$input" "$working/$file"
			;;
	esac
done

for input in "$dir"/*.txt; do
	file=${input##*/}
	name=${file%.*}
	case $name in
		*_interface) kind=-i ;;
		*) kind= ;;
	esac

	while IFS= read -r line; do
		printf '%s\n' "$line"
		printf '%s' "$line" | "$program" $kind > /dev/null
		status=$?
		test $status -eq 1 || echo "exit status $status"
	done < "$input" > "$working/$name.exp" 2>&1
	check "$dir/$name.exp" "$working/$name.exp"
done

rm -f "$working/diff"
echo "$count checks, $failed failed"
test $failed -eq 0
