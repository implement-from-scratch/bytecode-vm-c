/* Unit tests for src/vm.c: Mini programs and what they print. */
#include "run.h"

static void test_arithmetic_and_printing(void)
{
    EXPECT_OUTPUT("print 1 + 2 * 3;", "7\n");
    EXPECT_OUTPUT("print (1 + 2) * 3;", "9\n");
    EXPECT_OUTPUT("print 10 / 4;", "2.5\n");
    EXPECT_OUTPUT("print 10 % 4;", "2\n");
    EXPECT_OUTPUT("print -3 - -4;", "1\n");
    EXPECT_OUTPUT("print 0.1 + 0.2;", "0.3\n"); /* 14 significant digits */
    EXPECT_OUTPUT("print 1 / 0; print -1 / 0;", "inf\n-inf\n");
    EXPECT_OUTPUT("print 0 / 0;", "nan\n");
    EXPECT_OUTPUT("print 1234567890123;", "1234567890123\n");
}

static void test_comparison_and_logic(void)
{
    EXPECT_OUTPUT("print 1 < 2; print 2 <= 2; print 3 > 4; print 4 >= 5;",
                  "true\ntrue\nfalse\nfalse\n");
    EXPECT_OUTPUT("print 1 == 1; print 1 == \"1\"; print nil == false; print nil != nil;",
                  "true\nfalse\nfalse\nfalse\n");
    EXPECT_OUTPUT("print !nil; print !0; print !\"\";",
                  "true\nfalse\nfalse\n"); /* only nil, false are falsey */
    /* and/or return an operand, not a boolean, and skip the right side. */
    EXPECT_OUTPUT("print nil or \"default\"; print 1 and 2; print false and undefined_name;",
                  "default\n2\nfalse\n");
}

static void test_strings(void)
{
    EXPECT_OUTPUT("print \"con\" + \"cat\";", "concat\n");
    EXPECT_OUTPUT("print \"a\" == \"a\"; print \"a\" + \"b\" == \"ab\";", "true\ntrue\n");
    EXPECT_OUTPUT("print \"tab\\there\\n\\\"q\\\" \\\\\";", "tab\there\n\"q\" \\\n");
    EXPECT_OUTPUT("let s = \"\"; let i = 0; while i < 3 { s = s + \"ab\"; i = i + 1; } print s;",
                  "ababab\n");
}

static void test_variables_and_scope(void)
{
    EXPECT_OUTPUT("let a = 1; a = a + 1; print a;", "2\n");
    EXPECT_OUTPUT("let a; print a;", "nil\n");
    EXPECT_OUTPUT("let a = \"global\"; { let a = \"outer\"; { let a = \"inner\"; print a; } print "
                  "a; } print a;",
                  "inner\nouter\nglobal\n");
    EXPECT_OUTPUT("let a = 1; let b = 2; a = b = 3; print a; print b;", "3\n3\n"); /* right-assoc */
    EXPECT_OUTPUT("{ let x = 1; { let y = x + 1; x = y * 10; } print x; }", "20\n");
}

static void test_control_flow(void)
{
    EXPECT_OUTPUT("if 1 > 2 { print \"a\"; } else if 2 > 1 { print \"b\"; } else { print \"c\"; }",
                  "b\n");
    EXPECT_OUTPUT("let i = 0; let sum = 0; while i < 100 { i = i + 1; sum = sum + i; } print sum;",
                  "5050\n");
    EXPECT_OUTPUT("let n = 0; while n < 3 { let sq = n * n; print sq; n = n + 1; }", "0\n1\n4\n");
}

static void test_functions(void)
{
    EXPECT_OUTPUT("fn greet(name) { return \"hi \" + name; } print greet(\"mini\");", "hi mini\n");
    EXPECT_OUTPUT("fn nothing() {} print nothing();", "nil\n");
    EXPECT_OUTPUT(
        "fn early(x) { if x { return 1; } return 2; } print early(true); print early(nil);",
        "1\n2\n");
    EXPECT_OUTPUT(
        "fn fib(n) { if n < 2 { return n; } return fib(n - 1) + fib(n - 2); } print fib(20);",
        "6765\n");
    /* Functions are values. */
    EXPECT_OUTPUT("fn twice(f, x) { return f(f(x)); } fn inc(x) { return x + 1; } print twice(inc, "
                  "5); print inc;",
                  "7\n<fn inc>\n");
    /* A function may call one defined later, as long as it runs after. */
    EXPECT_OUTPUT("fn a() { return b(); } fn b() { return \"b\"; } print a();", "b\n");
    /* Locals in a function do not disturb the caller's stack. */
    EXPECT_OUTPUT(
        "fn f(a) { let b = a * 2; { let c = b + 1; return c; } } let x = 5; print f(x) + x;",
        "16\n");
}

static void test_runtime_errors(void)
{
    EXPECT_ERROR(
        "print 1 + nil;",
        VM_RUNTIME_ERROR,
        "runtime error: operands of '+' must be two numbers or two strings, not number and nil");
    EXPECT_ERROR("print \"a\" < \"b\";",
                 VM_RUNTIME_ERROR,
                 "operands of '<' must be numbers, not string and string");
    EXPECT_ERROR("print -\"a\";", VM_RUNTIME_ERROR, "operand of '-' must be a number, not string");
    EXPECT_ERROR("print nope;", VM_RUNTIME_ERROR, "undefined variable 'nope'");
    EXPECT_ERROR("nope = 1;", VM_RUNTIME_ERROR, "undefined variable 'nope'");
    EXPECT_ERROR("let x = 1; x();", VM_RUNTIME_ERROR, "can only call functions, not a number");
    EXPECT_ERROR("fn f(a, b) {} f(1);", VM_RUNTIME_ERROR, "f expects 2 arguments but got 1");
    EXPECT_ERROR("fn forever(n) { return forever(n + 1); } forever(0);",
                 VM_RUNTIME_ERROR,
                 "stack overflow (more than 256 nested calls)");
    /* The trace names each active call, innermost first. */
    EXPECT_ERROR("fn inner() { return 1 + nil; }\nfn outer() { return inner(); }\nouter();",
                 VM_RUNTIME_ERROR,
                 "  [line 1] in inner\n  [line 2] in outer\n  [line 3] in script\n");
    EXPECT_ERROR("print 1 +;", VM_COMPILE_ERROR, "expected an expression");
}

static void run_all(void)
{
    test_arithmetic_and_printing();
    test_comparison_and_logic();
    test_strings();
    test_variables_and_scope();
    test_control_flow();
    test_functions();
    test_runtime_errors();
}

int main(void)
{
    run_all();
    /* The same programs again, collecting before every allocation: any
     * object the roots miss is freed while still in use, and the output
     * (or the sanitizers and valgrind) shows it. */
    g_gc_stress = true;
    run_all();
    printf("vm tests passed (also with a collection before every allocation)\n");
    return 0;
}
