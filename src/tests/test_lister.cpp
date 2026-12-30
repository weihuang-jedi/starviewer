// Lister bounds tests (R11). No GL context is needed: Lister::setup only callocs, and
// reinitialize() calls glIsList/glDeleteLists only for non-zero ids, so the test resets
// every id it stored to 0 before reinitialize() and before the destructor.

#include <QOpenGLWidget>

#include <cstdlib>
#include <iostream>

#include "lister.h"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_failures;                                                    \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: "   \
                      << #cond << std::endl;                                 \
        }                                                                    \
    } while (0)

int main()
{
    std::cout << "test_lister" << std::endl;

    Lister* lister = new Lister();          // setup(801, 801, 121)

    // In-range set/get
    lister->set_xid(0, 11);
    lister->set_yid(800, 12);
    lister->set_zid(120, 13);
    CHECK(lister->get_xid(0) == 11);
    CHECK(lister->get_yid(800) == 12);
    CHECK(lister->get_zid(120) == 13);

    // Out of range: must be ignored (set) or return 0 (get), never touch memory
    lister->set_xid(-1, 99);
    lister->set_xid(801, 99);
    lister->set_yid(-5, 99);
    lister->set_yid(100000, 99);
    lister->set_zid(-1, 99);
    lister->set_zid(121, 99);
    CHECK(lister->get_xid(-1) == 0);
    CHECK(lister->get_xid(801) == 0);
    CHECK(lister->get_yid(-5) == 0);
    CHECK(lister->get_yid(100000) == 0);
    CHECK(lister->get_zid(-1) == 0);
    CHECK(lister->get_zid(121) == 0);
    // neighbours unchanged
    CHECK(lister->get_xid(800) == 0);
    CHECK(lister->get_zid(120) == 13);

    // Clear the ids we stored (id 0 => reinitialize never calls GL), then grow.
    lister->set_xid(0, 0);
    lister->set_yid(800, 0);
    lister->set_zid(120, 0);
    lister->reinitialize(900, 900, 200);
    CHECK(lister->get_zid(199) == 0);
    lister->set_zid(199, 21);
    CHECK(lister->get_zid(199) == 21);
    CHECK(lister->get_zid(200) == 0);
    lister->set_zid(199, 0);

    delete lister;

    std::cout << g_checks << " checks, " << g_failures << " failures" << std::endl;
    return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
