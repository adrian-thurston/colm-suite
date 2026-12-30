#!/bin/sh
#
# Runs the tests. Run it with `make check', in the directory above.
#
# NAME.sh       A script. It has to print back as it is, and its outline has to be
#               NAME.exp.
# short.txt     Small scripts, one to a line. The same, with the outlines in
#               short.exp.
# reject.txt    Scripts with errors, one to a line, and where the errors are.
#
# With --update, this writes the .exp files rather than comparing with them. Read
# the changes: they are what the tests check from then on.

cd "$(dirname "$0")" || exit 1

parse=../parsebash
outline=../outline
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

update=
[ "$1" = --update ] && update=yes

# A grammar with more than one way to parse something can take forever.
limit=
command -v timeout >/dev/null && limit="timeout 5"

pass=0
fail=0

ok() {
	pass=$((pass + 1))
}

bad() {
	fail=$((fail + 1))
	printf 'FAIL: %s\n' "$1"
}

# same NAME WANT GOT
same() {
	if cmp -s "$2" "$3"; then
		ok
	else
		bad "$1"
		diff -u "$2" "$3" | head -n 20
	fi
}

# expect NAME.exp GOT
expect() {
	if [ -n "$update" ]; then
		cp "$2" "$1"
	else
		same "$1" "$1" "$2"
	fi
}

for script in *.sh; do
	[ "$script" = run.sh ] && continue
	$limit $parse <"$script" >"$tmp/text"
	same "$script: the text" "$script" "$tmp/text"
	$limit $outline <"$script" >"$tmp/outline"
	expect "${script%.sh}.exp" "$tmp/outline"
done

while IFS= read -r line; do
	case $line in '#: '*) continue ;; esac
	printf '%b' "$line" >"$tmp/script"
	$limit $parse <"$tmp/script" >"$tmp/text"
	same "short.txt: $line" "$tmp/script" "$tmp/text"
	printf '== [%s]\n' "$line" >>"$tmp/short"
	$limit $outline <"$tmp/script" >>"$tmp/short"
done <short.txt
expect short.exp "$tmp/short"

tab=$(printf '\t')
while IFS=$tab read -r where line; do
	case $where in '' | '#'*) continue ;; esac
	printf '%b\n' "$line" >"$tmp/script"
	message=$($limit $parse <"$tmp/script")
	status=$?
	if [ $status = 1 ] && [ "${message#*>:}" = "$where: parse error" ]; then
		ok
	else
		bad "reject.txt: $line: want an error at $where, got status $status, $message"
	fi
done <reject.txt

# Nested commands, right and wrong. These are quick unless the time doubles with
# each level.
nest() {
	n=40
	i=0; while [ $i -lt $n ]; do printf '%s' "$1"; i=$((i + 1)); done
	printf '%s' "$2"
	i=0; while [ $i -lt $n ]; do printf '%s' "$3"; i=$((i + 1)); done
}

# nested OPEN MIDDLE CLOSE MIDDLE-WITH-ERROR
nested() {
	nest "$1" "$2" "$3" >"$tmp/script"
	$limit $parse <"$tmp/script" >"$tmp/text"
	same "nested $1" "$tmp/script" "$tmp/text"

	nest "$1" "$4" "$3" >"$tmp/script"
	$limit $parse <"$tmp/script" >"$tmp/text"
	status=$?
	if [ $status = 1 ]; then
		ok
	else
		bad "nested $1: want an error, got status $status"
	fi
}

nested 'if a; then ' 'b; ' 'fi; ' 'b; done; '
nested 'while { a; } do ' 'b; ' 'done; ' 'b; fi; '
nested 'case a in b) ' 'c; ' 'esac; ' 'c; fi; '
nested 'a() { ' 'b; ' '}; ' ';; '
nested 'a && { ' 'b; ' '}; ' ') '
nested '( ' 'b' ' )' '; '
nested 'a "$(' 'b' ')"' ';;'
nested 'a ${b:-' '$c' '}' '$(;)'

echo "$pass passed, $fail failed"
[ $fail = 0 ]
