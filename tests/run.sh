#!/bin/sh
set -eu
actual="$(./build/sektor tests/basic.sek | tr -d '\r')"
expected='Building:
Sample APK
Hello
Hello, Sektor!
Welcome to Sektor.
Numeric variable: Hello
20
30
5
2
5
Calculated: 32
30
true
false
true
true
true
true
true
true
passed
else branch
nested else
0
1
2
3
0:0
0:1
1:0
1:1
0
1
2
3
4
for finished
6
4
2
0:0
0:1
1:0
1:1
9
15
Hello, Sektor!
done
120
9
77
[10, 20, 30]
10
30
40
[Sektor, true, 42]
Sektor
[]\n1\n3\nwhile control finished\n0\n2\nfor control finished\n0\n1'
if [ "$actual" != "$expected" ]; then
    printf 'FAIL\nExpected:\n%s\nGot:\n%s\n' "$expected" "$actual" >&2
    exit 1
fi
printf 'PASS: variables, expressions, comparisons, booleans, conditionals, nested blocks, while loops, C-style for loops, functions, and arrays\n'
