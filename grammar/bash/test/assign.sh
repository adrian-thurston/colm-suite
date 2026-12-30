# Assignments and declarations.
a=1
a= b=$c d="e f"g h=$(i)
a+=2
PATH=~/bin:$PATH make -j2 x=1
FOO=1 time make
a[1]=2 b[i + 1]+=3 c["x y"]=4 d[$i]=$j e[f[0]]=5
a=()
a=(1 "two" $three 'fo ur' *.c x=1 [ab]c)
a=([0]=a [1]+=b ["x y"]="z" [$i]= [j + 1]=k)
a+=(
	1 # one

	2 <(b)
)
declare -a a=(1 2) b
declare -r a=1 "$b" c[1]=2 -x
export A=1 B
local x=$(a b) y="$z" >f
readonly
typeset -i n+=1
export "$a"=b $c=d
a=1 export b=(2)
a=b=c
a"b"=c 1a=b a-b=c
