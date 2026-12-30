#ifndef _BATCH_OPTIONS_H
#define _BATCH_OPTIONS_H

#include <iostream>
#include <string>

using namespace std;

// Exit codes of the command line / batch contract (see README "Batch / headless export").
enum BatchExitCode
{
    SV_EXIT_OK        = 0,
    SV_EXIT_USAGE     = 2,   // bad/missing option value, unknown option (batch), no output, unknown model
    SV_EXIT_DATA      = 3,   // YAML unreadable, variable/level/time not in file, exception during load
    SV_EXIT_RENDER    = 4,   // null/uniform image, save failed
    SV_EXIT_TIMEOUT   = 5,   // watchdog
    SV_EXIT_NODISPLAY = 6    // batch mode without DISPLAY / QT_QPA_PLATFORM
};

// Options of the headless batch mode. "Unset" sentinels (empty string, -1, 0) let the
// YAML "batch:" section fill what the command line did not give (CLI wins);
// finalize_batch_options() then applies the defaults.
struct BatchOptions
{
    bool   batch    = false;
    string out;                 // -o
    string var;                 // -var
    string colormap;            // -colormap
    int    level    = -1;       // -level (NetCDF index along the level dimension)
    int    time     = -1;       // -time
    int    width    = 0;        // -width  (default 1024)
    int    height   = 0;        // -height (default 768)
    int    timeout  = 0;        // -timeout seconds (default 120)

    // view toggles (YAML batch.view only); -1 = leave as is
    int    flat     = -1;
    int    colorbar = -1;
    string background;          // "", "black" or "white"
};

// True if argv contains -help, -h or --help (checked before QApplication exists).
bool wants_help(int argc, char** argv);

void print_usage(ostream& os, const char* argv0);

// Parses argv. Returns SV_EXIT_OK or SV_EXIT_USAGE (err holds the message).
// hasYaml is set when -yaml <file> was given. Qt's own options (-platform, -display, ...)
// are skipped so QApplication still sees them.
int parse_args(int argc, char** argv, string& yaml, bool& hasYaml,
               BatchOptions& opts, string& err);

// Reads the optional "batch:" section of the YAML file and fills every option that is
// still unset in opts (command line wins). Returns SV_EXIT_OK, SV_EXIT_USAGE (wrong type
// or value) or SV_EXIT_DATA (file cannot be read/parsed).
int merge_yaml_batch(const string& yaml, BatchOptions& opts, string& err);

// Applies defaults (1024x768, timeout 120). Returns SV_EXIT_OK or SV_EXIT_USAGE.
int finalize_batch_options(BatchOptions& opts, string& err);

#endif
