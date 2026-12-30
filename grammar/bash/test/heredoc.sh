# Here-documents.
cat <<END
a $b ${c:-d} $(e "f") `g` $((h + 1)) $[1]
	"not a quote" 'nor this' \$x $ \` \\ $"a"
END
cat <<'END'
a $b $(
END
cat <<"A B"C
a ${
A BC
cat <<\END
$a
END
cat <<-END
	a
		$b
	END
cat <<END
	END
 END
END
cat <<A <<'B' >c; d
1 $a
A
2 $a
B
cat <<END | while read a; do b; done
x
END
if a <<A && b <<B; then
in a
A
in b
B
	c <<C
in c
C
fi
f() {
	cat <<END

$1

END
}
cat <<END
$(cat <<INNER
$a
INNER
)
END
a=$(b <<END
c
END
)
case $(a <<END
b
END
) in
	c) d <<END ;;
e
END
esac
cat <<END
a\
END
END
cat <<END 2>/dev/null
END
cat 3<<END <<<a
${b:-'c'} ${b:-'}'}
END
cat <<END
cut off by $(the end)
of the input
