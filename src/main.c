#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>
#endif

#define MAX_TOKENS 4096
#define MAX_VARS 256
#define MAX_NAME 64
#define MAX_VALUE 4096

typedef enum {
    T_EOF, T_NEWLINE, T_IDENT, T_NUMBER, T_STRING, T_FSTRING,
    T_EQUAL, T_EQEQ, T_NE, T_LT, T_LE, T_GT, T_GE, T_SEMI, T_COMMA, T_INC, T_DEC,
    T_PLUS, T_MINUS, T_STAR, T_SLASH, T_PERCENT, T_LPAREN, T_RPAREN, T_LBRACKET, T_RBRACKET
} SekTokenType;

typedef struct { SekTokenType type; char text[MAX_VALUE]; unsigned line; } Token;
typedef enum { V_NUMBER, V_STRING, V_BOOL, V_ARRAY } ValueType;
typedef struct { ValueType type; long number; char string[MAX_VALUE]; } Value;
typedef struct { char name[MAX_NAME]; Value value; } Variable;
#define MAX_ARRAYS 64
#define MAX_ARRAY_ITEMS 32
typedef struct { size_t length; Value items[MAX_ARRAY_ITEMS]; } Array;
static Array arrays[MAX_ARRAYS];
static size_t array_count;
#define MAX_FUNCTIONS 64
#define MAX_PARAMS 16
#define MAX_CALL_DEPTH 32
typedef struct {
    char name[MAX_NAME];
    char params[MAX_PARAMS][MAX_NAME];
    size_t param_count, body_start, body_end;
    unsigned line;
} Function;

static Function functions[MAX_FUNCTIONS];
static size_t function_count;
static unsigned call_depth;
static int returning;
static Value return_value;
typedef enum { LOOP_NONE, LOOP_BREAK, LOOP_CONTINUE } LoopSignal;
static LoopSignal loop_signal;
static unsigned loop_depth;

static Token tokens[MAX_TOKENS];
static size_t token_count;
static Variable vars[MAX_VARS];
static size_t var_count;
static const char *source_name;
static size_t pos;

static void fail(unsigned line, const char *message) {
    fprintf(stderr, "%s:%u: error: %s\n", source_name, line, message);
    exit(EXIT_FAILURE);
}

static void add_token(SekTokenType type, const char *text, size_t length, unsigned line) {
    if (token_count >= MAX_TOKENS) fail(line, "too many tokens in script");
    if (length >= MAX_VALUE) fail(line, "token is too long");
    Token *t = &tokens[token_count++];
    t->type = type;
    t->line = line;
    if (text && length) memcpy(t->text, text, length);
    t->text[length] = '\0';
}

static void tokenize(const char *src) {
    unsigned line = 1;
    token_count = 0;
    while (*src) {
        if (*src == ' ' || *src == '\t' || *src == '\r') { src++; continue; }
        if (*src == '\n') { add_token(T_NEWLINE, "", 0, line++); src++; continue; }
        if (*src == '#') { while (*src && *src != '\n') src++; continue; }
        SekTokenType op = T_EOF;
        if (src[0] == '+' && src[1] == '+') { add_token(T_INC, src, 2, line); src += 2; continue; }
        if (src[0] == '-' && src[1] == '-') { add_token(T_DEC, src, 2, line); src += 2; continue; }
        if (src[0] == '=' && src[1] == '=') { add_token(T_EQEQ, src, 2, line); src += 2; continue; }
        if (src[0] == '!' && src[1] == '=') { add_token(T_NE, src, 2, line); src += 2; continue; }
        if (src[0] == '<' && src[1] == '=') { add_token(T_LE, src, 2, line); src += 2; continue; }
        if (src[0] == '>' && src[1] == '=') { add_token(T_GE, src, 2, line); src += 2; continue; }
        switch (*src) {
            case '=': op = T_EQUAL; break;
            case '<': op = T_LT; break;
            case '>': op = T_GT; break;
            case '+': op = T_PLUS; break;
            case '-': op = T_MINUS; break;
            case '*': op = T_STAR; break;
            case '/': op = T_SLASH; break;
            case '%': op = T_PERCENT; break;
            case '(': op = T_LPAREN; break;
            case ')': op = T_RPAREN; break;
            case '[': op = T_LBRACKET; break;
            case ']': op = T_RBRACKET; break;
            case ';': op = T_SEMI; break;
            case ',': op = T_COMMA; break;
            default: break;
        }
        if (op != T_EOF) { add_token(op, src, 1, line); src++; continue; }
        if (*src == '"' || (*src == 'f' && src[1] == '"')) {
            SekTokenType type = *src == 'f' ? T_FSTRING : T_STRING;
            if (type == T_FSTRING) src++;
            char value[MAX_VALUE]; size_t n = 0; src++;
            while (*src && *src != '"') {
                char c = *src++;
                if (c == '\n') fail(line, "newline inside string literal");
                if (c == '\\') {
                    if (!*src) fail(line, "unterminated escape sequence");
                    c = *src++;
                    if (c == 'n') c = '\n';
                    else if (c == 't') c = '\t';
                    else if (c != '"' && c != '\\') fail(line, "unknown escape sequence");
                }
                if (n + 1 >= sizeof(value)) fail(line, "string literal is too long");
                value[n++] = c;
            }
            if (*src != '"') fail(line, "unterminated string literal");
            src++;
            add_token(type, value, n, line);
            continue;
        }
        if (isdigit((unsigned char)*src)) {
            const char *start = src++;
            while (isdigit((unsigned char)*src)) src++;
            add_token(T_NUMBER, start, (size_t)(src - start), line);
            continue;
        }
        if (isalpha((unsigned char)*src) || *src == '_') {
            const char *start = src++;
            while (isalnum((unsigned char)*src) || *src == '_') src++;
            add_token(T_IDENT, start, (size_t)(src - start), line);
            continue;
        }
        fail(line, "unexpected character");
    }
    add_token(T_EOF, "", 0, line);
}

static Token *peek(void) { return &tokens[pos]; }
static Token *take(void) { return &tokens[pos++]; }

static Variable *find_var(const char *name) {
    for (size_t i = 0; i < var_count; i++)
        if (strcmp(vars[i].name, name) == 0) return &vars[i];
    return NULL;
}

static Value number_value(long n) {
    Value v; v.type = V_NUMBER; v.number = n; v.string[0] = '\0'; return v;
}

static Value string_value(const char *s) {
    Value v; v.type = V_STRING; v.number = 0;
    snprintf(v.string, sizeof(v.string), "%s", s); return v;
}

static void append_text(char *out, size_t *length, const char *text, unsigned line) {
    size_t n = strlen(text);
    if (*length + n >= MAX_VALUE) fail(line, "formatted string is too long");
    memcpy(out + *length, text, n);
    *length += n;
    out[*length] = '\0';
}

static Value parse_expression(void);
static Value require_number(Value v, unsigned line);
static Value parse_arithmetic(void);
static Value resolve_fstring(Token *t);
static Value call_function(Function *fn, Value *args, size_t arg_count);
static Function *find_function(const char *name);

static Value parse_primary(void) {
    Token *t = take();
    if (t->type == T_NUMBER) {
        char *end = NULL;
        long n = strtol(t->text, &end, 10);
        if (!end || *end) fail(t->line, "invalid integer");
        return number_value(n);
    }
    if (t->type == T_IDENT && strcmp(t->text, "true") == 0) {
        Value v = number_value(1); v.type = V_BOOL; return v;
    }
    if (t->type == T_IDENT && strcmp(t->text, "false") == 0) {
        Value v = number_value(0); v.type = V_BOOL; return v;
    }
    if (t->type == T_IDENT && strcmp(t->text, "not") == 0) {
        Value v = parse_primary();
        if (v.type != V_BOOL) fail(t->line, "'not' requires a boolean");
        v.number = !v.number; return v;
    }
    if (t->type == T_IDENT && peek()->type == T_LPAREN) {
        Function *fn = find_function(t->text);
        if (!fn) fail(t->line, "undefined function");
        take();
        Value args[MAX_PARAMS];
        size_t count = 0;
        if (peek()->type != T_RPAREN) {
            for (;;) {
                if (count >= MAX_PARAMS) fail(t->line, "too many function arguments");
                args[count++] = parse_expression();
                if (peek()->type != T_COMMA) break;
                take();
            }
        }
        if (peek()->type != T_RPAREN) fail(peek()->line, "expected ')' after function arguments");
        take();
        return call_function(fn, args, count);
    }
    if (t->type == T_IDENT) {
        Variable *v = find_var(t->text);
        if (!v) fail(t->line, "undefined variable");
        Value value = v->value;
        if (peek()->type == T_LBRACKET) {
            if (value.type != V_ARRAY) fail(t->line, "indexing requires an array");
            take();
            Value index = require_number(parse_expression(), t->line);
            if (peek()->type != T_RBRACKET) fail(peek()->line, "expected ']' after array index");
            take();
            if (index.number < 0 || (unsigned long)index.number >= arrays[value.number].length)
                fail(t->line, "array index out of bounds");
            return arrays[value.number].items[index.number];
        }
        return value;
    }
    if (t->type == T_LBRACKET) {
        if (array_count >= MAX_ARRAYS) fail(t->line, "too many arrays");
        size_t id = array_count++;
        arrays[id].length = 0;
        if (peek()->type != T_RBRACKET) {
            for (;;) {
                if (arrays[id].length >= MAX_ARRAY_ITEMS) fail(t->line, "array has too many elements");
                Value item = parse_expression();
                if (item.type == V_ARRAY) fail(t->line, "nested arrays are not supported");
                arrays[id].items[arrays[id].length++] = item;
                if (peek()->type != T_COMMA) break;
                take();
            }
        }
        if (peek()->type != T_RBRACKET) fail(peek()->line, "expected ']' after array elements");
        take();
        Value value = number_value((long)id); value.type = V_ARRAY; return value;
    }
    if (t->type == T_LPAREN) {
        Value v = parse_expression();
        if (peek()->type != T_RPAREN) fail(peek()->line, "expected ')'");
        take();
        return v;
    }
    if (t->type == T_MINUS || t->type == T_PLUS) {
        Value v = parse_primary();
        if (v.type != V_NUMBER) fail(t->line, "unary arithmetic requires a number");
        if (t->type == T_MINUS) {
            if (v.number == LONG_MIN) fail(t->line, "integer overflow");
            v.number = -v.number;
        }
        return v;
    }
    if (t->type == T_STRING) return string_value(t->text);
    if (t->type == T_FSTRING) return resolve_fstring(t);
    fail(t->line, "expected a number, string, variable, or '('");
    return number_value(0);
}

static Value require_number(Value v, unsigned line) {
    if (v.type != V_NUMBER) fail(line, "arithmetic requires numeric values");
    return v;
}

static Value parse_product(void) {
    Value left = parse_primary();
    while (peek()->type == T_STAR || peek()->type == T_SLASH || peek()->type == T_PERCENT) {
        Token *op = take();
        Value right = require_number(parse_primary(), op->line);
        left = require_number(left, op->line);
        if (op->type == T_STAR) {
            if (right.number && (left.number > LONG_MAX / right.number || left.number < LONG_MIN / right.number))
                fail(op->line, "integer overflow");
            left.number *= right.number;
        } else {
            if (right.number == 0) fail(op->line, "division by zero");
            if (left.number == LONG_MIN && right.number == -1) fail(op->line, "integer overflow");
            left.number = op->type == T_SLASH ? left.number / right.number : left.number % right.number;
        }
    }
    return left;
}

static Value parse_arithmetic(void) {
    Value left = parse_product();
    while (peek()->type == T_PLUS || peek()->type == T_MINUS) {
        Token *op = take();
        Value right = require_number(parse_product(), op->line);
        left = require_number(left, op->line);
        if (op->type == T_PLUS) {
            if ((right.number > 0 && left.number > LONG_MAX - right.number) ||
                (right.number < 0 && left.number < LONG_MIN - right.number))
                fail(op->line, "integer overflow");
            left.number += right.number;
        } else {
            if ((right.number < 0 && left.number > LONG_MAX + right.number) ||
                (right.number > 0 && left.number < LONG_MIN + right.number))
                fail(op->line, "integer overflow");
            left.number -= right.number;
        }
    }
    return left;
}

static Value parse_comparison(void) {
    Value left = parse_arithmetic();
    SekTokenType op = peek()->type;
    if (op != T_EQEQ && op != T_NE && op != T_LT && op != T_LE && op != T_GT && op != T_GE)
        return left;
    Token *token = take();
    Value right = parse_arithmetic();
    int result;
    if (left.type != right.type) fail(token->line, "comparison requires values of the same type");
    if (left.type == V_STRING) result = strcmp(left.string, right.string);
    else result = (left.number > right.number) - (left.number < right.number);
    int truth = op == T_EQEQ ? result == 0 : op == T_NE ? result != 0 :
                op == T_LT ? result < 0 : op == T_LE ? result <= 0 :
                op == T_GT ? result > 0 : result >= 0;
    Value value = number_value(truth); value.type = V_BOOL; return value;
}

static Value parse_expression(void) {
    Value left = parse_comparison();
    while (peek()->type == T_IDENT &&
           (strcmp(peek()->text, "and") == 0 || strcmp(peek()->text, "or") == 0)) {
        Token *op = take();
        if (left.type != V_BOOL) fail(op->line, "logical operators require booleans");
        Value right = parse_comparison();
        if (right.type != V_BOOL) fail(op->line, "logical operators require booleans");
        left.number = strcmp(op->text, "and") == 0
            ? (left.number && right.number) : (left.number || right.number);
        left.type = V_BOOL;
    }
    return left;
}

static void value_to_text(Value value, char *out, size_t size) {
    if (value.type == V_STRING) snprintf(out, size, "%s", value.string);
    else if (value.type == V_BOOL) snprintf(out, size, "%s", value.number ? "true" : "false");
    else if (value.type == V_ARRAY) {
        size_t used = 0;
        int n = snprintf(out, size, "[");
        if (n < 0 || (size_t)n >= size) return;
        used = (size_t)n;
        for (size_t i = 0; i < arrays[value.number].length; i++) {
            char item[MAX_VALUE];
            value_to_text(arrays[value.number].items[i], item, sizeof(item));
            n = snprintf(out + used, size - used, "%s%s", i ? ", " : "", item);
            if (n < 0 || (size_t)n >= size - used) return;
            used += (size_t)n;
        }
        snprintf(out + used, size - used, "]");
    } else snprintf(out, size, "%ld", value.number);
}

static Value resolve_fstring(Token *t) {
    char out[MAX_VALUE] = "";
    size_t length = 0;
    const char *p = t->text;
    while (*p) {
        if (*p != '{') {
            char literal[2] = {*p++, '\0'};
            append_text(out, &length, literal, t->line);
            continue;
        }
        const char *start = ++p;
        while (*p && *p != '}') p++;
        if (*p != '}') fail(t->line, "unterminated f-string expression");
        size_t n = (size_t)(p - start);
        if (!n || n >= MAX_VALUE) fail(t->line, "invalid f-string expression");
        char expression[MAX_VALUE];
        memcpy(expression, start, n);
        expression[n] = '\0';

        Token *saved = (Token *)malloc(token_count * sizeof(Token));
        if (!saved) { perror("sek: malloc"); exit(EXIT_FAILURE); }
        size_t saved_count = token_count, saved_pos = pos;
        memcpy(saved, tokens, token_count * sizeof(Token));
        tokenize(expression);
        pos = 0;
        Value v;
        if (peek()->type == T_NUMBER && tokens[1].type == T_EOF) {
            Variable *numeric_name = find_var(peek()->text);
            if (numeric_name) {
                v = numeric_name->value;
                take();
            } else {
                v = parse_expression();
            }
        } else {
            v = parse_expression();
        }
        if (peek()->type != T_EOF) fail(t->line, "invalid f-string expression");
        char rendered[MAX_VALUE];
        value_to_text(v, rendered, sizeof(rendered));
        append_text(out, &length, rendered, t->line);
        memcpy(tokens, saved, saved_count * sizeof(Token));
        token_count = saved_count;
        pos = saved_pos;
        free(saved);
        p++;
    }
    return string_value(out);
}

static Value resolve_token(Token *t) {
    if (t->type == T_FSTRING) return resolve_fstring(t);
    if (t->type == T_STRING) return string_value(t->text);
    if (t->type == T_IDENT) {
        Variable *v = find_var(t->text);
        if (!v) fail(t->line, "undefined variable");
        return v->value;
    }
    if (t->type == T_NUMBER) return number_value(strtol(t->text, NULL, 10));
    fail(t->line, "expected a value");
    return number_value(0);
}

/*
 * Execute a system command.
 * Returns the child's exit status, or -1 if process creation/waiting fails.
 * When show_output is zero, stdout and stderr are redirected to the null device.
 */
static int sek_exec(const char *command, int show_output) {
    if (!command || !*command) return -1;

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa;
    HANDLE read_pipe = NULL, write_pipe = NULL, null_handle = NULL;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char *cmdline;
    const char *shell;
    size_t length;
    DWORD exit_code = 1;
    BOOL created;

    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    if (show_output) {
        if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0))
            return -1;
        if (!SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0)) {
            CloseHandle(read_pipe);
            CloseHandle(write_pipe);
            return -1;
        }
    } else {
        null_handle = CreateFileA(
            "NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
            &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL
        );
        if (null_handle == INVALID_HANDLE_VALUE)
            return -1;
    }

    shell = getenv("COMSPEC");
    if (!shell || !*shell) shell = "cmd.exe";

    length = strlen(shell) + strlen(command) + 16;
    cmdline = (char *)malloc(length);
    if (!cmdline) {
        if (read_pipe) CloseHandle(read_pipe);
        if (write_pipe) CloseHandle(write_pipe);
        if (null_handle) CloseHandle(null_handle);
        return -1;
    }

    snprintf(cmdline, length, "\"%s\" /D /S /C \"%s\"", shell, command);

    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = show_output ? write_pipe : null_handle;
    si.hStdError = show_output ? write_pipe : null_handle;

    created = CreateProcessA(
        NULL, cmdline, NULL, NULL, TRUE, CREATE_NO_WINDOW,
        NULL, NULL, &si, &pi
    );
    free(cmdline);

    if (write_pipe) CloseHandle(write_pipe);
    if (null_handle) CloseHandle(null_handle);

    if (!created) {
        if (read_pipe) CloseHandle(read_pipe);
        return -1;
    }

    if (show_output) {
        char buffer[4096];
        DWORD bytes_read;
        while (ReadFile(read_pipe, buffer, sizeof(buffer), &bytes_read, NULL)
               && bytes_read != 0) {
            if (fwrite(buffer, 1, (size_t)bytes_read, stdout) != bytes_read)
                break;
            fflush(stdout);
        }
        CloseHandle(read_pipe);
    }

    if (WaitForSingleObject(pi.hProcess, INFINITE) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &exit_code);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)exit_code;
#else
    pid_t pid = fork();
    int status;

    if (pid < 0) return -1;

    if (pid == 0) {
        if (!show_output) {
            int devnull = open("/dev/null", O_WRONLY);
            if (devnull >= 0) {
                (void)dup2(devnull, STDOUT_FILENO);
                (void)dup2(devnull, STDERR_FILENO);
                close(devnull);
            }
        }

        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        _exit(127);
    }

    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }

    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
#endif
}

static SekTokenType execute_block(int nested);

static Function *find_function(const char *name) {
    for (size_t i = 0; i < function_count; i++)
        if (strcmp(functions[i].name, name) == 0) return &functions[i];
    return NULL;
}

static void register_functions(void) {
    function_count = 0;
    for (size_t i = 0; i < token_count; i++) {
        if (tokens[i].type != T_IDENT || strcmp(tokens[i].text, "fn") != 0) continue;
        Token *name = &tokens[++i];
        if (name->type != T_IDENT) fail(name->line, "fn expects a function name");
        if (find_function(name->text)) fail(name->line, "function already defined");
        if (function_count >= MAX_FUNCTIONS) fail(name->line, "too many functions");
        Function *fn = &functions[function_count++];
        memset(fn, 0, sizeof(*fn));
        if (strlen(name->text) >= MAX_NAME) fail(name->line, "function name is too long");
        strcpy(fn->name, name->text);
        fn->line = name->line;
        if (tokens[i + 1].type != T_LPAREN) fail(name->line, "expected '(' after function name");
        i += 2;
        if (tokens[i].type != T_RPAREN) {
            for (;;) {
                Token *param = &tokens[i++];
                if (param->type != T_IDENT) fail(param->line, "expected parameter name");
                if (fn->param_count >= MAX_PARAMS) fail(param->line, "too many function parameters");
                if (strlen(param->text) >= MAX_NAME) fail(param->line, "parameter name is too long");
                for (size_t p = 0; p < fn->param_count; p++)
                    if (strcmp(fn->params[p], param->text) == 0) fail(param->line, "duplicate parameter name");
                strcpy(fn->params[fn->param_count++], param->text);
                if (tokens[i].type != T_COMMA) break;
                i++;
            }
        }
        if (tokens[i].type != T_RPAREN) fail(name->line, "expected ')' after parameters");
        i++;
        if (tokens[i].type != T_NEWLINE) fail(name->line, "expected newline after function header");
        fn->body_start = i + 1;
        size_t end = fn->body_start;
        while (end < token_count && !(tokens[end].type == T_IDENT &&
               strcmp(tokens[end].text, "endfn") == 0)) {
            if (tokens[end].type == T_IDENT && strcmp(tokens[end].text, "fn") == 0)
                fail(tokens[end].line, "nested function declarations are not supported");
            end++;
        }
        if (end >= token_count) fail(name->line, "missing 'endfn' for function");
        fn->body_end = end;
    }
}

static Value call_function(Function *fn, Value *args, size_t arg_count) {
    if (arg_count != fn->param_count) fail(fn->line, "function argument count does not match parameters");
    if (call_depth >= MAX_CALL_DEPTH) fail(fn->line, "maximum function call depth exceeded");
    if (fn->param_count > MAX_PARAMS) fail(fn->line, "invalid function parameter count");
    Variable *saved_vars = malloc(sizeof(vars));
    if (!saved_vars) { perror("sek: malloc"); exit(EXIT_FAILURE); }
    memcpy(saved_vars, vars, sizeof(vars));
    size_t saved_count = var_count;
    size_t saved_pos = pos;
    int saved_returning = returning;
    Value saved_return_value = return_value;
    unsigned saved_loop_depth = loop_depth;
    LoopSignal saved_loop_signal = loop_signal;

    for (size_t i = 0; i < fn->param_count; i++) {
        Variable *v = find_var(fn->params[i]);
        if (!v) {
            if (var_count >= MAX_VARS) fail(fn->line, "too many variables");
            v = &vars[var_count++];
            strcpy(v->name, fn->params[i]);
        }
        v->value = args[i];
    }

    returning = 0;
    return_value = number_value(0);
    loop_depth = 0;
    loop_signal = LOOP_NONE;
    call_depth++;
    pos = fn->body_start;
    execute_block(1);
    if (!returning && (peek()->type != T_IDENT || strcmp(peek()->text, "endfn") != 0))
        fail(fn->line, "invalid function terminator");
    Value result = returning ? return_value : number_value(0);
    call_depth--;

    memcpy(vars, saved_vars, sizeof(vars));
    var_count = saved_count;
    free(saved_vars);
    pos = saved_pos;
    returning = saved_returning;
    return_value = saved_return_value;
    loop_depth = saved_loop_depth;
    loop_signal = saved_loop_signal;
    return result;
}

static size_t find_loop_end(size_t start, unsigned line, const char *opening) {
    const char *stack[MAX_TOKENS];
    size_t depth = 1;
    stack[0] = opening;
    for (size_t i = start; i < token_count; i++) {
        if (tokens[i].type != T_IDENT) continue;
        if (strcmp(tokens[i].text, "while") == 0 || strcmp(tokens[i].text, "for") == 0) {
            if (depth >= MAX_TOKENS) fail(line, "loop nesting is too deep");
            stack[depth++] = tokens[i].text;
        } else if (strcmp(tokens[i].text, "endwhile") == 0 || strcmp(tokens[i].text, "endfor") == 0) {
            const char *expected = strcmp(tokens[i].text, "endwhile") == 0 ? "while" : "for";
            if (depth == 0 || strcmp(stack[depth - 1], expected) != 0)
                fail(tokens[i].line, "mismatched loop terminator");
            depth--;
            if (depth == 0) return i;
        }
    }
    fail(line, opening[0] == 'f' ? "missing 'endfor' for for loop" : "missing 'endwhile' for while loop");
    return token_count - 1;
}

static SekTokenType skip_branch(void) {
    unsigned depth = 0;
    while (peek()->type != T_EOF) {
        if (peek()->type == T_IDENT) {
            if (strcmp(peek()->text, "if") == 0) depth++;
            else if (strcmp(peek()->text, "end") == 0) {
                if (depth == 0) return T_EOF;
                depth--;
            } else if (depth == 0 &&
                       (strcmp(peek()->text, "elif") == 0 ||
                        strcmp(peek()->text, "else") == 0)) {
                return T_IDENT;
            }
        }
        take();
    }
    fail(peek()->line, "missing 'end' for if block");
    return T_EOF;
}

static void skip_if_end(void) {
    unsigned depth = 0;
    while (peek()->type != T_EOF) {
        if (peek()->type == T_IDENT) {
            if (strcmp(peek()->text, "if") == 0) depth++;
            else if (strcmp(peek()->text, "end") == 0) {
                if (depth == 0) { take(); return; }
                depth--;
            }
        }
        take();
    }
    fail(peek()->line, "missing 'end' for if block");
}

static SekTokenType execute_block(int nested) {
    while (peek()->type != T_EOF) {
        if (returning || loop_signal != LOOP_NONE) return T_EOF;
        if (peek()->type == T_NEWLINE) { take(); continue; }
        if (peek()->type == T_IDENT &&
            (strcmp(peek()->text, "elif") == 0 || strcmp(peek()->text, "else") == 0 || strcmp(peek()->text, "end") == 0 ||
             strcmp(peek()->text, "endwhile") == 0 || strcmp(peek()->text, "endfor") == 0 ||
             strcmp(peek()->text, "endfn") == 0)) {
            if (!nested) fail(peek()->line, "unexpected block terminator");
            return peek()->type;
        }
        Token *command = take();
        if (command->type != T_IDENT) fail(command->line, "expected a statement");

        if (strcmp(command->text, "fn") == 0) {
            Function *fn = find_function(peek()->text);
            if (!fn) fail(command->line, "invalid function declaration");
            pos = fn->body_end + 1;
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "expected newline after endfn");
        } else if (strcmp(command->text, "break") == 0 || strcmp(command->text, "continue") == 0) {
            if (!loop_depth) fail(command->line, "loop control used outside a loop");
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "unexpected token after loop control");
            if (peek()->type == T_NEWLINE) take();
            loop_signal = strcmp(command->text, "break") == 0 ? LOOP_BREAK : LOOP_CONTINUE;
            return T_EOF;
        } else if (strcmp(command->text, "return") == 0) {
            if (!call_depth) fail(command->line, "return used outside a function");
            return_value = parse_expression();
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "unexpected token after return");
            returning = 1;
            return T_EOF;
        } else if (strcmp(command->text, "while") == 0) {
            size_t condition_pos = pos;
            Value initial = parse_expression();
            if (initial.type != V_BOOL) fail(command->line, "while condition must be boolean");
            if (peek()->type != T_NEWLINE) fail(peek()->line, "expected newline after while condition");
            take();
            size_t body_start = pos;
            size_t loop_end = find_loop_end(body_start, command->line, "while");

            for (;;) {
                pos = condition_pos;
                Value condition = parse_expression();
                if (condition.type != V_BOOL) fail(command->line, "while condition must be boolean");
                if (peek()->type != T_NEWLINE) fail(peek()->line, "expected newline after while condition");
                take();
                if (!condition.number) break;

                pos = body_start;
                loop_depth++;
                execute_block(1);
                loop_depth--;
                if (returning) return T_EOF;
                if (loop_signal != LOOP_NONE) pos = loop_end;
                if (loop_signal == LOOP_BREAK) { loop_signal = LOOP_NONE; break; }
                if (loop_signal == LOOP_CONTINUE) loop_signal = LOOP_NONE;
                if (peek()->type != T_IDENT || strcmp(peek()->text, "endwhile") != 0)
                    fail(command->line, "invalid while loop terminator");
            }
            pos = loop_end + 1;
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "expected newline after endwhile");
        } else if (strcmp(command->text, "for") == 0) {
            if (peek()->type != T_LPAREN) fail(peek()->line, "expected '(' after for");
            take();
            if (peek()->type != T_IDENT || strcmp(peek()->text, "let") != 0)
                fail(peek()->line, "for initializer must start with 'let'");
            take();
            Token *name = take();
            if (name->type != T_IDENT) fail(name->line, "for initializer expects a variable name");
            if (strlen(name->text) >= MAX_NAME) fail(name->line, "variable name is too long");
            if (peek()->type != T_EQUAL) fail(peek()->line, "expected '=' in for initializer");
            take();
            Value initial = require_number(parse_expression(), name->line);
            Variable *variable = find_var(name->text);
            if (!variable) {
                if (var_count >= MAX_VARS) fail(name->line, "too many variables");
                variable = &vars[var_count++];
                strcpy(variable->name, name->text);
            }
            variable->value = initial;
            if (peek()->type != T_SEMI) fail(peek()->line, "expected ';' after for initializer");
            take();

            size_t condition_pos = pos;
            Value first_condition = parse_expression();
            if (first_condition.type != V_BOOL) fail(command->line, "for condition must be boolean");
            if (peek()->type != T_SEMI) fail(peek()->line, "expected ';' after for condition");
            take();
            size_t update_start = pos;
            if (peek()->type != T_IDENT) fail(peek()->line, "for update expects a variable name");
            Token *update_name = take();
            if (peek()->type == T_INC || peek()->type == T_DEC) {
                take();
            } else {
                if (peek()->type != T_EQUAL) fail(peek()->line, "expected '=', '++', or '--' in for update");
                take();
                if (peek()->type == T_RPAREN) fail(peek()->line, "expected expression in for update");
                (void)require_number(parse_expression(), update_name->line);
            }
            if (peek()->type != T_RPAREN) fail(peek()->line, "expected ')' after for header");
            take();
            if (peek()->type != T_NEWLINE) fail(peek()->line, "expected newline after for header");
            take();
            size_t body_start = pos;
            size_t loop_end = find_loop_end(body_start, command->line, "for");

            for (;;) {
                pos = condition_pos;
                Value condition = parse_expression();
                if (condition.type != V_BOOL) fail(command->line, "for condition must be boolean");
                if (peek()->type != T_SEMI) fail(peek()->line, "invalid for condition");
                if (!condition.number) break;
                pos = body_start;
                loop_depth++;
                execute_block(1);
                loop_depth--;
                if (returning) return T_EOF;
                if (loop_signal != LOOP_NONE) pos = loop_end;
                if (loop_signal == LOOP_BREAK) { loop_signal = LOOP_NONE; break; }
                if (loop_signal == LOOP_CONTINUE) loop_signal = LOOP_NONE;
                if (peek()->type != T_IDENT || strcmp(peek()->text, "endfor") != 0)
                    fail(command->line, "invalid for loop terminator");
                pos = update_start;
                Token *target = take();
                variable = find_var(target->text);
                if (!variable) fail(target->line, "undefined variable in for update");
                if (peek()->type == T_INC || peek()->type == T_DEC) {
                    SekTokenType op = take()->type;
                    if (variable->value.type != V_NUMBER) fail(target->line, "for update requires a number");
                    if (op == T_INC) {
                        if (variable->value.number == LONG_MAX) fail(target->line, "integer overflow");
                        variable->value.number++;
                    } else {
                        if (variable->value.number == LONG_MIN) fail(target->line, "integer overflow");
                        variable->value.number--;
                    }
                } else {
                    take();
                    variable->value = require_number(parse_expression(), target->line);
                }
            }
            pos = loop_end + 1;
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "expected newline after endfor");
        } else if (strcmp(command->text, "if") == 0) {
            Value condition = parse_expression();
            int branch_taken = 0;
            for (;;) {
                if (condition.type != V_BOOL) fail(command->line, "if condition must be boolean");
                if (peek()->type != T_NEWLINE) fail(peek()->line, "expected newline after if condition");
                take();

                if (condition.number && !branch_taken) {
                    branch_taken = 1;
                    SekTokenType stop = execute_block(1);
                    if (returning) return T_EOF;
                    if (loop_signal != LOOP_NONE) { skip_if_end(); return T_EOF; }
                    if (stop != T_IDENT ||
                        (strcmp(peek()->text, "elif") != 0 && strcmp(peek()->text, "else") != 0))
                        break;
                } else {
                    SekTokenType stop = skip_branch();
                    if (stop != T_IDENT) break;
                }

                if (strcmp(peek()->text, "elif") == 0) {
                    take();
                    condition = parse_expression();
                    continue;
                }
                if (strcmp(peek()->text, "else") == 0) {
                    take();
                    if (peek()->type != T_NEWLINE) fail(peek()->line, "expected newline after else");
                    take();
                    if (!branch_taken) {
                        branch_taken = 1;
                        execute_block(1);
                        if (returning) return T_EOF;
                        if (loop_signal != LOOP_NONE) { skip_if_end(); return T_EOF; }
                    } else {
                        skip_if_end();
                        break;
                    }
                    break;
                }
            }
            if (peek()->type != T_IDENT || strcmp(peek()->text, "end") != 0)
                fail(command->line, "missing 'end' for if block");
            take();
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "expected newline after end");
        } else if (strcmp(command->text, "exec") == 0) {
            int show_output = 0;

            if (peek()->type == T_MINUS) {
                take();
                if (peek()->type != T_IDENT || strcmp(peek()->text, "o") != 0)
                    fail(peek()->line, "expected '-o' after exec");
                take();
                show_output = 1;
            }

            if (peek()->type != T_STRING && peek()->type != T_FSTRING &&
                peek()->type != T_IDENT)
                fail(peek()->line, "exec expects a quoted command or string variable");

            Value command_value = resolve_token(take());
            if (command_value.type != V_STRING)
                fail(command->line, "exec command must be a string");

            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "unexpected token after exec command");

            (void)sek_exec(command_value.string, show_output);
        } else if (strcmp(command->text, "print") == 0) {
            Value value;
            if (peek()->type == T_NUMBER &&
                (tokens[pos + 1].type == T_NEWLINE || tokens[pos + 1].type == T_EOF)) {
                Variable *numeric_name = find_var(peek()->text);
                if (numeric_name) { value = numeric_name->value; take(); }
                else value = parse_expression();
            } else value = parse_expression();
            char output[MAX_VALUE];
            value_to_text(value, output, sizeof(output));
            puts(output);
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "unexpected token after statement");
        } else if (strcmp(command->text, "let") == 0) {
            Token *name = take();
            if (name->type != T_IDENT && name->type != T_NUMBER)
                fail(name->line, "let expects a variable name");
            if (strlen(name->text) >= MAX_NAME) fail(name->line, "variable name is too long");
            if (peek()->type != T_EQUAL) fail(peek()->line, "expected '=' after variable name");
            take();
            Value value = parse_expression();
            Variable *v = find_var(name->text);
            if (!v) {
                if (var_count >= MAX_VARS) fail(name->line, "too many variables");
                v = &vars[var_count++];
                strcpy(v->name, name->text);
            }
            v->value = value;
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "unexpected token after statement");
        } else if (peek()->type == T_LBRACKET) {
            Variable *array_var = find_var(command->text);
            if (!array_var || array_var->value.type != V_ARRAY)
                fail(command->line, "indexed assignment requires an array variable");
            take();
            Value index = require_number(parse_expression(), command->line);
            if (peek()->type != T_RBRACKET) fail(peek()->line, "expected ']' after array index");
            take();
            if (peek()->type != T_EQUAL) fail(peek()->line, "expected '=' after array index");
            take();
            Value item = parse_expression();
            if (item.type == V_ARRAY) fail(command->line, "nested arrays are not supported");
            if (index.number < 0 || (unsigned long)index.number >= arrays[array_var->value.number].length)
                fail(command->line, "array index out of bounds");
            arrays[array_var->value.number].items[index.number] = item;
            if (peek()->type != T_NEWLINE && peek()->type != T_EOF)
                fail(peek()->line, "unexpected token after statement");
        } else {
            fail(command->line, "unknown statement");
        }
    }
    if (nested) fail(peek()->line, "missing block terminator");
    return T_EOF;
}

static void execute(void) {
    pos = 0;
    execute_block(0);
}
static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "sek: cannot open '%s'\n", path); exit(EXIT_FAILURE); }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); perror("sek: fseek"); exit(EXIT_FAILURE); }
    long size = ftell(f);
    if (size < 0 || size > 1024 * 1024) {
        fclose(f); fprintf(stderr, "sek: script exceeds 1 MiB\n"); exit(EXIT_FAILURE);
    }
    rewind(f);
    char *data = (char *)malloc((size_t)size + 1);
    if (!data) { fclose(f); perror("sek: malloc"); exit(EXIT_FAILURE); }
    size_t got = fread(data, 1, (size_t)size, f);
    if (got != (size_t)size) {
        free(data); fclose(f); fprintf(stderr, "sek: cannot read script\n"); exit(EXIT_FAILURE);
    }
    data[got] = '\0';
    fclose(f);
    return data;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: sek <script.sek>\n");
        return EXIT_FAILURE;
    }
    source_name = argv[1];
    char *source = read_file(argv[1]);
    tokenize(source);
    register_functions();
    execute();
    free(source);
    return EXIT_SUCCESS;
}
