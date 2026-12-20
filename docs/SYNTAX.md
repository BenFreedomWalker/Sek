# Sektor syntax tutorial

This document describes the language syntax currently implemented by the Sektor interpreter.

## Comments

A comment starts with `#` and continues to the end of the line.

```sek
# This line is ignored by the interpreter
print "Hello"
```

## Variables

Use `let` to create a variable or replace its value. Variable names normally start with a letter or underscore and may contain letters, digits, and underscores. Numeric-only names are also accepted for compatibility.

```sek
let app_name = "Sample APK"
let version = 3
let app_name = "Another APK"
let 1 = "numeric variable"
print app_name
print version
print 1
```

Variables hold one of three types: numbers, strings, or booleans. A variable can be reassigned to a value of another type.

## Printing

Use `print` followed by an expression.

```sek
print "Hello, world!"
print 42
let greeting = "Welcome"
print greeting
```

## Strings and escapes

Strings use double quotes. Supported escapes are `\\n` for a newline, `\\t` for a tab, `\\"` for a quote, and `\\\\` for a backslash.

```sek
print "First line\\nSecond line"
print "A tab\\there"
```

A string literal cannot contain a physical newline.

## Formatted strings

Prefix a string with `f`. Put an expression inside braces to insert its value.

```sek
let app = "Sektor"
let version = 2
print f"Building {app}, version {version}"
print f"Next version: {version + 1}"
```

Formatted-string placeholders support the same expressions as ordinary expressions. A literal brace is not currently supported.

## Numbers and arithmetic

Numbers are signed integers. Arithmetic operators are:

| Operator | Meaning |
| --- | --- |
| `+` | Addition |
| `-` | Subtraction |
| `*` | Multiplication |
| `/` | Integer division |
| `%` | Remainder |

Multiplication, division, and remainder have higher precedence than addition and subtraction. Parentheses override precedence. Unary `+` and `-` are supported.

```sek
let total = 10 + 5 * 2
print total       # 20
print (10 + 5) * 2 # 30
print 17 % 5      # 2
print -3 + 8      # 5
```

Division by zero and detected integer overflow are errors.

## Booleans

The boolean literals are `true` and `false`. Printing a boolean displays the word `true` or `false`.

```sek
let ready = true
print ready
print false
```

## Comparisons

Comparisons produce a boolean. The supported operators are:

| Operator | Meaning |
| --- | --- |
| `==` | Equal |
| `!=` | Not equal |
| `<` | Less than |
| `<=` | Less than or equal |
| `>` | Greater than |
| `>=` | Greater than or equal |

Numbers are compared numerically; strings are compared lexicographically. Both sides must have the same type.

```sek
print 10 >= 10
print "alpha" < "beta"
print "ready" == "ready"
```

## Logical operators

Use `and`, `or`, and `not` with boolean values.

```sek
let logged_in = true
let has_access = false
print logged_in and not has_access
print logged_in or has_access
```

Logical operators currently evaluate both operands; they do not short-circuit.

## Conditional blocks: if, else, end

An `if` statement runs its indented body when its condition evaluates to `true`. An optional `else` body runs when the condition is `false`. Close every conditional block with `end`.

```sek
let score = 82

if score >= 50
    print "Passed"
else
    print "Failed"
end
```

The condition must be a boolean expression. Indentation is for readability; block boundaries are determined by `else` and `end`, not whitespace.

An `if` can omit `else`:

```sek
if score >= 90
    print "Excellent"
end
```

Conditional blocks can be nested:

```sek
if score >= 50
    if score >= 90
        print "Excellent"
    else
        print "Passed"
    end
else
    print "Try again"
end
```

Every `if` requires exactly one matching `end`. `else` can appear at most once in a conditional block and must belong to an `if`. An `if` condition that is not boolean is an error.

## Script execution

Run a script by passing its path to the interpreter:

```sh
./build/sektor path/to/script.sek
```

The current interpreter reads scripts up to 1 MiB. Statements are separated by newlines.

## While loops: while, endwhile

Use `while` to repeat a block as long as its condition is `true`. The condition is checked before every iteration, so the loop body may change variables used by the condition. Close the block with `endwhile`.

```sek
let count = 0
while count < 3
    print count
    let count = count + 1
endwhile
print "Finished"
```

This prints `0`, `1`, `2`, then `Finished`. The condition must be boolean. A loop may contain conditionals and other loops, and loops may be nested. Every `while` requires one matching `endwhile`.

Make sure the loop can eventually become false. Sektor does not currently provide `break` or `continue`.

