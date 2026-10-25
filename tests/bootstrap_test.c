#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int putchar(int c);

void print_str(char * s) {
    int i = 0;
    while ((s[i] != 0)) {
        putchar(s[i]);
        i = (i + 1);
    }
}

void print_int(int n) {
    if ((n < 0)) {
        putchar(45);
        n = -n;
    }
    if ((n >= 10)) {
        print_int((n / 10));
    }
    putchar(((48 + n) - ((n / 10) * 10)));
}

void println() {
    putchar(10);
}

int my_strlen(char * s) {
    int i = 0;
    while ((s[i] != 0)) {
        i = (i + 1);
    }
    return i;
}

void my_memcpy(char * dst, char * src, int n) {
    int i = 0;
    while ((i < n)) {
        dst[i] = src[i];
        i = (i + 1);
    }
}

int TOK_EOF = 0;
int TOK_IDENT = 1;
int TOK_NUMBER = 2;
int TOK_STRING = 3;
int TOK_PLUS = 4;
int TOK_MINUS = 5;
int TOK_STAR = 6;
int TOK_SLASH = 7;
int TOK_ASSIGN = 8;
int TOK_SEMICOLON = 9;
int TOK_LPAREN = 10;
int TOK_RPAREN = 11;
int TOK_LBRACE = 12;
int TOK_RBRACE = 13;
int TOK_LBRACKET = 14;
int TOK_RBRACKET = 15;
int TOK_LT = 16;
int TOK_GT = 17;
int TOK_EQ = 18;
int TOK_NE = 19;
int TOK_LE = 20;
int TOK_GE = 21;
int TOK_AND = 22;
int TOK_OR = 23;
int TOK_COMMA = 24;
int TOK_INT = 25;
int TOK_CHAR = 26;
int TOK_VOID = 27;
int TOK_IF = 28;
int TOK_ELSE = 29;
int TOK_WHILE = 30;
int TOK_RETURN = 31;
int TOK_PRINT = 32;
int TOK_CONTINUE = 33;
int TOK_BREAK = 34;
char src_buf[4096];
int src_len;
int src_pos;
char tok_str_buf[4096];
int tok_offsets[512];
int tok_count;
int tok_pos;
char out_buf[4096];
int out_len;
int is_alpha(int ch) {
    if (((ch >= 97) && (ch <= 122))) {
        return 1;
    }
    if (((ch >= 65) && (ch <= 90))) {
        return 1;
    }
    return 0;
}

int is_digit(int ch) {
    if (((ch >= 48) && (ch <= 57))) {
        return 1;
    }
    return 0;
}

int src_peek() {
    if ((src_pos < src_len)) {
        return src_buf[src_pos];
    }
    return -1;
}

void src_advance() {
    if ((src_pos < src_len)) {
        src_pos = (src_pos + 1);
    }
}

void lex_number() {
    while ((is_digit(src_peek()) == 1)) {
        tok_str_buf[tok_offsets[(tok_count + 1)]] = src_peek();
        src_advance();
    }
}

void lex_ident() {
    int ch = src_peek();
    while ((((is_alpha(ch) == 1) || (is_digit(ch) == 1)) || (ch == 95))) {
        src_advance();
        ch = src_peek();
    }
}

int match_keyword(int off, int len, char * kw) {
    int i = 0;
    while (((i < len) && (kw[i] != 0))) {
        if ((tok_str_buf[(off + i)] != kw[i])) {
            return 0;
        }
        i = (i + 1);
    }
    if ((tok_str_buf[(off + len)] == 0)) {
        return 1;
    }
    return 0;
}

void lex() {
    tok_count = 0;
    tok_pos = 0;
    src_pos = 0;
    while ((src_pos < src_len)) {
        int ch = src_peek();
        if (((((ch == 32) || (ch == 10)) || (ch == 9)) || (ch == 13))) {
            src_advance();
        } else {
break;
        }
    }
}

int cur_tok() {
    return 0;
}

int advance_tok() {
    if ((tok_pos < tok_count)) {
        tok_pos = (tok_pos + 1);
    }
    return 0;
}

void emit(char * s) {
    int i = 0;
    while ((s[i] != 0)) {
        out_buf[out_len] = s[i];
        out_len = (out_len + 1);
        i = (i + 1);
    }
}

void parse_primary() {
    emit("0");
}

void parse_unary() {
    parse_primary();
}

void parse_muldiv() {
    parse_unary();
}

void parse_addsub() {
    parse_muldiv();
}

void parse_comparison() {
    parse_addsub();
}

void parse_and() {
    parse_comparison();
}

void parse_or() {
    parse_and();
}

void parse_expr() {
    parse_or();
}

void parse_assign_or_call() {
    advance_tok();
}

void parse_if() {
}

void parse_while() {
}

void parse_return() {
}

void parse_print() {
}

void parse_continue() {
}

void parse_break() {
}

void parse_stmt() {
    int t = cur_tok();
    if ((t == TOK_IDENT)) {
        parse_assign_or_call();
        return;
    }
    if ((t == TOK_IF)) {
        parse_if();
        return;
    }
    if ((t == TOK_WHILE)) {
        parse_while();
        return;
    }
    if ((t == TOK_RETURN)) {
        parse_return();
        return;
    }
    if ((t == TOK_PRINT)) {
        parse_print();
        return;
    }
    if ((t == TOK_CONTINUE)) {
        parse_continue();
        return;
    }
    if ((t == TOK_BREAK)) {
        parse_break();
        return;
    }
    advance_tok();
}

void parse_block() {
    while (1) {
        int t = cur_tok();
        if (((t == TOK_RBRACE) || (t == TOK_EOF))) {
break;
        }
        parse_stmt();
    }
}

int parse_type_spec() {
    int t = cur_tok();
    if ((t == TOK_INT)) {
        advance_tok();
        return 0;
    }
    if ((t == TOK_CHAR)) {
        advance_tok();
        return 1;
    }
    if ((t == TOK_VOID)) {
        advance_tok();
        return 2;
    }
    advance_tok();
    return 0;
}

void parse_var_decl(int ret_type) {
    int name_off = tok_offsets[tok_pos];
    advance_tok();
    if ((cur_tok() == TOK_SEMICOLON)) {
        emit("\n");
        advance_tok();
        return;
    }
    if ((cur_tok() == TOK_ASSIGN)) {
        advance_tok();
        parse_expr();
        emit(";\n");
        advance_tok();
        return;
    }
}

void parse_top_level() {
    int ret_type = parse_type_spec();
    int name_off = tok_offsets[tok_pos];
    advance_tok();
    if ((cur_tok() == TOK_SEMICOLON)) {
        emit(";\n\n");
        advance_tok();
        return;
    }
    if ((cur_tok() == TOK_LBRACKET)) {
        advance_tok();
        emit("[");
        parse_expr();
        emit("]");
        advance_tok();
        emit(";\n\n");
        advance_tok();
        return;
    }
    advance_tok();
    int first_param = 1;
    while ((cur_tok() != TOK_RPAREN)) {
        if ((first_param == 0)) {
            emit(", ");
        }
        first_param = 0;
        int ptype = parse_type_spec();
        advance_tok();
        if ((cur_tok() == TOK_LBRACKET)) {
            emit("*");
            advance_tok();
            advance_tok();
        }
    }
    advance_tok();
    emit(") {\n");
    parse_block();
    emit("}\n\n");
}

void parse_program() {
    out_len = 0;
    emit("#include <stdio.h>\n");
    emit("#include <stdlib.h>\n\n");
    while (1) {
        int t = cur_tok();
        if ((t == TOK_EOF)) {
break;
        }
        if ((((t == TOK_INT) || (t == TOK_CHAR)) || (t == TOK_VOID))) {
            parse_top_level();
        }
        if ((((t != TOK_INT) && (t != TOK_CHAR)) && (t != TOK_VOID))) {
            advance_tok();
        }
    }
    emit("\nint main() {\n");
    emit("    printf(\"bootstrapped ok\\n\");\n");
    emit("    return 0;\n");
    emit("}\n");
}

int test_strlen() {
    char t[6];
    t[0] = 104;
    t[1] = 101;
    t[2] = 108;
    t[3] = 108;
    t[4] = 111;
    t[5] = 0;
    int len = my_strlen(t);
    if ((len == 5)) {
        return 1;
    }
    return 0;
}

int test_memcpy() {
    char src[4];
    src[0] = 97;
    src[1] = 98;
    src[2] = 99;
    src[3] = 0;
    char dst[4];
    my_memcpy(dst, src, 4);
    if ((((dst[0] == 97) && (dst[1] == 98)) && (dst[2] == 99))) {
        return 1;
    }
    return 0;
}

int test_global_var() {
    TOK_PLUS = 99;
    if ((TOK_PLUS == 99)) {
        TOK_PLUS = 4;
        return 1;
    }
    return 0;
}

int test_simple_expr() {
    int a = (1 + (2 * 3));
    if ((a == 7)) {
        return 1;
    }
    return 0;
}

int test_if_stmt() {
    int x = 0;
    if ((x == 0)) {
        x = 42;
    } else {
        x = 0;
    }
    if ((x == 42)) {
        return 1;
    }
    return 0;
}

int test_while_loop() {
    int i = 0;
    int sum = 0;
    while ((i < 10)) {
        sum = (sum + i);
        i = (i + 1);
    }
    if ((sum == 45)) {
        return 1;
    }
    return 0;
}

int test_logical_and() {
    int a = 1;
    int b = 2;
    if (((a == 1) && (b == 2))) {
        return 1;
    }
    return 0;
}

int test_logical_or() {
    int a = 0;
    int b = 0;
    if (((a == 1) || (b == 0))) {
        return 1;
    }
    return 0;
}

int test_continue_break() {
    int i = 0;
    int sum = 0;
    while ((i < 10)) {
        i = (i + 1);
        if ((i == 5)) {
continue;
        }
        if ((i == 8)) {
break;
        }
        sum = (sum + i);
    }
    if ((sum == 23)) {
        return 1;
    }
    return 0;
}

int test_array_access() {
    int arr[5];
    arr[0] = 10;
    arr[4] = 20;
    if (((arr[0] == 10) && (arr[4] == 20))) {
        return 1;
    }
    return 0;
}

int run_all_tests() {
    int passed = 0;
    int total = 0;
    if ((test_strlen() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_memcpy() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_global_var() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_simple_expr() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_if_stmt() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_while_loop() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_logical_and() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_logical_or() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_continue_break() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    if ((test_array_access() == 1)) {
        passed = (passed + 1);
    }
    total = (total + 1);
    print_int(passed);
    print_str(" / ");
    print_int(total);
    println();
    if ((passed == total)) {
        print_str("ALL TESTS PASSED\n");
        return 0;
    }
    print_str("SOME TESTS FAILED\n");
    return 1;
}

int main() {
    run_all_tests();
    return 0;
}

