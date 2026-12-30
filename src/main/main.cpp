#include "mainwindow.h"
#include "batchoptions.h"
#include "batchrunner.h"

#include <QMessageBox>
#include <QTimer>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <memory>
#include <thread>

#include <unistd.h>

#include <yaml-cpp/yaml.h>

using namespace std;

namespace
{
    bool env_set(const char* name)
    {
        const char* v = getenv(name);
        return v && *v;
    }

    // Watchdog for batch mode. A thread (not a QTimer) so it also fires when the GUI
    // thread is stuck inside a GL call or a nested event loop.
    void start_watchdog(int seconds)
    {
        thread([seconds]() {
            this_thread::sleep_for(chrono::seconds(seconds));
            fprintf(stderr, "starviewer: batch: watchdog timeout after %d s\n", seconds);
            fflush(stderr);
            _exit(SV_EXIT_TIMEOUT);
        }).detach();
    }
}

int main(int argc, char *argv[])
{
    // F3: -help needs no X display, so handle it before QApplication exists.
    if(wants_help(argc, argv))
    {
        print_usage(cout, argv[0]);
        return SV_EXIT_OK;
    }

    // F4: no QSurfaceFormat/CoreProfile here. The renderer is fixed-function GL
    // (glBegin, display lists), which a core profile would break.

    string yamlfile;
    bool hasYAMLfile = false;
    BatchOptions opts;
    string err;

    int rc = parse_args(argc, argv, yamlfile, hasYAMLfile, opts, err);
    if(SV_EXIT_OK != rc)
    {
        cerr << "starviewer: " << err << endl;
        print_usage(cerr, argv[0]);
        return rc;
    }

    if(!hasYAMLfile)
    {
        print_usage(cout, argv[0]);
        return SV_EXIT_USAGE;
    }

    {
        ifstream fin(yamlfile.c_str());
        if(!fin.is_open())
        {
            cerr << "starviewer: config error: cannot read YAML file '" << yamlfile << "'" << endl;
            return SV_EXIT_DATA;
        }
    }

    // Optional YAML "batch:" section; command line options win.
    if(opts.batch)
    {
        rc = merge_yaml_batch(yamlfile, opts, err);
        if(SV_EXIT_OK != rc)
        {
            cerr << "starviewer: " << err << endl;
            return rc;
        }
    }

    rc = finalize_batch_options(opts, err);
    if(SV_EXIT_OK != rc)
    {
        cerr << "starviewer: " << err << endl;
        return rc;
    }

    if(!opts.batch && env_set("SV_DEBUG_LEVEL_SEQUENCE"))
        cerr << "starviewer: warning: SV_DEBUG_LEVEL_SEQUENCE is only used in batch mode, ignored" << endl;

    // The X check must run before QApplication is built, otherwise Qt aborts.
    if(opts.batch && !env_set("DISPLAY") && !env_set("QT_QPA_PLATFORM"))
    {
        cerr << "starviewer: batch mode needs an X server, e.g. xvfb-run -a starviewer ..." << endl;
        return SV_EXIT_NODISPLAY;
    }

    // Batch mode: stdout carries only the BATCH line; all other std::cout output
    // (progress messages from the models) goes to stderr.
    streambuf* coutbuf = cout.rdbuf();
    if(opts.batch)
        cout.rdbuf(cerr.rdbuf());

    QApplication app(argc, argv);

    unique_ptr<MainWindow> mainwindow;
    unique_ptr<BatchRunner> runner;

    try
    {
        mainwindow.reset(new MainWindow(yamlfile, opts.batch));

        if(opts.batch)
        {
            start_watchdog(opts.timeout);

            mainwindow->get_translator()->setFixedSize(opts.width, opts.height);
            mainwindow->adjustSize();
            mainwindow->show();

            runner.reset(new BatchRunner(mainwindow.get(), opts));
            QTimer::singleShot(0, runner.get(), SLOT(run()));
        }
        else
        {
            mainwindow->show();
        }

        rc = app.exec();   // F2
    }
    catch(const SVUsageError& e)
    {
        cerr << "starviewer: " << e.what() << endl;
        if(!opts.batch)
            QMessageBox::critical(nullptr, "StarViewer", e.what());
        rc = SV_EXIT_USAGE;
    }
    catch(const YAML::Exception& e)
    {
        cerr << "starviewer: config error: " << e.what() << endl;
        rc = SV_EXIT_DATA;
    }
    catch(const std::exception& e)
    {
        cerr << "starviewer: config error: " << e.what() << endl;
        rc = SV_EXIT_DATA;
    }
    catch(int n)
    {
        cerr << "starviewer: error " << n << " (is STARVIEWERHOME set?)" << endl;
        rc = SV_EXIT_DATA;
    }
    catch(...)
    {
        cerr << "starviewer: unknown exception during start-up" << endl;
        rc = SV_EXIT_DATA;
    }

    // Clean shutdown: the controller/translator destructors run here (R.4).
    runner.reset();
    mainwindow.reset();

    if(opts.batch)
        cerr << "batch: shutdown complete" << endl;

    cout.rdbuf(coutbuf);
    return rc;
}
