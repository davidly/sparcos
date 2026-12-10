#!/bin/bash
#set -x
set -e
pids=()

if [ "$1" == "" ]; then
    optflags="2"
else
    optflags="$1"
fi

script_dir="$(cd -- "$(dirname -- "$0")" && pwd)"

for arg in hidave tprintf tm tmuldiv ttt sieve e tstr targs tbits t tao \
           tcmp ttypes tarray trw trw2 terrno mm_old ttime fileops tpi \
           t_setjmp td tf tap tphi mm ts glob nantst pis tfo sleeptm \
           nqueens nq1d tdir  lenum tex trename triangle fact tld ff \
           an ba fopentst tmmap tgets tenv na termiosf wumpus taux tsqrt tfpnan tunwind \
           mandle printint simple tatomic tpopcnt tregex tsimplef;
do
    echo $arg
    for optflag in 0 1 2 3 fast;
    do
        mkdir -p "bin$optflag"

        if [ "$optflag" != "fast" ]; then
            "$script_dir/m.sh" $arg $optflag &
            pids+=("$!")
        else    
            "$script_dir/m.sh" $arg $optflag
        fi
    done
done

for arg in esp esp7 sievesp tttsp tttusp twindow;
do
    echo $arg
    "$script_dir/ma.sh" $arg
done

for arg in tf128
do
    echo $arg
    "$script_dir/maa.sh" $arg
done

"$script_dir/msparcos.sh"

echo "Waiting for all processes to complete..."
status=0
for pid in "${pids[@]}"; do
    wait "$pid" || status=1
done
exit "$status"
