/**
 * @file    tlite.h
 * @brief   極簡單元測試巨集（不需安裝框架，gcc / clang / MSVC 都能編）。
 */
#ifndef TLITE_H
#define TLITE_H

#include <stdio.h>
#include <math.h>

extern int tl_fail;
extern int tl_checks;

#define CHECK(cond) do { tl_checks++; if (!(cond)) { tl_fail++; \
    printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); tl_checks++; \
    if (_a != _b) { tl_fail++; printf("  FAIL %s:%d  %s == %s  (%lld != %lld)\n", \
    __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

#define CHECK_NEAR(a, b, tol) do { double _a = (double)(a), _b = (double)(b); tl_checks++; \
    if (!(fabs(_a - _b) <= (tol))) { tl_fail++; printf("  FAIL %s:%d  %s ~= %s  (%g vs %g)\n", \
    __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

#define RUN(fn) do { int _f = tl_fail; fn(); printf("%-36s %s\n", #fn, tl_fail == _f ? "ok" : "FAILED"); } while (0)

#endif /* TLITE_H */
