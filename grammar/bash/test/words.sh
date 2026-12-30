# Words, quotes and comments.
echo plain-word a.b/c:d,e%f a#b	tab # a comment
echo 'single $x "q" `c`' "double 'q' \"e\" \$x \\" $'ansi \'q\' \n' $"translated $x"
echo a'b'"c"d$e"f"
echo \# \  \" \' a\ b \$x
echo one \
	two th\
ree
echo * ?.c [a-z]* [!x]?? a*b? {a,b}{1..3} ~ ~user/x
echo @(a|b*)c +([0-9]) x?(.bak) !(*.o|"a b") *(a|(b|c)$x)
echo if then { } ! [[ ]] time a=b a[1]=2 = == +
echo $ $% a$ "$" "a$" '$'

  # an indented comment
"quoted name" a
$cmd a
./dir/$x/run -v --flag=$y -o"$z"
if"x" a
if$x
[ -f "$x" -a a = b ]
echo é ü "日本"
