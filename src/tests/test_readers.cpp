// Reader unit tests for sv_tests (plain main, no framework).
// Data: harness/testdata/*.nc from `harness/scripts/sv-container.sh testdata`,
// or the directory in the SV_TESTDATA environment variable.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include <netcdf.h>

#include "eagleglobalreader.h"
#include "eaglereader.h"
#include "ncreader.h"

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

#define CHECK_REL(a, b, tol)                                                 \
    do {                                                                     \
        ++g_checks;                                                          \
        double _a = (a), _b = (b);                                           \
        double _d = std::fabs(_a - _b) / std::max(std::fabs(_b), 1e-30);     \
        if (!(_d <= (tol))) {                                                \
            ++g_failures;                                                    \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK_REL failed: " \
                      << #a << " = " << _a << ", expected " << _b            \
                      << " (rel diff " << _d << " > " << (tol) << ")"        \
                      << std::endl;                                          \
        }                                                                    \
    } while (0)

static std::string testdata(const std::string& name)
{
    const char* dir = std::getenv("SV_TESTDATA");
    std::string d = (dir && *dir) ? std::string(dir) : std::string(SV_TESTDATA_DEFAULT);
    return d + "/" + name;
}

static bool contains(const std::vector<std::string>& v, const std::string& s)
{
    return std::find(v.begin(), v.end(), s) != v.end();
}

// --- ncReader on the synthetic UFS file -------------------------------------------
static void test_ncreader_ufs()
{
    std::cout << "test_ncreader_ufs" << std::endl;
    const std::string path = testdata("ufs_synth.nc");

    ncReader* r = new ncReader(path.c_str());

    CHECK(r->getNlon() == 192);
    CHECK(r->getNlat() == 96);
    CHECK(r->getNlev() == 32);
    CHECK(r->getNtim() == 1);
    CHECK(contains(r->getV2dNames(), "pressfc"));
    CHECK(contains(r->getV3dNames(), "tmp"));

    CHECK(r->getVarSize("tmp") == (size_t)192 * 96 * 32 * 1);
    float* tmp = r->getFloat("tmp");
    CHECK(tmp != NULL);
    delete[] tmp;

    const size_t n = r->getVarSize("pressfc");
    CHECK(n == (size_t)192 * 96);
    float* p = r->getFloat("pressfc");
    float pmin = p[0], pmax = p[0];
    for (size_t i = 1; i < n; ++i) {
        pmin = std::min(pmin, p[i]);
        pmax = std::max(pmax, p[i]);
    }
    delete[] p;
    // References: plan 20261209-review §4 (field_stats.py on ufs_synth.nc)
    CHECK_REL(pmin, 99245.2890625, 1e-6);
    CHECK_REL(pmax, 102124.359375, 1e-6);

    // R3: time_iso is char(time, nchars) with no NUL; the string must stay inside one record.
    size_t nchars = 0;
    {
        int ncid = -1, dimid = -1;
        CHECK(nc_open(path.c_str(), NC_NOWRITE, &ncid) == NC_NOERR);
        CHECK(nc_inq_dimid(ncid, "nchars", &dimid) == NC_NOERR);
        CHECK(nc_inq_dimlen(ncid, dimid, &nchars) == NC_NOERR);
        CHECK(nc_close(ncid) == NC_NOERR);
    }
    CHECK(nchars == 20);
    CHECK(r->getTimeString().size() <= nchars);
    // value written by harness/scripts/make_test_data.py
    CHECK(r->getTimeString() == "2025-01-01T06:00:00Z");

    delete r;
}

// --- EagleReader (LAM, Lambert conformal) ---------------------------------------
static void test_eagle_lam()
{
    std::cout << "test_eagle_lam" << std::endl;
    const std::string path = testdata("eagle_lam_synth.nc");

    // R1: the destructor used to delete[] _time twice; build and destroy repeatedly.
    for (int rep = 0; rep < 3; ++rep) {
        EagleReader* r = new EagleReader(path.c_str());

        CHECK(r->getNx() == 64);
        CHECK(r->getNy() == 48);
        CHECK(r->getNtime() == 1);
        CHECK(contains(r->getVarNames(), "t2m"));
        CHECK(r->getLongitude() != NULL);
        CHECK(r->getLatitude() != NULL);
        CHECK(r->get_ntimes() != NULL);

        // R7: CRS attributes read from the file
        CHECK(r->get_grid_mapping_name() == "lambert_conformal_conic");
        CHECK_REL(r->get_latitude_of_projection_origin(), 38.5, 1e-6);
        CHECK_REL(r->get_longitude_of_central_meridian(), 262.5, 1e-6);
        std::vector<float> sp = r->get_standard_parallel();
        CHECK(sp.size() == 2);
        if (sp.size() == 2) {
            CHECK_REL(sp[0], 38.5, 1e-6);
            CHECK_REL(sp[1], 38.5, 1e-6);
        }

        const size_t n = r->getVarSize("t2m");
        CHECK(n == (size_t)64 * 48);
        float* t = r->getFloat("t2m");
        float tmin = t[0], tmax = t[0];
        for (size_t i = 1; i < n; ++i) {
            tmin = std::min(tmin, t[i]);
            tmax = std::max(tmax, t[i]);
        }
        delete[] t;
        // Reference: harness/compare/field_stats.py eagle_lam_synth.nc t2m
        CHECK_REL(tmin, 279.2105407714844, 1e-6);
        CHECK_REL(tmax, 298.97528076171875, 1e-6);

        delete r;
    }
}

// --- EagleGlobalReader (regular lat-lon) -------------------------------------------
static void test_eagle_global()
{
    std::cout << "test_eagle_global" << std::endl;
    const std::string path = testdata("eagle_global_synth.nc");

    // R2: same double delete as R1
    for (int rep = 0; rep < 3; ++rep) {
        EagleGlobalReader* r = new EagleGlobalReader(path);

        CHECK(r->getNlon() == 144);
        CHECK(r->getNlat() == 73);
        CHECK(r->getNtime() == 1);
        CHECK(contains(r->getVarNames(), "t2m"));
        CHECK(r->getLongitude() != NULL && r->getLongitude()[0] == 0.0);
        CHECK(r->getLatitude() != NULL && r->getLatitude()[0] == 90.0);

        const size_t n = r->getVarSize("t2m");
        CHECK(n == (size_t)144 * 73);
        float* t = r->getFloat("t2m");
        float tmin = t[0], tmax = t[0];
        for (size_t i = 1; i < n; ++i) {
            tmin = std::min(tmin, t[i]);
            tmax = std::max(tmax, t[i]);
        }
        delete[] t;
        // Reference: harness/compare/field_stats.py eagle_global_synth.nc t2m
        CHECK_REL(tmin, 249.920654296875, 1e-6);
        CHECK_REL(tmax, 304.0, 1e-6);

        delete r;
    }
}

int main()
{
    test_ncreader_ufs();
    test_eagle_lam();
    test_eagle_global();

    std::cout << g_checks << " checks, " << g_failures << " failures" << std::endl;
    return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
