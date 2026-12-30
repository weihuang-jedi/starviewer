#include "batchoptions.h"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>

#include <yaml-cpp/yaml.h>

namespace
{
    string lower(const string& s)
    {
        string r = s;
        transform(r.begin(), r.end(), r.begin(), ::tolower);
        return r;
    }

    // Full-consumption integer parse; false on empty, trailing junk or overflow.
    bool to_int(const string& s, int& v)
    {
        if(s.empty())
            return false;
        errno = 0;
        char* end = nullptr;
        long l = strtol(s.c_str(), &end, 10);
        if(errno != 0 || end == s.c_str() || *end != '\0' || l < INT_MIN || l > INT_MAX)
            return false;
        v = (int) l;
        return true;
    }

    // Qt's own command line options (QGuiApplication/QApplication); QApplication removes them
    // later, so they are not "unknown" here.
    bool is_qt_value_option(const string& o)
    {
        static const char* names[] = {"-platform", "-platformpluginpath", "-platformtheme",
                                      "-plugin", "-display", "-geometry", "-qwindowgeometry",
                                      "-qwindowicon", "-qwindowtitle", "-style", "-stylesheet",
                                      "-session", "-title", nullptr};
        for(int i = 0; names[i]; ++i)
            if(o == names[i])
                return true;
        return false;
    }

    bool is_qt_flag_option(const string& o)
    {
        static const char* names[] = {"-reverse", "-nograb", "-dograb", "-sync",
                                      "-widgetcount", nullptr};
        for(int i = 0; names[i]; ++i)
            if(o == names[i])
                return true;
        return false;
    }
}

bool wants_help(int argc, char** argv)
{
    for(int n = 1; n < argc; ++n)
    {
        string a = lower(argv[n]);
        if(a == "-help" || a == "-h" || a == "--help")
            return true;
    }
    return false;
}

void print_usage(ostream& os, const char* argv0)
{
    os << "Usage: " << argv0 << " -yaml <config.yaml> [options]\n"
       << "\n"
       << "Interactive (GUI) mode is the default. Options:\n"
       << "  -help, -h, --help    print this text and exit\n"
       << "  -yaml <file>         run configuration (required)\n"
       << "\n"
       << "Batch (headless) export, needs an X server (e.g. xvfb-run -a):\n"
       << "  -batch               render one frame, write an image and exit\n"
       << "  -o <file>            output image (.png default, .jpg allowed); implies -batch\n"
       << "  -var <name>          variable to show (default: the model's default variable)\n"
       << "  -level <k>           NetCDF level index along the vertical dimension (0 = first)\n"
       << "  -time <t>            time index (0 = first)\n"
       << "  -width <px>          image width,  64..8192 (default 1024)\n"
       << "  -height <px>         image height, 64..8192 (default 768)\n"
       << "  -colormap <name>     colormap from $STARVIEWERHOME/colormaps/<name>.rgb\n"
       << "  -timeout <s>         watchdog, 1..3600 seconds (default 120)\n"
       << "\n"
       << "The YAML file may hold the same keys in a \"batch:\" section (output, var, level, time,\n"
       << "width, height, colormap, view: {flat, colorbar, background}); command line options win.\n"
       << "\n"
       << "Batch mode prints one line on stdout:\n"
       << "  BATCH model=.. var=.. level=.. time=.. min=.. max=.. mean=.. range_min=.. range_max=..\n"
       << "        width=.. height=.. grab=fb|window out=..\n"
       << "Exit codes: 0 ok, 2 usage error, 3 data/config error, 4 render/save error,\n"
       << "            5 timeout, 6 no X display.\n";
}

int parse_args(int argc, char** argv, string& yaml, bool& hasYaml,
               BatchOptions& opts, string& err)
{
    hasYaml = false;

    // First pass: does the user want batch mode? (decides how unknown options are treated)
    for(int n = 1; n < argc; ++n)
    {
        string a = lower(argv[n]);
        if(a == "-batch" || a == "-o")
            opts.batch = true;
    }

    int n = 1;
    while(n < argc)
    {
        string opt = lower(argv[n]);

        // value-taking options: check the value exists (F1)
        bool takesValue = (opt == "-yaml" || opt == "-o" || opt == "-var" || opt == "-level" ||
                           opt == "-time" || opt == "-width" || opt == "-height" ||
                           opt == "-colormap" || opt == "-timeout");

        if(takesValue && n + 1 >= argc)
        {
            err = "option " + string(argv[n]) + " needs a value";
            return SV_EXIT_USAGE;
        }

        if(opt == "-yaml")
        {
            yaml = argv[++n];
            hasYaml = true;
        }
        else if(opt == "-batch")
        {
            opts.batch = true;
        }
        else if(opt == "-o")
        {
            opts.out = argv[++n];
            opts.batch = true;
            if(opts.out.empty())
            {
                err = "option -o needs a non-empty file name";
                return SV_EXIT_USAGE;
            }
        }
        else if(opt == "-var")
        {
            opts.var = argv[++n];
        }
        else if(opt == "-colormap")
        {
            opts.colormap = argv[++n];
        }
        else if(opt == "-level" || opt == "-time" || opt == "-width" ||
                opt == "-height" || opt == "-timeout")
        {
            string val = argv[++n];
            int v = 0;
            if(!to_int(val, v))
            {
                err = "option " + opt + ": '" + val + "' is not an integer";
                return SV_EXIT_USAGE;
            }

            if(opt == "-level" || opt == "-time")
            {
                if(v < 0)
                {
                    err = "option " + opt + " must be >= 0";
                    return SV_EXIT_USAGE;
                }
                if(opt == "-level")
                    opts.level = v;
                else
                    opts.time = v;
            }
            else if(opt == "-width" || opt == "-height")
            {
                if(v < 64 || v > 8192)
                {
                    err = "option " + opt + " must be in [64, 8192]";
                    return SV_EXIT_USAGE;
                }
                if(opt == "-width")
                    opts.width = v;
                else
                    opts.height = v;
            }
            else
            {
                if(v < 1 || v > 3600)
                {
                    err = "option -timeout must be in [1, 3600]";
                    return SV_EXIT_USAGE;
                }
                opts.timeout = v;
            }
        }
        else if(is_qt_value_option(opt))
        {
            if(n + 1 < argc)
                ++n;
        }
        else if(is_qt_flag_option(opt))
        {
        }
        else if(opts.batch)
        {
            err = "unknown option " + string(argv[n]);
            return SV_EXIT_USAGE;
        }
        else
        {
            cerr << "Unprocessed argv[" << n << "]: " << argv[n] << endl;
        }

        ++n;
    }

    return SV_EXIT_OK;
}

int finalize_batch_options(BatchOptions& opts, string& err)
{
    if(0 == opts.width)
        opts.width = 1024;
    if(0 == opts.height)
        opts.height = 768;
    if(0 == opts.timeout)
        opts.timeout = 120;

    if(opts.batch && opts.out.empty())
    {
        err = "batch mode needs an output file: -o <file> or batch.output in the YAML file";
        return SV_EXIT_USAGE;
    }

    return SV_EXIT_OK;
}

namespace
{
    // Optional scalar getters for the "batch:" section: 0 = absent, 1 = ok, -1 = wrong type.
    int yaml_string(const YAML::Node& node, const char* key, string& v)
    {
        if(!node[key].IsDefined() || node[key].IsNull())
            return 0;
        if(!node[key].IsScalar())
            return -1;
        v = node[key].as<string>();
        return 1;
    }

    int yaml_int(const YAML::Node& node, const char* key, int& v)
    {
        string s;
        int r = yaml_string(node, key, s);
        if(1 != r)
            return r;
        return to_int(s, v) ? 1 : -1;
    }

    int yaml_bool(const YAML::Node& node, const char* key, int& v)
    {
        string s;
        int r = yaml_string(node, key, s);
        if(1 != r)
            return r;
        s = lower(s);
        if(s == "true" || s == "yes" || s == "on" || s == "1")
            v = 1;
        else if(s == "false" || s == "no" || s == "off" || s == "0")
            v = 0;
        else
            return -1;
        return 1;
    }
}

int merge_yaml_batch(const string& yaml, BatchOptions& opts, string& err)
{
    YAML::Node config;
    try
    {
        config = YAML::LoadFile(yaml);
    }
    catch(const YAML::Exception& e)
    {
        err = "config error: " + yaml + ": " + e.what();
        return SV_EXIT_DATA;
    }

    if(!config.IsMap() || !config["batch"].IsDefined() || config["batch"].IsNull())
        return SV_EXIT_OK;

    YAML::Node b = config["batch"];
    if(!b.IsMap())
    {
        err = "batch: in " + yaml + " must be a mapping";
        return SV_EXIT_USAGE;
    }

    static const char* known[] = {"output", "var", "level", "time", "width", "height",
                                  "colormap", "view", nullptr};
    static const char* knownView[] = {"flat", "colorbar", "background", nullptr};

    for(YAML::const_iterator it = b.begin(); it != b.end(); ++it)
    {
        string k = it->first.as<string>();
        bool ok = false;
        for(int i = 0; known[i]; ++i)
            if(k == known[i])
                ok = true;
        if(!ok)
            cerr << "starviewer: warning: unknown key batch." << k << " ignored" << endl;
    }

    string s;
    int v = 0;
    int r = 0;

    auto bad = [&](const string& key, const string& what) {
        err = "batch." + key + " in " + yaml + ": " + what;
        return SV_EXIT_USAGE;
    };

    if(-1 == (r = yaml_string(b, "output", s))) return bad("output", "must be a string");
    if(1 == r && opts.out.empty()) opts.out = s;

    if(-1 == (r = yaml_string(b, "var", s))) return bad("var", "must be a string");
    if(1 == r && opts.var.empty()) opts.var = s;

    if(-1 == (r = yaml_string(b, "colormap", s))) return bad("colormap", "must be a string");
    if(1 == r && opts.colormap.empty()) opts.colormap = s;

    if(-1 == (r = yaml_int(b, "level", v)) || (1 == r && v < 0)) return bad("level", "must be an integer >= 0");
    if(1 == r && opts.level < 0) opts.level = v;

    if(-1 == (r = yaml_int(b, "time", v)) || (1 == r && v < 0)) return bad("time", "must be an integer >= 0");
    if(1 == r && opts.time < 0) opts.time = v;

    if(-1 == (r = yaml_int(b, "width", v)) || (1 == r && (v < 64 || v > 8192))) return bad("width", "must be an integer in [64, 8192]");
    if(1 == r && 0 == opts.width) opts.width = v;

    if(-1 == (r = yaml_int(b, "height", v)) || (1 == r && (v < 64 || v > 8192))) return bad("height", "must be an integer in [64, 8192]");
    if(1 == r && 0 == opts.height) opts.height = v;

    if(b["view"].IsDefined() && !b["view"].IsNull())
    {
        YAML::Node view = b["view"];
        if(!view.IsMap())
            return bad("view", "must be a mapping");

        for(YAML::const_iterator it = view.begin(); it != view.end(); ++it)
        {
            string k = it->first.as<string>();
            bool ok = false;
            for(int i = 0; knownView[i]; ++i)
                if(k == knownView[i])
                    ok = true;
            if(!ok)
                cerr << "starviewer: warning: unknown key batch.view." << k << " ignored" << endl;
        }

        if(-1 == (r = yaml_bool(view, "flat", v))) return bad("view.flat", "must be true or false");
        if(1 == r && opts.flat < 0) opts.flat = v;

        if(-1 == (r = yaml_bool(view, "colorbar", v))) return bad("view.colorbar", "must be true or false");
        if(1 == r && opts.colorbar < 0) opts.colorbar = v;

        if(-1 == (r = yaml_string(view, "background", s))) return bad("view.background", "must be black or white");
        if(1 == r)
        {
            s = lower(s);
            if(s != "black" && s != "white")
                return bad("view.background", "must be black or white");
            if(opts.background.empty())
                opts.background = s;
        }
    }

    return SV_EXIT_OK;
}
