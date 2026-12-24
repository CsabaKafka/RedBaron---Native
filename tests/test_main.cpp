#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <iostream>

// Set by test_gamedata.cpp: 77 tells CTest "skipped".
int (*g_precheck)() = nullptr;

int main(int argc, char** argv) {
    if (g_precheck)
        if (const int rc = g_precheck()) return rc;
    doctest::Context ctx(argc, argv);
    return ctx.run();
}
