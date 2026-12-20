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

## Conditional blocks: if, elif, else, end

An `if` statement runs its indented body when its condition evaluates to `true`. Add one or more `elif` branches to test further conditions in order; the first matching branch runs. An optional `else` body runs when none of the conditions are `true`. Close every conditional block with `end`.

```sek
let score = 82

if score >= 90
    print "Excellent"
elif score >= 50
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

Every `if` requires exactly one matching `end`. Any number of `elif` branches may appear before an optional `else`; `else` can appear at most once and must be last. Each `if` and `elif` condition must be boolean. Conditions are checked in order, and later branches are skipped after the first match.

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

Use `break` to leave the nearest enclosing loop. Use `continue` to skip the rest of the current iteration and re-check the condition.

## For loops: for, endfor

A `for` loop uses a C-style header with three parts separated by semicolons:

1. Initialization: declare a numeric loop variable with `let`.
2. Condition: a boolean expression checked before each iteration.
3. Update: change a numeric variable after each iteration.

Put the header in parentheses and close the body with `endfor`.

```sek
for (let i = 0; i < 5; i++)
    print i
endfor
```

This prints `0` through `4`. The update can use `++`, `--`, or an assignment:

```sek
for (let i = 10; i > 0; i = i - 2)
    print i
endfor
```

The initializer must declare a numeric variable. The condition must evaluate to a boolean. The update must target an existing numeric variable and produce a number when using assignment. The body can contain conditionals, while loops, and nested for loops. Each `for` requires one matching `endfor`.


## Functions: fn, return, endfn

Define a function with `fn`, give it a name, and list zero or more parameter names in parentheses. The function body ends with `endfn`.

```sek
fn add(a, b)
    return a + b
endfn

print add(4, 5)
```

A function call is an expression: write the function name followed by arguments in parentheses. Arguments are evaluated from left to right and separated by commas. The number of arguments must match the number of parameters.

```sek
fn greet(person)
    print f"Hello, {person}!"
    return "finished"
endfn

let status = greet("Sektor")
print status
```

Use `return expression` to send a value back to the caller. A function may return numbers, strings, or booleans. A function that reaches `endfn` without executing `return` returns numeric `0`.

Calls can be nested and used inside larger expressions. Recursive calls are supported:

```sek
fn factorial(n)
    if n <= 1
        return 1
    end
    return n * factorial(n - 1)
endfn

print factorial(5) # 120
```

Function-local variables and parameters are restored when the function finishes, so they do not overwrite variables in the caller. Functions can read existing global variables. Function declarations are registered before the script runs, so a function can call another function declared later in the file.

Function names and parameter names must be identifiers. Parameters must be unique within a function. Up to 16 parameters and 64 function declarations are supported; call depth is limited to 32. Function declarations cannot be nested. Every function requires one matching `endfn`. `return` is only valid inside a function.

Invalid examples:

```sek
fn broken(a, a) # duplicate parameter
    return a
endfn

print missing(1) # undefined function
return 5         # return outside a function
```


## Arrays: literals, indexing, and assignment

Create an array with square brackets and comma-separated values. Arrays can contain numbers, strings, and booleans. Empty arrays are allowed.

```sek
let numbers = [10, 20, 30]
let empty = []
let mixed = ["Sektor", true, 42]
```

Read an element with a zero-based index in square brackets. The index must be a number within the array's current bounds.

```sek
print numbers[0] # 10
print numbers[2] # 30
```

Change an existing element with indexed assignment:

```sek
numbers[1] = 99
numbers[2] = numbers[0] + numbers[1]
print numbers
```

Printing an array displays its elements between square brackets, separated by commas. Strings are printed without quotation marks. Arrays can be stored in variables, passed to functions as values, and used in expressions through indexing. Array values are shared references: changing an element through one variable is visible through another variable that refers to the same array.

Array indices start at `0`. Negative indices and indices equal to or greater than the array length are errors. Nested arrays are not supported. Each array can contain up to 32 elements, and a script can create up to 64 arrays. Array elements must be numbers, strings, or booleans.

Invalid examples:

```sek
let values = [1, 2]
print values[2]       # out of bounds
values[-1] = 4        # negative index
let nested = [[1, 2]] # nested arrays are unsupported
```

## Loop control: break and continue

`break` exits the nearest enclosing `while` or C-style `for` loop. `continue` skips the rest of the current iteration.

```sek
let count = 0
while count < 10
    let count = count + 1
    if count == 2
        continue
    end
    if count == 5
        break
    end
    print count
endwhile
```

A `while` loop's `continue` re-checks its condition. In a C-style `for` loop, `continue` runs the update expression before checking the condition again:

```sek
for (let i = 0; i < 5; i++)
    if i == 2
        continue
    end
    if i == 4
        break
    end
    print i
endfor
```

Both statements affect only the nearest enclosing loop, and may appear inside nested `if` blocks. A nested loop handles its own loop-control statements. They take no expression or argument and are errors outside a loop.

```sek
break    # invalid: outside a loop
continue # invalid: outside a loop
```
