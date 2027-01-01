#ifndef MPASGridCONTROLLER_H
#define MPASGridCONTROLLER_H

#include <QtOpenGL>

#include "colorTable.h"
#include "coastline.h"
#include "mpasstaticreader.h"
#include "mpasgridreader.h"
#include "mpasgridgeometry.h"
#include "mpasgrid2dviewer.h"
#include "locator.h"

using namespace std;

class MPASGridController
{
    public:
        MPASGridController(ColorTable *ct, NVOptions* opt,
		           string static_flnm, string data_flnm, string partition_flnm);
       ~MPASGridController();

        int get_nCells() { return geometry->get_nCells(); };
        int get_nVertices() { return geometry->get_nVertices(); };

        int get_nz() { return 1; };
        int get_nt() { return 1; };
        int get_tl() { return _tvalue; };

        void set_colorTable(ColorTable *ct);
        void set_locator(Locator* l);

        void set1dvarname(string vn);
        void set2dvarname(string vn);
        void set3dvarname(string vn);

        void draw();

        void set_tl(int n);

        string get_varname() { return _varname; };
        string get_title() { return _title; };
        string* get_timestring();

        MPASGridGeometry* get_geometry() { return geometry; };

        int get_curTime() { return _curTime; };
        int get_ndv(int n);
        int get_nfiles() { return 1; };
        int* get_ntimes() { return _ntimes; };

        vector<string> get_ndvNames(int n);
        void set_fileNtime(int nf, int nt);
        void setup();

        double get_minval() { return _minval; };
        double get_maxval() { return _maxval; };

        // One value per partition, or NULL when coloring by partition group
        const float* get_rankvalues() { return _rankvalues; };
        int get_n_partitions() { return ncdata->get_n_partitions(); };

	bool is2d(string vn);
	bool is3d(string vn);

    protected:
        MPASStaticReader* ncstatic;
        MPASGridReader* ncdata;
        Locator* locator;
        ColorTable* colorTable;
        NVOptions* nvoptions;
        MPASGridGeometry* geometry;

        MPASGrid2dViewer *mpasgrid2dviewer;

        int _max_frame;

        vector<string> _list2dvars;
        vector<string> _list3dvars;

        string _varname;
        string _timestr;
        string _title;

        int _preFile;
        int _curFile;
        int _glbTime;
        int _curTime;
        int _tvalue;

        int* _grdsize;
        int* _varsize;
        int* _ntimes;

        string _partition_flnm;
        float* _rankvalues = NULL;
        double _minval = 0.0;
        double _maxval = 0.0;

        void _load_partition();
        void _select_variable(string vn);

        void _set_glbTime();
};
#endif

