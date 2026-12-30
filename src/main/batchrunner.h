#ifndef _BATCH_RUNNER_H
#define _BATCH_RUNNER_H

#include <QObject>
#include <QImage>
#include <QString>

#include <string>
#include <vector>

#include "batchoptions.h"

class MainWindow;
class BaseTranslator;

// Drives one headless export: waits for the GL window, applies the batch options,
// renders, validates and saves the image, prints the BATCH line on stdout and
// leaves the event loop with the exit code (see BatchExitCode).
class BatchRunner : public QObject
{
    Q_OBJECT
    public:
        BatchRunner(MainWindow* mw, const BatchOptions& opts, QObject* parent = nullptr);

    public slots:
        void run();

    private:
        MainWindow* _mainwindow;
        BaseTranslator* _translator;
        BatchOptions _opts;

        int _run(string& err);
        bool _wait_exposed();
        int _render_frame(const string& path, int level, string& err);
        void _print_batch_line(int level, const QString& grab, const string& path);
        bool _parse_level_sequence(const char* text, vector<int>& levels, string& err);
};
#endif
