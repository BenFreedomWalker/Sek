#!/bin/sh
set -eu
actual="$(./build/sek tests/basic.sek | tr -d '\r')"
expected='Building:
Sample APK
Hello
Hello, Sek!
Welcome to Sek.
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
Hello, Sek!
done
120
9
77
[10, 20, 30]
10
30
40
[Sek, true, 42]
Sek
[]
1
3
4
while control finished
0
2
for control finished
0
1
C
nested elif'
if [ "$actual" != "$expected" ]; then
    printf 'FAIL\nExpected:\n%s\nGot:\n%s\n' "$expected" "$actual" >&2
    exit 1
fi
printf 'PASS: variables, expressions, comparisons, booleans, conditionals, nested blocks, while loops, C-style for loops, functions, arrays, loop control, and elif condition chains\n'
