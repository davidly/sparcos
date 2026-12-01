#!/bin/bash

if [ "$1" = "nested" ]; then
    _sparcosruncmd="../sparcos -h:120 ../c_tests/sparcos.elf"
fi

if [ "$1" = "armos" ]; then
    _sparcosruncmd="../../ArmOS/armos -h:120 ../../ArmOS/bin/sparcos"
fi

if [ "$1" = "rvos" ]; then
    _sparcosruncmd="../../rvos/rvos -h:120 ../../rvos/bin/sparcos.elf"
fi

if [ "$1" = "m68" ]; then
    _sparcosruncmd="../../m68/m68 -h:120 ../../m68/bin/sparcos.elf"
fi

if [ "$_sparcosruncmd" = "" ]; then
    _sparcosruncmd="../sparcos"
fi

outputfile="test_sparcos.txt"
date_time=$(date)
echo "$date_time" >$outputfile

for arg in primes sieve e ttt mm unformatted arrays complexmath recursion int64bits characters;
do
    echo $arg
    for optflag in 0 1 2 3 fast; do
        echo test bin$optflag/$arg >>$outputfile
        $_sparcosruncmd "bin$optflag/$arg.elf" >>$outputfile
    done
done

date_time=$(date)
echo "$date_time" >>$outputfile
unix2dos -f $outputfile

diff --ignore-all-space baseline_$outputfile $outputfile
