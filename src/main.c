#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_TOKENS 4096
#define MAX_VARS 256
#define MAX_NAME 64
#define MAX_VALUE 4096

typedef enum { T_EOF, T_NEWLINE, T_IDENT, T_STRING, T_FSTRING, T_EQUAL } TokenType;
typedef struct { TokenType type; char text[MAX_VALUE]; unsigned line; } Token;
typedef struct { char name[MAX_NAME]; char value[MAX_VALUE]; } Variable;

static Token tokens[MAX_TOKENS];
static size_t token_count;
static Variable vars[MAX_VARS];
static size_t var_count;
static const char *source_name;

static void fail(unsigned line, const char *message) {
    fprintf(stderr, "%s:%u: error: %s\n", source_name, line, message);
    exit(EXIT_FAILURE);
}

static void add_token(TokenType type, const char *text, size_t length, unsigned line) {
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
    while (*src) {
        if (*src == ' ' || *src == '\t' || *src == '\r') { src++; continue; }
        if (*src == '\n') { add_token(T_NEWLINE, "", 0, line++); src++; continue; }
        if (*src == '#') { while (*src && *src != '\n') src++; continue; }
        if (*src == '=') { add_token(T_EQUAL, src, 1, line); src++; continue; }
        if (*src == '"' || (*src == 'f' && src[1] == '"')) {
            TokenType type = *src == 'f' ? T_FSTRING : T_STRING;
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
        if (isalpha((unsigned char)*src) || isdigit((unsigned char)*src) || *src == '_') {
            const char *start = src++;
            while (isalnum((unsigned char)*src) || *src == '_') src++;
            add_token(T_IDENT, start, (size_t)(src - start), line);
            continue;
        }
        fail(line, "unexpected character");
    }
    add_token(T_EOF, "", 0, line);
}

static Token *peek(size_t *pos) { return &tokens[*pos]; }
static Token *take(size_t *pos) { return &tokens[(*pos)++]; }

static Variable *find_var(const char *name) {
    for (size_t i = 0; i < var_count; i++)
        if (strcmp(vars[i].name, name) == 0) return &vars[i];
    return NULL;
}

static void append_text(char *out, size_t *length, const char *text, unsigned line) {
    size_t n = strlen(text);
    if (*length + n >= MAX_VALUE) fail(line, "formatted string is too long");
    memcpy(out + *length, text, n);
    *length += n;
    out[*length] = '\0';
}

static void resolve_value(Token *t, char *out) {
    out[0] = '\0';
    if (t->type == T_STRING) {
        snprintf(out, MAX_VALUE, "%s", t->text);
        return;
    }
    if (t->type == T_IDENT) {
        Variable *v = find_var(t->text);
        if (!v) fail(t->line, "undefined variable");
        snprintf(out, MAX_VALUE, "%s", v->value);
        return;
    }
    if (t->type == T_FSTRING) {
        size_t length = 0;
        const char *p = t->text;
        while (*p) {
            if (*p != '{') {
                char literal[2] = {*p++, '\0'};
                append_text(out, &length, literal, t->line);
                continue;
            }
            const char *start = ++p;
            while (isalnum((unsigned char)*p) || *p == '_') p++;
            if (p == start || *p != '}') fail(t->line, "f-string expects a variable inside '{...}'");
            size_t name_length = (size_t)(p - start);
            if (name_length >= MAX_NAME) fail(t->line, "variable name is too long");
            char name[MAX_NAME];
            memcpy(name, start, name_length);
            name[name_length] = '\0';
            Variable *v = find_var(name);
            if (!v) fail(t->line, "undefined variable in f-string");
            append_text(out, &length, v->value, t->line);
            p++;
        }
        return;
    }
    fail(t->line, "expected a string, f-string, or variable name");
}

static void expect(Token *t, TokenType type, const char *message) {
    if (t->type != type) fail(t->line, message);
}

static void execute(void) {
    size_t p = 0;
    while (peek(&p)->type != T_EOF) {
        if (peek(&p)->type == T_NEWLINE) { take(&p); continue; }
        Token *command = take(&p);
        expect(command, T_IDENT, "expected a statement");

        if (strcmp(command->text, "print") == 0) {
            Token *arg = take(&p);
            if (arg->type != T_STRING && arg->type != T_FSTRING && arg->type != T_IDENT)
                fail(arg->line, "print expects a string, f-string, or variable name");
            char output[MAX_VALUE];
            resolve_value(arg, output);
            puts(output);
        } else if (strcmp(command->text, "let") == 0) {
            Token *name = take(&p);
            expect(name, T_IDENT, "let expects a variable name");
            if (strlen(name->text) >= MAX_NAME) fail(name->line, "variable name is too long");
            expect(take(&p), T_EQUAL, "expected '=' after variable name");
            Token *value = take(&p);
            if (value->type != T_STRING && value->type != T_FSTRING && value->type != T_IDENT)
                fail(value->line, "variable value must be a string, f-string, or another variable");
            char resolved[MAX_VALUE];
            resolve_value(value, resolved);
            Variable *v = find_var(name->text);
            if (!v) {
                if (var_count >= MAX_VARS) fail(name->line, "too many variables");
                v = &vars[var_count++];
                strcpy(v->name, name->text);
            }
            snprintf(v->value, sizeof(v->value), "%s", resolved);
        } else {
            fail(command->line, "unknown statement");
        }

        if (peek(&p)->type != T_NEWLINE && peek(&p)->type != T_EOF)
            fail(peek(&p)->line, "unexpected token after statement");
    }
}

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "sektor: cannot open '%s'\n", path); exit(EXIT_FAILURE); }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); perror("sektor: fseek"); exit(EXIT_FAILURE); }
    long size = ftell(f);
    if (size < 0 || size > 1024 * 1024) {
        fclose(f); fprintf(stderr, "sektor: script exceeds 1 MiB\n"); exit(EXIT_FAILURE);
    }
    rewind(f);
    char *data = (char *)malloc((size_t)size + 1);
    if (!data) { fclose(f); perror("sektor: malloc"); exit(EXIT_FAILURE); }
    size_t got = fread(data, 1, (size_t)size, f);
    if (got != (size_t)size) {
        free(data); fclose(f); fprintf(stderr, "sektor: cannot read script\n"); exit(EXIT_FAILURE);
    }
    data[got] = '\0';
    fclose(f);
    return data;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: sektor <script.sek>\n");
        return EXIT_FAILURE;
    }
    source_name = argv[1];
    char *source = read_file(argv[1]);
    tokenize(source);
    execute();
    free(source);
    return EXIT_SUCCESS;
}
