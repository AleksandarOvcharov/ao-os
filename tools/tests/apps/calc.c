/* Host test: what calculator.aob works out (apps/shared/calc.h). */
#include <stdio.h>
#include <string.h>
#include "shared/calc.h"

static int checks, failed;

static void is(const char* text, const char* want) {
    char out[32] = "";
    const char* problem = calc(text, out);
    checks++;
    if (strcmp(problem ? "error" : out, want) == 0) return;
    printf("FAIL %s = %s, not %s\n", text, problem ? problem : out, want);
    failed++;
}

int main(void) {
    is("1+2*3", "7"); is("(1+2)*3", "9"); is("2(3+4)", "14"); is(" 8 / 4 / 2 ", "1"); is("7-10", "-3"); is("--5", "5"); is("-(2+3)*2", "-10"); is("2*-3", "-6");
    is("0.1+0.2", "0.3"); is("1/3", "0.33333333"); is("2/3", "0.66666667"); is("1/3*3", "1"); is("-2/3", "-0.66666667"); is("1,5*2", "3"); is(".5+1.", "1.5");
    is("1.23456789", "1.23456789"); is("0.000000004", "0"); is("-0.000000001", "0"); is("0.00000001", "0.00000001"); is("100-99.99", "0.01"); is("-1.5*1.5", "-2.25");
    is("200+10%", "220"); is("200-10%", "180"); is("50%", "0.5"); is("200*10%", "20"); is("(5+5%)", "5.25"); is("10%%", "0.001"); is("100+(10%)", "100.1");
    is("999999999999999", "999999999999999"); is("999999999999999+1", "error"); is("999999999999999.5+0.5", "error"); is("1000000000000000", "error");
    is("30000000*30000000", "900000000000000"); is("99999999*99999999", "error"); is("-99999999*99999999", "error"); is("999999999999999*999999999999999", "error");
    is("999999999999999/0.0001", "error"); is("1/0", "error"); is("1/(2-2)", "error"); is("0/5", "0"); is("123456789012345/5", "24691357802469");
    is("", "error"); is("1+", "error"); is("1+a", "error"); is(")", "error"); is("1)", "error"); is("1..2", "error"); is("(1+2", "3"); is("*2", "error"); is("1 2", "error");
    char deep[500];
    memset(deep, '(', 400); strcpy(deep + 400, "1"); is(deep, "error");
    memset(deep, '-', 400); is(deep, "error");
    if (failed) return 1;
    printf("PASS calculator (%d checks)\n", checks);
    return 0;
}
