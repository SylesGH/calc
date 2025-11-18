/**
 * @file calculator.c
 * @brief A Command-Line Calculator in a Single C File
 *
 * This program combines the best features of a robust parser and a user-friendly
 * CLI application, significantly improving upon standard calculator designs.
 *
 * Version 6.1: Optimized keyword/function lookups with switch statements.
 * Inlined stack operations to reduce function call overhead.
 * Fixed cross-platform compilation bugs (removed dos.h, unified sleep).
 */
// --- Includes ---
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#ifdef _WIN32
#include <windows.h>
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#define CROSS_PLATFORM_SLEEP_MS(ms) Sleep(ms)
void enable_windows_ansi()
{
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE)
        return;
    DWORD dwMode = 0;
    if (!GetConsoleMode(hOut, &dwMode))
        return;
    dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    if (!SetConsoleMode(hOut, dwMode))
        return;
}
#else
#include <unistd.h>
#define CROSS_PLATFORM_SLEEP_MS(ms) usleep((ms) * 1000)
#endif
// --- Constants & Globals ---
#define PI 3.14159265358979323846
#define E 2.71828182845904523536
#define PHI 1.61803398874989484820 // Golden Ratio
#define MAX_EXPR_LEN 1024
#define MAX_HISTORY 100
#define MAX_VARS 50
#define MAX_TOKEN_LEN 64
// ANSI Color Codes
#define COL_RESET "\x1b[0m"
#define COL_BOLD "\x1b[1m"
#define COL_RED "\x1b[31m"
#define COL_GREEN "\x1b[32m"
#define COL_YELLOW "\x1b[33m"
#define COL_BLUE "\x1b[34m"
#define COL_CYAN "\x1b[36m"
// --- Global State ---
double history[MAX_HISTORY];
int history_count = 0;
double last_result = 0.0;
bool use_degrees = false; // false = radians, true = degrees
// --- Error Handling ---
typedef enum
{
    ERR_NONE = 0,
    ERR_SYNTAX,
    ERR_MISMATCHED_PAREN,
    ERR_DIV_BY_ZERO,
    ERR_MATH_DOMAIN,
    ERR_UNKNOWN_FUNCTION,
    ERR_STACK_OVERFLOW,
    ERR_STACK_UNDERFLOW, // Now only set by ts_push
    ERR_NOT_ENOUGH_ARGS,
    ERR_TOO_MANY_VALUES,
    ERR_UNKNOWN_IDENTIFIER,
    ERR_MAX_VARS_REACHED,
    ERR_INCOMPLETE_EXPR,
} ErrorType;
ErrorType current_error = ERR_NONE;
void set_error(ErrorType err)
{
    if (current_error == ERR_NONE)
    {
        current_error = err;
    }
}
// --- Data Structures ---
typedef enum
{
    T_NUMBER,
    T_OPERATOR,
    T_FUNCTION,
    T_LPAREN,
    T_RPAREN,
    T_VAR, // Represents a variable name before it's resolved
} CalcTokenType;
typedef struct
{
    CalcTokenType type;
    union
    {
        double value;
        char op;
        char name[MAX_TOKEN_LEN];
    } data;
} Token;
typedef struct
{
    char name[MAX_TOKEN_LEN];
    double value;
} Variable;
Variable variables[MAX_VARS];
int var_count = 0;
// --- Forward Declarations for Helper Functions ---
bool is_function_name(const char *s);
// --- Token helper constructors (C++/C-safe replacement for compound literals) ---
static Token make_number(double v)
{
    Token t;
    t.type = T_NUMBER;
    t.data.value = v;
    return t;
}
static Token make_operator(char op)
{
    Token t;
    t.type = T_OPERATOR;
    t.data.op = op;
    return t;
}
static Token make_function(const char *name)
{
    Token t;
    t.type = T_FUNCTION;
    strncpy(t.data.name, name, MAX_TOKEN_LEN - 1);
    t.data.name[MAX_TOKEN_LEN - 1] = '\0';
    return t;
}
static const Token LPAREN_TOKEN = {T_LPAREN};
static Token make_var(const char *name)
{
    Token t;
    t.type = T_VAR;
    strncpy(t.data.name, name, MAX_TOKEN_LEN - 1);
    t.data.name[MAX_TOKEN_LEN - 1] = '\0';
    return t;
}
// --- Token Stack ---
typedef struct
{
    Token items[MAX_EXPR_LEN];
    int top;
} TokenStack;
void ts_init(TokenStack *s) { s->top = -1; }
bool ts_push(TokenStack *s, Token t)
{
    if (s->top >= MAX_EXPR_LEN - 1)
    {
        set_error(ERR_STACK_OVERFLOW);
        return false;
    }
    s->items[++s->top] = t;
    return true;
}
// --- Variable & Keyword Management ---
bool is_reserved_keyword(const char *name)
{
    if (is_function_name(name))
    {
        return true;
    }
    switch (name[0])
    {
    case 'a':
        return strcmp(name, "assignments") == 0;
    case 'c':
        return strcmp(name, "clear") == 0;
    case 'd':
        return strcmp(name, "degrees") == 0;
    case 'e':
        return strcmp(name, "exit") == 0 || strcmp(name, "e") == 0;
    case 'h':
        return strcmp(name, "help") == 0 || strcmp(name, "history") == 0;
    case 'p':
        return strcmp(name, "pi") == 0 || strcmp(name, "phi") == 0;
    case 'q':
        return strcmp(name, "quit") == 0;
    case 'r':
        return strcmp(name, "radians") == 0;
    case 'u':
        return strcmp(name, "unassign") == 0;
    case 'v':
        return strcmp(name, "vars") == 0;
    default:
        return false;
    }
}
bool set_variable(const char *name, double value)
{
    for (int i = 0; i < var_count; i++)
    {
        if (strcmp(variables[i].name, name) == 0)
        {
            variables[i].value = value;
            return true;
        }
    }
    if (var_count < MAX_VARS)
    {
        strncpy(variables[var_count].name, name, MAX_TOKEN_LEN - 1);
        variables[var_count].name[MAX_TOKEN_LEN - 1] = '\0';
        variables[var_count].value = value;
        var_count++;
        return true;
    }
    set_error(ERR_MAX_VARS_REACHED);
    return false;
}
bool unassign_variable(const char *name)
{
    for (int i = 0; i < var_count; i++)
    {
        if (strcmp(variables[i].name, name) == 0)
        {
            // Shift all subsequent variables down by one
            for (int j = i; j < var_count - 1; j++)
            {
                variables[j] = variables[j + 1];
            }
            var_count--;
            return true;
        }
    }
    return false; // Variable not found
}
bool get_variable(const char *name, double *value)
{
    // User-defined variables have the highest precedence
    for (int i = 0; i < var_count; i++)
    {
        if (strcmp(variables[i].name, name) == 0)
        {
            *value = variables[i].value;
            return true;
        }
    }
    // Built-in constants
    switch (name[0])
    {
    case 'e':
        if (strcmp(name, "e") == 0)
        {
            *value = E;
            return true;
        }
        break;
    case 'p':
        if (strcmp(name, "pi") == 0)
        {
            *value = PI;
            return true;
        }
        if (strcmp(name, "phi") == 0)
        {
            *value = PHI;
            return true;
        }
        break;
    }
    return false;
}
// --- String & Character Helpers ---
void to_lowercase(char *str)
{
    for (; *str; ++str)
        *str = (char)tolower((unsigned char)*str);
}
// --- Math Helpers ---
int get_precedence(char op)
{
    switch (op)
    {
    case '!':
        return 5; // Postfix factorial
    case '^':
        return 4;
    case '*':
    case '/':
    case '%':
        return 3;
    case '+':
    case '-':
        return 2;
    default:
        return 0;
    }
}
bool is_right_associative(char op) { return op == '^'; }
bool is_function_name(const char *s)
{
    switch (s[0])
    {
    case 'a':
        return strcmp(s, "abs") == 0 || strcmp(s, "acos") == 0 ||
               strcmp(s, "asin") == 0 || strcmp(s, "atan") == 0;
    case 'c':
        return strcmp(s, "cbrt") == 0 || strcmp(s, "ceil") == 0 ||
               strcmp(s, "cos") == 0;
    case 'e':
        return strcmp(s, "exp") == 0;
    case 'f':
        return strcmp(s, "floor") == 0;
    case 'l':
        return strcmp(s, "ln") == 0 || strcmp(s, "log") == 0;
    case 'r':
        return strcmp(s, "round") == 0;
    case 's':
        return strcmp(s, "sin") == 0 || strcmp(s, "sqrt") == 0;
    case 't':
        return strcmp(s, "tan") == 0;
    default:
        return false;
    }
}
double factorial(double n)
{
    if (n < 0 || floor(n) != n)
    {
        set_error(ERR_MATH_DOMAIN);
        return NAN;
    }
    if (n > 170)
    { // Avoid double overflow
        set_error(ERR_MATH_DOMAIN);
        return INFINITY;
    }
    if (n == 0)
        return 1;
    double result = 1;
    for (int i = 1; i <= (int)n; ++i)
        result *= i;
    return result;
}
double eval_function(const char *func, double arg)
{
    double angle_arg = arg;
    double result = NAN;
    if (use_degrees)
    {
        if (func[0] == 's' && strcmp(func, "sin") == 0)
            angle_arg = arg * PI / 180.0;
        else if (func[0] == 'c' && strcmp(func, "cos") == 0)
            angle_arg = arg * PI / 180.0;
        else if (func[0] == 't' && strcmp(func, "tan") == 0)
            angle_arg = arg * PI / 180.0;
    }
    switch (func[0])
    {
    case 'a':
        if (strcmp(func, "abs") == 0)
            result = fabs(arg);
        else if (strcmp(func, "acos") == 0)
            result = acos(arg);
        else if (strcmp(func, "asin") == 0)
            result = asin(arg);
        else if (strcmp(func, "atan") == 0)
            result = atan(arg);
        else
            set_error(ERR_UNKNOWN_FUNCTION);
        break;
    case 'c':
        if (strcmp(func, "cbrt") == 0)
            result = cbrt(arg);
        else if (strcmp(func, "ceil") == 0)
            result = ceil(arg);
        else if (strcmp(func, "cos") == 0)
            result = cos(angle_arg);
        else
            set_error(ERR_UNKNOWN_FUNCTION);
        break;
    case 'e':
        if (strcmp(func, "exp") == 0)
            result = exp(arg);
        else
            set_error(ERR_UNKNOWN_FUNCTION);
        break;
    case 'f':
        if (strcmp(func, "floor") == 0)
            result = floor(arg);
        else
            set_error(ERR_UNKNOWN_FUNCTION);
        break;
    case 'l':
        if (strcmp(func, "ln") == 0)
            result = (arg <= 0) ? NAN : log(arg); // Natural
        else if (strcmp(func, "log") == 0)
            result = (arg <= 0) ? NAN : log10(arg); // Base 10
        else
            set_error(ERR_UNKNOWN_FUNCTION);
        break;
    case 'r':
        if (strcmp(func, "round") == 0)
            result = round(arg);
        else
            set_error(ERR_UNKNOWN_FUNCTION);
        break;
    case 's':
        if (strcmp(func, "sin") == 0)
            result = sin(angle_arg);
        else if (strcmp(func, "sqrt") == 0)
            result = (arg < 0) ? NAN : sqrt(arg);
        else
            set_error(ERR_UNKNOWN_FUNCTION);
        break;
    case 't':
        if (strcmp(func, "tan") == 0)
            result = tan(angle_arg);
        else
            set_error(ERR_UNKNOWN_FUNCTION);
        break;
    default:
        set_error(ERR_UNKNOWN_FUNCTION);
    }
    if (use_degrees && (strcmp(func, "asin") == 0 || strcmp(func, "acos") == 0 || strcmp(func, "atan") == 0))
    {
        result = result * 180.0 / PI;
    }
    if (isnan(result) && current_error == ERR_NONE)
        set_error(ERR_MATH_DOMAIN);
    return result;
}
// --- Core Parser: Shunting-Yard Algorithm ---
bool shunting_yard(const char *expr, Token *output_queue, int *output_count)
{
    TokenStack opstack;
    ts_init(&opstack);
    *output_count = 0;
    const char *p = expr;
    CalcTokenType last_token_type = T_LPAREN;
    while (*p)
    {
        if (isspace((unsigned char)*p))
        {
            p++;
            continue;
        }
        if (last_token_type == T_NUMBER || last_token_type == T_RPAREN || last_token_type == T_VAR)
        {
            if (isdigit((unsigned char)*p) || *p == '.' || isalpha((unsigned char)*p) || *p == '(')
            {
                while (opstack.top != -1)
                {
                    Token top = opstack.items[opstack.top];
                    if (top.type != T_OPERATOR || get_precedence(top.data.op) < get_precedence('*'))
                        break;
                    output_queue[(*output_count)++] = opstack.items[opstack.top--];
                }
                ts_push(&opstack, make_operator('*'));
            }
        }
        if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1])))
        {
            char *end;
            double val = strtod(p, &end);
            p = end;
            output_queue[(*output_count)++] = make_number(val);
            last_token_type = T_NUMBER;
            continue;
        }
        if (isalpha((unsigned char)*p))
        {
            const char *ident_start = p;
            while (isalpha((unsigned char)*p))
            {
                p++;
            }
            char name_buffer[MAX_TOKEN_LEN];
            int len = p - ident_start;
            if (len >= MAX_TOKEN_LEN)
                len = MAX_TOKEN_LEN - 1;
            strncpy(name_buffer, ident_start, len);
            name_buffer[len] = '\0';
            to_lowercase(name_buffer);
            // First, check if the whole identifier is a single known entity
            double const_val;
            if (is_function_name(name_buffer))
            {
                ts_push(&opstack, make_function(name_buffer));
                last_token_type = T_FUNCTION;
            }
            else if (get_variable(name_buffer, &const_val))
            {
                if (*p != '(')
                {
                    output_queue[(*output_count)++] = make_number(const_val);
                    last_token_type = T_NUMBER;
                }
                else
                {
                    output_queue[(*output_count)++] = make_var(name_buffer);
                    last_token_type = T_VAR;
                }
            }
            else
            {
                // If not a single entity, try to break it down into multiple variables (e.g. `xy` -> `x*y`)
                const char *sub_p = name_buffer;
                bool first_sub_token = true;
                while (*sub_p)
                {
                    // Find the longest matching variable from the current position in the identifier
                    int best_match_len = 0;
                    char best_match_name[MAX_TOKEN_LEN] = "";
                    // Check user-defined variables
                    for (int i = 0; i < var_count; i++)
                    {
                        int var_len = strlen(variables[i].name);
                        if (strncmp(sub_p, variables[i].name, var_len) == 0)
                        {
                            if (var_len > best_match_len)
                            {
                                best_match_len = var_len;
                                strncpy(best_match_name, variables[i].name, MAX_TOKEN_LEN - 1);
                            }
                        }
                    }
                    // Check built-in constants
                    const char *constants[] = {"pi", "e", "phi", NULL};
                    for (int i = 0; constants[i]; ++i)
                    {
                        int const_len = strlen(constants[i]);
                        if (strncmp(sub_p, constants[i], const_len) == 0)
                        {
                            if (const_len > best_match_len)
                            {
                                best_match_len = const_len;
                                strncpy(best_match_name, constants[i], MAX_TOKEN_LEN - 1);
                            }
                        }
                    }
                    if (best_match_len > 0)
                    {
                        if (!first_sub_token)
                        {
                            // Insert implicit multiplication operator
                            while (opstack.top != -1)
                            {
                                Token top = opstack.items[opstack.top];
                                if (top.type != T_OPERATOR || get_precedence(top.data.op) < get_precedence('*'))
                                    break;
                                output_queue[(*output_count)++] = opstack.items[opstack.top--];
                            }
                            ts_push(&opstack, make_operator('*'));
                        }
                        output_queue[(*output_count)++] = make_var(best_match_name);
                        last_token_type = T_VAR;
                        sub_p += best_match_len;
                        first_sub_token = false;
                    }
                    else
                    {
                        // No known variable prefix was found. This is an error.
                        set_error(ERR_UNKNOWN_IDENTIFIER);
                        return false;
                    }
                }
            }
            continue;
        }
        if (*p == '(')
        {
            ts_push(&opstack, LPAREN_TOKEN);
            last_token_type = T_LPAREN;
            p++;
            continue;
        }
        if (*p == ')')
        {
            bool found_lparen = false;
            while (opstack.top != -1)
            {
                Token t = opstack.items[opstack.top];
                if (t.type == T_LPAREN)
                {
                    found_lparen = true;
                    opstack.top--; // Pop the LPAREN
                    break;
                }
                output_queue[(*output_count)++] = opstack.items[opstack.top--];
            }
            if (!found_lparen)
            {
                set_error(ERR_MISMATCHED_PAREN);
                return false;
            }
            if (opstack.top != -1 && opstack.items[opstack.top].type == T_FUNCTION)
            {
                output_queue[(*output_count)++] = opstack.items[opstack.top--];
            }
            last_token_type = T_RPAREN;
            p++;
            continue;
        }
        char op = *p;
        if (strchr("+-*/%^!", op))
        {
            if ((op == '-' || op == '+') && (last_token_type == T_LPAREN || last_token_type == T_OPERATOR))
            {
                output_queue[(*output_count)++] = make_number(0);
            }
            else if (last_token_type == T_OPERATOR)
            {
                set_error(ERR_SYNTAX);
                return false;
            }
            while (opstack.top != -1)
            {
                Token top = opstack.items[opstack.top];
                if (top.type != T_OPERATOR)
                    break;
                int p_top = get_precedence(top.data.op);
                int p_cur = get_precedence(op);
                if (p_top > p_cur || (p_top == p_cur && !is_right_associative(op)))
                {
                    output_queue[(*output_count)++] = opstack.items[opstack.top--];
                }
                else
                {
                    break;
                }
            }
            ts_push(&opstack, make_operator(op));
            last_token_type = T_OPERATOR;
            p++;
            continue;
        }
        set_error(ERR_SYNTAX);
        return false;
    }
    while (opstack.top != -1)
    {
        Token t = opstack.items[opstack.top--];
        if (t.type == T_LPAREN)
        {
            set_error(ERR_MISMATCHED_PAREN);
            return false;
        }
        output_queue[(*output_count)++] = t;
    }
    if (last_token_type == T_OPERATOR && opstack.top == -1)
    {
        char last_op = output_queue[*output_count - 1].data.op;
        if (last_op != '!')
        { // Factorial is a postfix operator, so it's fine
            set_error(ERR_INCOMPLETE_EXPR);
            return false;
        }
    }
    return true;
}
// --- RPN Evaluation ---
double eval_rpn(Token *queue, int count)
{
    TokenStack val_stack;
    ts_init(&val_stack);
    for (int i = 0; i < count; ++i)
    {
        Token t = queue[i];
        if (t.type == T_NUMBER)
        {
            ts_push(&val_stack, t);
        }
        else if (t.type == T_VAR)
        {
            double var_val;
            if (get_variable(t.data.name, &var_val))
            {
                ts_push(&val_stack, make_number(var_val));
            }
            else
            {
                set_error(ERR_UNKNOWN_IDENTIFIER);
                return NAN;
            }
        }
        else if (t.type == T_OPERATOR)
        {
            if (t.data.op == '!')
            { // Unary postfix factorial
                if (val_stack.top == -1)
                {
                    set_error(ERR_NOT_ENOUGH_ARGS);
                    return NAN;
                }
                Token operand = val_stack.items[val_stack.top--];
                double result = factorial(operand.data.value);
                ts_push(&val_stack, make_number(result));
            }
            else
            { // Binary operators
                if (val_stack.top < 1)
                {
                    set_error(ERR_NOT_ENOUGH_ARGS);
                    return NAN;
                }
                Token op2 = val_stack.items[val_stack.top--];
                Token op1 = val_stack.items[val_stack.top--];
                double a = op1.data.value, b = op2.data.value, result = 0.0;
                switch (t.data.op)
                {
                case '+':
                    result = a + b;
                    break;
                case '-':
                    result = a - b;
                    break;
                case '*':
                    result = a * b;
                    break;
                case '/':
                    if (b == 0)
                    {
                        set_error(ERR_DIV_BY_ZERO);
                        return NAN;
                    }
                    result = a / b;
                    break;
                case '%':
                    if (b == 0)
                    {
                        set_error(ERR_DIV_BY_ZERO);
                        return NAN;
                    }
                    result = fmod(a, b);
                    break;
                case '^':
                    result = pow(a, b);
                    break;
                }
                ts_push(&val_stack, make_number(result));
            }
        }
        else if (t.type == T_FUNCTION)
        {
            if (val_stack.top == -1)
            {
                set_error(ERR_NOT_ENOUGH_ARGS);
                return NAN;
            }
            Token arg = val_stack.items[val_stack.top--];
            double result = eval_function(t.data.name, arg.data.value);
            ts_push(&val_stack, make_number(result));
        }
    }
    if (val_stack.top != 0)
    {
        set_error(ERR_TOO_MANY_VALUES);
        return NAN;
    }
    if (val_stack.top == -1)
    {
        if (count > 0)
        {
            set_error(ERR_SYNTAX);
            return NAN;
        }
        return 0; // Empty expression evaluates to 0
    }
    return val_stack.items[val_stack.top--].data.value;
}
// --- Command Handling and Main Loop ---
void show_help()
{
    printf("%s%s--- Help ---%s\n", COL_BOLD, COL_CYAN, COL_RESET);
    printf("%sCommands:%s\n", COL_YELLOW, COL_RESET);
    printf("  %shelp%s               - Show this help message.\n", COL_GREEN, COL_RESET);
    printf("  %sexit, quit%s       - Exit the calculator.\n", COL_GREEN, COL_RESET);
    printf("  %shistory%s            - Show calculation history.\n", COL_GREEN, COL_RESET);
    printf("  %sclear%s              - Clear screen and history.\n", COL_GREEN, COL_RESET);
    printf("  %svars, assignments%s  - Show all user-defined variables.\n", COL_GREEN, COL_RESET);
    printf("  %sunassign <var>%s   - Delete a user-defined variable.\n", COL_GREEN, COL_RESET);
    printf("  %sdegrees%s            - Set trigonometric functions to use degrees.\n", COL_GREEN, COL_RESET);
    printf("  %sradians%s            - Set trigonometric functions to use radians (default).\n", COL_GREEN, COL_RESET);
    printf("\n%sFeatures:%s\n", COL_YELLOW, COL_RESET);
    printf("  - %sAssignment:%s          x = 5 + 3\n", COL_BOLD, COL_RESET);
    printf("  - %sFunctions:%s           sin, cos, tan, asin, acos, atan, sqrt, cbrt, log, ln, exp, abs, round, ceil, floor\n", COL_BOLD, COL_RESET);
    printf("  - %sOperators:%s       +, -, *, /, %%, ^ (power), ! (factorial)\n", COL_BOLD, COL_RESET);
    printf("  - %sImplicit Mul:%s   2(3+4), 5x, (2)pi, sin(pi)x\n", COL_BOLD, COL_RESET);
    printf("  - %sContinuous Mode:%s + 10 (adds 10 to last result)\n", COL_BOLD, COL_RESET);
}
void add_to_history(double val)
{
    if (history_count >= MAX_HISTORY)
    {
        memmove(history, history + 1, (MAX_HISTORY - 1) * sizeof(double));
        history_count = MAX_HISTORY - 1;
    }
    history[history_count++] = val;
}
void print_error()
{
    if (current_error == ERR_NONE)
        return;
    fprintf(stderr, "%s%sError: %s", COL_BOLD, COL_RED, COL_RESET);
    switch (current_error)
    {
    case ERR_SYNTAX:
        fprintf(stderr, "Invalid syntax.\n");
        break;
    case ERR_MISMATCHED_PAREN:
        fprintf(stderr, "Mismatched parentheses.\n");
        break;
    case ERR_DIV_BY_ZERO:
        fprintf(stderr, "Division by zero.\n");
        break;
    case ERR_MATH_DOMAIN:
        fprintf(stderr, "Math domain error (e.g., sqrt of negative).\n");
        break;
    case ERR_UNKNOWN_FUNCTION:
        fprintf(stderr, "Unknown function name.\n");
        break;
    case ERR_STACK_OVERFLOW:
        fprintf(stderr, "Expression too complex (stack overflow).\n");
        break;
    case ERR_STACK_UNDERFLOW:
        fprintf(stderr, "Internal error (stack underflow).\n");
        break;
    case ERR_NOT_ENOUGH_ARGS:
        fprintf(stderr, "Not enough operands for an operator or function.\n");
        break;
    case ERR_TOO_MANY_VALUES:
        fprintf(stderr, "Expression has too many values.\n");
        break;
    case ERR_UNKNOWN_IDENTIFIER:
        fprintf(stderr, "Unknown variable or constant name.\n");
        break;
    case ERR_MAX_VARS_REACHED:
        fprintf(stderr, "Maximum number of variables reached.\n");
        break;
    case ERR_INCOMPLETE_EXPR:
        fprintf(stderr, "Incomplete expression.\n");
        break;
    default:
        fprintf(stderr, "An unknown error occurred.\n");
        break;
    }
}
void process_input(char *input)
{
    char lower_input[MAX_EXPR_LEN];
    strncpy(lower_input, input, MAX_EXPR_LEN - 1);
    lower_input[MAX_EXPR_LEN - 1] = '\0';
    to_lowercase(lower_input);
    char *start = lower_input;
    while (isspace((unsigned char)*start))
        start++;
    char *end = start + strlen(start) - 1;
    while (end > start && isspace((unsigned char)*end))
        end--;
    *(end + 1) = '\0';
    // --- Command Dispatch ---
    switch (start[0])
    {
    case 'h':
        if (strcmp(start, "help") == 0)
        {
            show_help();
            return;
        }
        if (strcmp(start, "history") == 0)
        {
            printf("%s--- History ---%s\n", COL_CYAN, COL_RESET);
            for (int i = 0; i < history_count; ++i)
                printf("  %3d: %.10g\n", i + 1, history[i]);
            return;
        }
        break;
    case 'e':
        if (strcmp(start, "exit") == 0)
        {
            printf("%syarrami ye tm ;D%s\n", COL_CYAN, COL_RESET);
            fflush(stdout);
            CROSS_PLATFORM_SLEEP_MS(1000);
            printf("%skapattim tm >:)%s\n", COL_RED, COL_RESET);
            fflush(stdout);
            CROSS_PLATFORM_SLEEP_MS(1000);
            exit(0);
        }
        break;
    case 'q':
        if (strcmp(start, "quit") == 0)
        {
            printf("%syarrami ye tm ;D%s\n", COL_CYAN, COL_RESET);
            fflush(stdout);
            CROSS_PLATFORM_SLEEP_MS(1000);
            printf("%skapattim tm%s\n", COL_BLUE, COL_RESET);
            fflush(stdout);
            CROSS_PLATFORM_SLEEP_MS(1000);
            exit(0);
        }
        break;
    case 'c':
        if (strcmp(start, "clear") == 0)
        {
#ifdef _WIN32
            system("cls");
#else
            system("clear");
#endif
            history_count = 0;
            printf("Screen and history cleared.\n");
            return;
        }
        break;
    case 'v':
        if (strcmp(start, "vars") == 0)
        {
            printf("%s--- Variables ---%s\n", COL_CYAN, COL_RESET);
            for (int i = 0; i < var_count; ++i)
                printf("  %s = %.10g\n", variables[i].name, variables[i].value);
            return;
        }
        break;
    case 'a':
        if (strcmp(start, "assignments") == 0)
        {
            printf("%s--- Variables ---%s\n", COL_CYAN, COL_RESET);
            for (int i = 0; i < var_count; ++i)
                printf("  %s = %.10g\n", variables[i].name, variables[i].value);
            return;
        }
        break;
    case 'u':
        if (strncmp(start, "unassign ", 9) == 0)
        {
            char var_name_to_unassign[MAX_TOKEN_LEN];
            char *var_start = lower_input + (start - lower_input) + 9;
            while (isspace((unsigned char)*var_start))
                var_start++;
            strncpy(var_name_to_unassign, var_start, MAX_TOKEN_LEN - 1);
            var_name_to_unassign[MAX_TOKEN_LEN - 1] = '\0';
            if (unassign_variable(var_name_to_unassign))
            {
                printf("Unassigned variable '%s'.\n", var_name_to_unassign);
            }
            else
            {
                fprintf(stderr, "%sError: %sVariable '%s' not found.\n", COL_RED, COL_RESET, var_name_to_unassign);
            }
            return;
        }
        break;
    case 'd':
        if (strcmp(start, "degrees") == 0)
        {
            use_degrees = true;
            printf("%sMode set to Degrees.%s\n", COL_YELLOW, COL_RESET);
            return;
        }
        break;
    case 'r':
        if (strcmp(start, "radians") == 0)
        {
            use_degrees = false;
            printf("%sMode set to Radians.%s\n", COL_YELLOW, COL_RESET);
            return;
        }
        break;
    }
    // --- Expression Processing ---
    Token output_queue[MAX_EXPR_LEN];
    int output_count = 0;
    current_error = ERR_NONE;
    double result = NAN;
    char *equals_sign = strchr(input, '=');
    if (equals_sign && (!strchr(equals_sign + 1, '=')))
    { // Handle assignment if there is exactly one '='
        *equals_sign = '\0';
        char var_name[MAX_TOKEN_LEN];
        strncpy(var_name, input, MAX_TOKEN_LEN - 1);
        var_name[MAX_TOKEN_LEN - 1] = '\0';
        char *v_start = var_name;
        while (isspace((unsigned char)*v_start))
            v_start++;
        char *v_end = v_start + strlen(v_start) - 1;
        while (v_end > v_start && isspace((unsigned char)*v_end))
            v_end--;
        *(v_end + 1) = '\0';
        to_lowercase(v_start);
        if (is_reserved_keyword(v_start))
        {
            fprintf(stderr, "%s%sError: %sCannot assign to reserved keyword '%s'.\n", COL_BOLD, COL_RED, COL_RESET, v_start);
            return;
        }
        if (shunting_yard(equals_sign + 1, output_queue, &output_count))
        {
            result = eval_rpn(output_queue, output_count);
            if (current_error == ERR_NONE && !isnan(result))
            {
                if (set_variable(v_start, result))
                {
                    printf("%s%s%s = %s%.10g%s\n", COL_YELLOW, v_start, COL_RESET, COL_GREEN, result, COL_RESET);
                    last_result = result;
                    add_to_history(result);
                }
            }
        }
    }
    else
    { // Standard evaluation
        char final_expr[MAX_EXPR_LEN];
        char *trimmed_input_start = input;
        while (isspace((unsigned char)*trimmed_input_start))
            trimmed_input_start++;
        if (strchr("+-*/%^", trimmed_input_start[0]))
        {
            snprintf(final_expr, sizeof(final_expr), "%.10g%s", last_result, trimmed_input_start);
        }
        else
        {
            strncpy(final_expr, trimmed_input_start, sizeof(final_expr) - 1);
            final_expr[sizeof(final_expr) - 1] = '\0';
        }
        if (shunting_yard(final_expr, output_queue, &output_count))
        {
            result = eval_rpn(output_queue, output_count);
            if (current_error == ERR_NONE && !isnan(result))
            {
                printf("%s%s%.10g%s\n", COL_BOLD, COL_GREEN, result, COL_RESET);
                last_result = result;
                add_to_history(result);
            }
        }
    }
    print_error();
}
// --- Main Function ---
int main(int argc, char *argv[])
{
#ifdef _WIN32
    enable_windows_ansi();
#endif
    if (argc > 1)
    { // Non-interactive mode
        size_t total_len = 0;
        for (int i = 1; i < argc; i++)
            total_len += strlen(argv[i]);
        char *expr = (char *)malloc(total_len + 1);
        if (!expr)
        {
            fprintf(stderr, "Memory allocation failed.\n");
            return 1;
        }
        expr[0] = '\0';
        for (int i = 1; i < argc; i++)
            strcat(expr, argv[i]);
        Token output_queue[MAX_EXPR_LEN];
        int output_count = 0;
        current_error = ERR_NONE;
        double result = NAN;
        if (shunting_yard(expr, output_queue, &output_count))
        {
            result = eval_rpn(output_queue, output_count);
        }
        if (current_error != ERR_NONE)
        {
            print_error();
            free(expr);
            return 1;
        }
        printf("%.10g\n", result);
        free(expr);
    }
    else
    { // Interactive mode
        printf("%s%s=== Calculator ===%s\n", COL_BOLD, COL_BLUE, COL_RESET);
        printf("Type '%shelp%s' for features or '%sexit%s' to quit.\n", COL_GREEN, COL_RESET, COL_GREEN, COL_RESET);
        char input[MAX_EXPR_LEN];
        while (1)
        {
            printf("%s>%s ", COL_CYAN, COL_RESET);
            if (!fgets(input, sizeof(input), stdin))
            {
                printf("%sduzgun kapat bida lavuk%s\n", COL_CYAN, COL_RESET);
                break;
            }
            if (strlen(input) > 1)
            {
                process_input(input);
            }
        }
    }
    return 0;
}