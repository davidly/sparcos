#!/bin/bash

for optflag in 0 1 2 3 fast;
do
    mkdir bin"$optflag" 2>/dev/null
    cp /volumes/documents/skydrive/sparcos/c_tests/bin"$optflag"/* bin"$optflag" &
done

for arg in esp esp7 sievesp tttsp tttusp;
do
    cp /volumes/documents/skydrive/sparcos/c_tests/"$arg".elf .
done

echo "Waiting for copies to complete..."
wait
