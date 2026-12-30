#include "batchrunner.h"
#include "mainwindow.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageWriter>
#include <QSet>
#include <QStringList>
#include <QThread>
#include <QWindow>

#include <cmath>
#include <cstdio>
#include <exception>
#include <limits>
#include <map>
#include <vector>

#include <yaml-cpp/yaml.h>

BatchRunner::BatchRunner(MainWindow* mw, const BatchOptions& opts, QObject* parent)
           : QObject(parent)
{
    _mainwindow = mw;
    _translator = mw ? mw->get_translator() : nullptr;
    _opts = opts;
}

void BatchRunner::run()
{
    int rc = SV_EXIT_RENDER;
    string err;

    // Nothing may escape into the Qt event loop.
    try
    {
        rc = _run(err);
    }
    catch(const YAML::Exception& e)
    {
        err = string("config error: ") + e.what();
        rc = SV_EXIT_DATA;
    }
    catch(const std::exception& e)
    {
        err = string("error: ") + e.what();
        rc = SV_EXIT_DATA;
    }
    catch(int n)
    {
        err = "error " + to_string(n) + " (is STARVIEWERHOME set?)";
        rc = SV_EXIT_DATA;
    }
    catch(...)
    {
        err = "unknown exception";
        rc = SV_EXIT_DATA;
    }

    if(SV_EXIT_OK != rc)
        cerr << "starviewer: batch: " << err << endl;

    QCoreApplication::exit(rc);
}

bool BatchRunner::_wait_exposed()
{
    QElapsedTimer timer;
    timer.start();

    while(timer.elapsed() < 10000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

        QWindow* top = _mainwindow->windowHandle();
        QWindow* gl  = _translator->windowHandle();
        bool exposed = top && top->isExposed() && _translator->isVisible();
        if(gl)
            exposed = exposed && gl->isExposed();

        if(exposed)
        {
            // let the first resize/paint events through
            for(int n = 0; n < 5; ++n)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            return true;
        }

        QThread::msleep(20);
    }

    return false;
}

int BatchRunner::_run(string& err)
{
    if(nullptr == _translator)
    {
        err = "no translator";
        return SV_EXIT_RENDER;
    }

    if(!_wait_exposed())
    {
        err = "the GL window was not exposed within 10 s";
        return SV_EXIT_RENDER;
    }

    // 1. variable (checked against the translator's lists, never reaches the reader if unknown)
    if(!_opts.var.empty())
    {
        if(!_translator->batch_select_variable(_opts.var, err))
            return SV_EXIT_DATA;
    }

    // 2. level (NetCDF index along the level dimension)
    if(0 <= _opts.level)
    {
        if((1 >= _translator->batch_num_levels()) && (0 < _opts.level))
        {
            cerr << "starviewer: batch: warning: '" << _translator->get_varname()
                 << "' has no levels, -level " << _opts.level << " ignored (level=0)" << endl;
        }
        else if(!_translator->batch_set_level(_opts.level, err))
            return SV_EXIT_DATA;
    }

    // 3. time
    if(0 <= _opts.time)
    {
        if(!_translator->batch_set_time(_opts.time, err))
            return SV_EXIT_DATA;
    }

    // 4. colormap
    if(!_opts.colormap.empty())
    {
        const char* home = getenv("STARVIEWERHOME");
        if(!home || !*home)
        {
            err = "-colormap needs STARVIEWERHOME (colormaps are read from $STARVIEWERHOME/colormaps)";
            return SV_EXIT_DATA;
        }
        QString cmfile = QString(home) + "/colormaps/" + QString::fromStdString(_opts.colormap) + ".rgb";
        if(!QFileInfo(cmfile).isFile())
        {
            err = "colormap '" + _opts.colormap + "' not found (" + cmfile.toStdString() + ")";
            return SV_EXIT_DATA;
        }
        _translator->selectColorMap(QString::fromStdString(_opts.colormap));
    }

    // 5. view toggles (YAML batch.view); the slots set NV_STATUS_CHANGED themselves
    if(0 <= _opts.flat)
        _translator->selectFlat(_opts.flat);
    if(0 <= _opts.colorbar)
        _translator->selectColorBar(_opts.colorbar);
    if(!_opts.background.empty())
        _translator->selectBackground(("black" == _opts.background) ? 1 : 0);

    // Debug: SV_DEBUG_LEVEL_SEQUENCE="k1,k2,..." renders one frame per level in the same
    // process and GL context (tests the display-list cache). -o itself is not written.
    const char* seqenv = getenv("SV_DEBUG_LEVEL_SEQUENCE");
    if(seqenv && *seqenv)
    {
        vector<int> levels;
        if(!_parse_level_sequence(seqenv, levels, err))
            return SV_EXIT_DATA;

        int nlev = _translator->batch_num_levels();
        for(size_t i = 0; i < levels.size(); ++i)
        {
            if((0 > levels[i]) || (nlev <= levels[i]))
            {
                err = "SV_DEBUG_LEVEL_SEQUENCE: level " + to_string(levels[i]) + " out of range: '"
                    + _translator->get_varname() + "' has " + to_string(nlev) + " level(s)";
                return SV_EXIT_DATA;
            }
        }

        QString out = QString::fromStdString(_opts.out);
        int slash = out.lastIndexOf('/');
        int dot = out.lastIndexOf('.');
        QString stem = (dot > slash) ? out.left(dot) : out;
        QString ext  = (dot > slash) ? out.mid(dot) : QString();

        map<int, int> seen;
        for(size_t i = 0; i < levels.size(); ++i)
        {
            int k = levels[i];
            int rep = seen[k]++;
            QString suffix = (0 == rep) ? QString() : QString(QChar('a' + rep));
            string path = (stem + "-" + QString::number(k) + suffix + ext).toStdString();

            if(!_translator->batch_set_level(k, err))
                return SV_EXIT_DATA;

            int rc = _render_frame(path, _translator->batch_get_level(), err);
            if(SV_EXIT_OK != rc)
                return rc;
        }
        return SV_EXIT_OK;
    }

    return _render_frame(_opts.out, _translator->batch_get_level(), err);
}

bool BatchRunner::_parse_level_sequence(const char* text, vector<int>& levels, string& err)
{
    QStringList parts = QString(text).split(',');
    for(int i = 0; i < parts.size(); ++i)
    {
        bool ok = false;
        int k = parts[i].trimmed().toInt(&ok);
        if(!ok)
        {
            err = string("SV_DEBUG_LEVEL_SEQUENCE: '") + text + "' is not a comma-separated list of levels";
            return false;
        }
        levels.push_back(k);
    }
    if(levels.empty())
    {
        err = "SV_DEBUG_LEVEL_SEQUENCE is empty";
        return false;
    }
    return true;
}

namespace
{
    // Distinct RGB colours on a 2x2-subsampled image (4x fewer pixels), stops at limit+1.
    int count_colors(const QImage& img, int limit)
    {
        QSet<QRgb> colors;
        for(int y = 0; y < img.height(); y += 2)
        {
            for(int x = 0; x < img.width(); x += 2)
            {
                colors.insert(img.pixel(x, y) & 0xffffff);
                if(colors.size() > limit)
                    return colors.size();
            }
        }
        return colors.size();
    }

    QByteArray format_for(const QString& path)
    {
        QString suffix = QFileInfo(path).suffix().toLower();
        if(suffix == "jpg" || suffix == "jpeg")
            return QByteArray("JPEG");
        return QByteArray("PNG");
    }
}

int BatchRunner::_render_frame(const string& path, int level, string& err)
{
    QString grab;
    QImage img = _translator->renderToImage(_opts.width, _opts.height, &grab);

    if(img.isNull())
    {
        err = "render produced a null image";
        return SV_EXIT_RENDER;
    }

    // grabFrameBuffer() returns device pixels
    qreal dpr = _translator->devicePixelRatioF();
    int ew = (int) lround(_opts.width * dpr);
    int eh = (int) lround(_opts.height * dpr);
    if(img.width() != ew || img.height() != eh)
    {
        err = "image is " + to_string(img.width()) + "x" + to_string(img.height())
            + ", expected " + to_string(ew) + "x" + to_string(eh);
        return SV_EXIT_RENDER;
    }

    int ncolors = count_colors(img, 16);
    if(ncolors <= 16)
    {
        err = "uniform image (" + to_string(ncolors) + " distinct colours, need > 16)";
        return SV_EXIT_RENDER;
    }

    QString qpath = QString::fromStdString(path);
    QImageWriter writer(qpath, format_for(qpath));
    if(!writer.write(img))
    {
        err = "cannot write " + path + ": " + writer.errorString().toStdString();
        return SV_EXIT_RENDER;
    }

    _print_batch_line(level, grab, path);
    return SV_EXIT_OK;
}

void BatchRunner::_print_batch_line(int level, const QString& grab, const string& path)
{
    // min/max/mean of the drawn slice (UFS); the generic default gives the colour range and nan
    double mn, mx, mean;
    _translator->batch_slice_stats(mn, mx, mean);

    auto num = [](double v) { return QString::number(v, 'g', 9).toStdString(); };

    string line = "BATCH model=" + _mainwindow->model_name()
                + " var=" + _translator->get_varname()
                + " level=" + to_string(level)
                + " time=" + to_string(_opts.time < 0 ? 0 : _opts.time)
                + " min=" + num(mn)
                + " max=" + num(mx)
                + " mean=" + num(mean)
                + " range_min=" + num(_translator->get_minval())
                + " range_max=" + num(_translator->get_maxval())
                + " width=" + to_string(_opts.width)
                + " height=" + to_string(_opts.height)
                + " grab=" + grab.toStdString()
                + " out=" + path + "\n";

    // stdout holds only BATCH lines (std::cout is redirected to stderr in batch mode)
    fputs(line.c_str(), stdout);
    fflush(stdout);
}
