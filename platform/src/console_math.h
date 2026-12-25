// Local arithmetic for console arguments. No evaluator, variable environment or host calls.
#pragma once

#include "purr/math.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>

typedef struct console_expression {
    const char *at;
    const char *error;
} console_expression;

static char peek(console_expression *x)
{
    while (isspace((unsigned char)*x->at)) ++x->at;
    return *x->at;
}

// Precedence climbing. Only nesting, unary signs and higher precedence operators add stack frames.
static double expression(console_expression *x, unsigned minimum, unsigned depth)
{
    if (depth > 32) {
        x->error = "Use fewer nested parentheses or signs.";
        return 0;
    }
    const char first = peek(x);
    double value;
    if (first == '(') {
        ++x->at;
        value = expression(x, 0, depth + 1);
        if (x->error) return 0;
        if (peek(x) != ')') {
            x->error = "Close the parenthesis.";
            return 0;
        }
        ++x->at;
    } else if (first == '+' || first == '-') {
        ++x->at;
        value = expression(x, 3, depth + 1);
        if (first == '-') value = -value;
    } else {
        char *end;
        errno = 0;
        value = strtod(x->at, &end);
        if (x->at == end || errno || !purr_is_finite_d(value)) {
            x->error = "Expected a finite number.";
            return 0;
        }
        x->at = end;
    }
    while (!x->error) {
        const char op = peek(x);
        const unsigned prec = op == '+' || op == '-' ? 1 : op == '*' || op == '/' ? 2 : 0;
        if (!prec || prec < minimum) break;
        ++x->at;
        const double right = expression(x, prec + 1, depth + 1);
        if (x->error) return 0;
        if (op == '/' && right == 0) {
            x->error = "Cannot divide by zero.";
            return 0;
        }
        switch (op) {
        case '+': value += right; break;
        case '-': value -= right; break;
        case '*': value *= right; break;
        case '/': value /= right; break;
        }
        if (!purr_is_finite_d(value)) x->error = "Result is out of range.";
    }
    return value;
}

static const char *calculate(const char *text, double *value)
{
    console_expression x = {text, NULL};
    *value = expression(&x, 0, 0);
    if (x.error) return x.error;
    return peek(&x) ? "Use numbers, +, -, *, / and parentheses." : NULL;
}
