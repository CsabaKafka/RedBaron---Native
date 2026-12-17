#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <iostream>

// Von test_gamedata.cpp gesetzt: 77 meldet CTest "uebersprungen".
int (*g_precheck)() = nullptr;

int main(int argc, char** argv) {
    if (g_precheck)
        if (const int rc = g_precheck()) return rc;
    doctest::Context ctx(argc, argv);
    return ctx.run();
}
