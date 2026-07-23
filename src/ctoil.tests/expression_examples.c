#include <stdlib.h>

// emit_il:file validate

// Supporting functions
int recursiveFunction(int condition) {
    return condition != 1 ? 1 : 0;
}

int complexOperandTenary(int condition) {
    return (condition == 42) ? 1 : 0;
}

int customFunction(int x, int y) {
    return x + y;
}

int anotherFunction(int m, int n) {
    return m * n;
}

// emit_il:pattern mul
// emit_il:pattern add
int ExpressionFunction() {
    int a = 5, b = 3, c = 2, result;

    // Arithmetic expressions
    result = a + b * c;  // Order matters
    return result;
}

int ExpressionFunctionHalf() {
    int a = 5, b = 3, c = 2, result;

    // Arithmetic expressions
    result = a * b + c;  // Order matters
    return result;
}

int ExpressionFunctionHalf2() {
    int a = 5, b = 3, c = 2, result;

    // Arithmetic expressions
    result = a * b * c;  // Order matters
    return result;
}

// emit_il:pattern ceq
// emit_il:pattern and
// emit_il:pattern or
int ExpressionFunctionHalf3() {
    int a = 5, b = 3, c = 2, result;

    // Arithmetic expressions
    result = !(a) | b & c;  // Order matters
    return result;
}

int ExpressionFunctionHalf4() {
    int a = 5, b = 3, c = 2, result;

    // Arithmetic expressions
    result = a + b + c;  // Order does not matter
    return result;
}

// emit_il:pattern add
// emit_il:pattern mul
int ExpressionFunction2() {
    int a = 5, b = 3, c = 2, result;
    result = (a + b) * c;  // Parentheses change order
    return result;
}

int ExpressionFunction3() {
    // Relational expressions
    int x = 7, y = 5, z = 2;
    int result = x > y && y > z;  // Short-circuit AND
    return result;
}

int ExpressionFunction3half() {
    // Relational expressions
    int x = 7, y = 5, z = 2;
    int result = x > (y+1) && y > z;  // Short-circuit AND
    return result;
}

// emit_il:pattern cgt
// emit_il:pattern clt
// emit_il:pattern brfalse logical_false_
// emit_il:pattern brtrue logical_true_
int ExpressionFunction3half2() {
    // Relational expressions
    int x = 7, y = 5, z = 2;
    int result = x > (y + 1) || y > z && x < z;  // complex
    return result;
}

int ExpressionFunction4() {
    // Logical expressions
    int p = 1, q = 0, r = 1;
    int result = p || q && r;  // Logical AND has higher precedence
    return result;
}

int ExpressionFunction4Half() {
    // Logical expressions
    int p = 1, q = 0, r = 1;
    int result = p || q && r && p && q || r;  // Logical AND has higher precedence
    return result;
}

// emit_il:pattern mul
// emit_il:pattern stloc d
int ExpressionFunction5() {
    // Assignment expressions
    int d = 10, e = 5;
    int result = d += e * 2;  // Compound assignment with multiplication
    return result;
}

int ExpressionFunction6() {
    // Bitwise expressions
    int m = 5, n = 3, o = 1;
    int result = m & n | o;  // Bitwise AND has higher precedence than OR
    return result;
}

// emit_il:pattern brfalse if_false_
// emit_il:pattern mul
// emit_il:pattern if_end_
int ExpressionFunction7() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Compound expression with conditional operator
    result = (a > b) ? (c * d) : (e + f);
    return result;
}

int ExpressionFunction8() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Complex arithmetic expression with parentheses
    result = ((a + b) * (c - d)) / (e % f);
    return result;
}

// emit_il:pattern xor
// emit_il:pattern shl
int ExpressionFunction9() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Bitwise XOR and Shift combination
    result = (a ^ b) << c;
    return result;
}

int ExpressionFunction10() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Logical OR and Assignment expression
    int condition = 1;
    result = (condition || (d += e)) && (f *= 2);
    return result;
}

int ExpressionFunction11() {
    // Example 5: Pre and Post increment/decrement operators
    int x = 5, y, result;
    y = x++ +x;
    y = x+ ++x;
    y = x+++x;
    y = x-- -x;
    y = x- --x;
    y = x---x;
    y = ++x-x--;
    y = x++ + ++x;
    y = x-- - --x;
    result = y;
    return result;
}

// Nested conditional operators
// emit_il:pattern cgt
// emit_il:pattern brfalse if_false_
int ExpressionFunction12() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Nested conditional operators
    result = (a > b) ? ((c > d) ? d : e) : f;
    return result;
}

// emit_il:pattern and
// emit_il:pattern brtrue logical_true_
int ExpressionFunction13() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Bitwise AND with logical OR
    result = (a & b) || (c && d);
    return result;
}

// emit_il:pattern brfalse if_false_
// emit_il:pattern add
int ExpressionFunction14() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Compound assignment with ternary operator
    result = (a > b) ? (c += d) : (e -= f);
    return result;
}

// emit_il:pattern div
// emit_il:pattern conv.i4
int ExpressionFunction15() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Example 4: Floating-point arithmetic and type casting
    float x = 5.5, y = 2.0;
    result = (int)(x / y);
    return result;
}

int ExpressionFunction16() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result = 1;
    // Loop and bitwise operations
    for (int i = 0; i < 5; ++i) {
        result ^= i;
    }
    return result;
}

int ExpressionFunction17() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Recursive function with conditional expression
    result = recursiveFunction(a > b) ? (c * d) : (e + f);
    return result;
}

int ExpressionFunction18() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Complex bitwise and logical operations
    result = (a & b) || ((c || d) && (e & f));
    return result;
}

int ExpressionFunction19() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Compound assignment with bitwise shift
    result = (a << b) + (c >>= 1);
    return result;
}

int ExpressionFunction20() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Floating-point arithmetic with modulus
    float x = 8.5, y = 3.0;
    result = ((int)x % (int)y) + (int)(x / y);
    return result;
}

// emit_il:pattern call int32 Global::customFunction(int32, int32)
// emit_il:pattern call int32 Global::anotherFunction(int32, int32)
// emit_il:pattern mul
int ExpressionFunction21() {
    int a = 5, b = 3, c = 2, d = 10, e = 7, f = 4, result;
    // Complex expression with function calls
    result = customFunction(a, b) * anotherFunction(c, d);
    return result;
}

// emit_il:pattern brfalse if_false_
int ExpressionFunction22() {
    return 1 ? 0 : (2 == 3 ? -1 : 0);
}

// emit_il:pattern ceq
// emit_il:pattern brfalse if_false_
int ExpressionFunction23() {
    int a = 1 + (1 == 1 ? 1 : 0) + 2;
    return a;
}
