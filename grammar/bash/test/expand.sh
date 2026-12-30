# Variables and substitutions.
echo $x $1 $10 $@ $* $# $? $- $$ $! $_a1.b
echo ${x} ${10} ${@} ${#} ${?} ${-} ${$} ${!}
echo $(a) $(a; b &) $( a | b ) $() "$(a "b $(c 'd')")"
echo $(
	a # one )
	b
)
echo `a b` "`a \"b c\"`" `a \`b \\$x\`` `a | b; c`
echo `if` `a )`
echo ${ a; } ${| b; c; }
echo $((1 + 2)) $((a)) $[3 * 4] "$((x))" $(( ))
echo $((a); (b)) $( (a) )
diff <(a | b) >(c) x<(d)
echo $(case x in a) b;; (c) d;; esac)
$(a)$(b)c
echo "a $x b ${y} $(c "d $e") `f` $((1)) $[2]"
