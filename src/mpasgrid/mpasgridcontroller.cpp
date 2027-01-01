#include "mpasgridreader.h"
#include "mpasgridcontroller.h"

MPASGridController::MPASGridController(ColorTable *ct, NVOptions* opt,
   		                       string static_flnm, string data_flnm,
                                       string partition_flnm)
{
    _partition_flnm = partition_flnm;
    colorTable = ct;
    nvoptions = opt;

    // cout << "\nIn functions: <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__
    //      << ", file: <" << __FILE__ << ">" << endl;

    _preFile = -1;
    _curFile = 0;
    _glbTime = 0;
    _curTime = 0;

    mpasgrid2dviewer = NULL;

    geometry = new MPASGridGeometry();
    geometry->set_name(static_flnm);

    // cout << "\tat <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
    // cout << "\tstatic_flnm: <" << static_flnm << ">" << endl;
    ncstatic = new MPASStaticReader(static_flnm.c_str());
    // cout << "\tat <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
    ncdata = new MPASGridReader(data_flnm.c_str());
    // cout << "\tat <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
    _ntimes = new int(1);
    _ntimes[0] = 1;

    // cout << "\tat <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
    _list2dvars = ncdata->getV2dNames();
    _list3dvars = ncdata->getV3dNames();

    // cout << "\tat <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
    geometry->set_nCells(ncstatic->get_nCells());
    geometry->set_nVertices(ncstatic->get_nVertices());
    geometry->set_maxEdges(ncstatic->get_maxEdges());
    geometry->set_vertexDegree(ncstatic->get_vertexDegree());

    geometry->set_mx(360);
    geometry->set_my(180);
    geometry->set_mz(1);

    geometry->set_nx(360);
    geometry->set_ny(180);
    geometry->set_nz(1);
    geometry->set_nt(1);

    geometry->set_lonVertex(ncstatic->get_lonVertex());
    geometry->set_latVertex(ncstatic->get_latVertex());
    geometry->set_verticesOnCell(ncstatic->get_verticesOnCell());
    geometry->set_nEdgesOnCell(ncstatic->get_nEdgesOnCell());

    geometry->setup();

    _varname = string("pic");
    // cout << "Leave <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
}

MPASGridController::~MPASGridController()
{
    delete geometry;
    delete ncstatic;
    delete ncdata;

    delete[] _rankvalues;

    if(NULL != _ntimes)
        free(_ntimes);

    if(NULL != mpasgrid2dviewer)
        delete mpasgrid2dviewer;
} 

void MPASGridController::setup()
{
    _tvalue = 0;

    // cout << "\nEnter <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
    // cout << "\tMPASGridController nCells      : " << geometry->get_nCells() << endl;
    // cout << "\tMPASGridController nVertices   : " << geometry->get_nVertices() << endl;
    // cout << "\tMPASGridController vertexDegree: " << geometry->get_vertexDegree() << endl;

    mpasgrid2dviewer = new MPASGrid2dViewer(colorTable, nvoptions);

    mpasgrid2dviewer->set_geometry(geometry);
    mpasgrid2dviewer->set_mpaspartition(ncdata);
    _load_partition();
    _select_variable(_varname);

    // cout << "Leave <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
}

void MPASGridController::draw()
{
    // cout << "Enter <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
    mpasgrid2dviewer->draw();
    // cout << "Leave <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
}

bool MPASGridController::is2d(string vn)
{
    bool is2d = false;
    for(int n =0; n < _list2dvars.size(); ++n)
    {
	if(vn == _list2dvars[n])
	{
            is2d = true;
	    break;
	}
    }
    return is2d;
}

bool MPASGridController::is3d(string vn)
{
    bool is3d = false;
    for(int n =0; n < _list3dvars.size(); ++n)
    {
        if(vn == _list3dvars[n])
        {
            is3d = true;
            break;
        }
    }
    return is3d;
}

// Read which partition (MPI rank) owns each cell. Stops the program if it cannot be drawn.
void MPASGridController::_load_partition()
{
    MpasPartition part;
    int np = ncdata->get_n_partitions();
    bool has_values = (0 < ncdata->getRankVarNames().size());

    vector<int> owner;
    if(_partition_flnm.empty() || has_values)
    {
        int* iv = ncdata->get_iv("partition_assignment");
        owner.assign(iv, iv + ncdata->get_total_cells());
        delete[] iv;
    }

    bool ok;
    if(_partition_flnm.empty())
        ok = part.assign(owner, np);
    else
        ok = part.load(_partition_flnm);

    // Values belong to the partition of the run they came from
    if(ok && has_values && ((part.numPartitions() != np) || (part.cellPartitions() != owner)))
    {
        cerr << "WARNING: " << _partition_flnm << " is not the partition that the data file's values belong to;"
             << " using the one in the data file." << endl;
        ok = part.assign(owner, np);
    }

    if(! ok)
        exit(1);

    if(part.numCells() != geometry->get_nCells())
    {
        cerr << "ERROR: the partition has " << part.numCells() << " cells but the grid file has "
             << geometry->get_nCells() << endl;
        exit(1);
    }

    mpasgrid2dviewer->set_partition(part);
}

// Color by a per-partition variable, or by partition group for any other name.
void MPASGridController::_select_variable(string vn)
{
    vector<string> names = ncdata->getRankVarNames();
    bool is_value = (names.end() != find(names.begin(), names.end(), vn));

    _varname = is_value ? vn : string("pic");
    _tvalue = 0;
    _curFile = 0;
    _curTime = 0;
    _glbTime = 0;
    geometry->set_nt(1);

    float* values = is_value ? ncdata->get_fv(vn.c_str()) : NULL;
    mpasgrid2dviewer->setup_values(_varname, values);

    delete[] _rankvalues;
    _rankvalues = values;

    _minval = mpasgrid2dviewer->get_minval();
    _maxval = mpasgrid2dviewer->get_maxval();
}

void MPASGridController::set1dvarname(string vn)
{
    _select_variable(vn);
}

void MPASGridController::set2dvarname(string vn)
{
    _select_variable(vn);
}

void MPASGridController::set3dvarname(string vn)
{
    _select_variable(vn);
}

void MPASGridController::set_colorTable(ColorTable *ct)
{
    mpasgrid2dviewer->reset_texture1d(ct);
}

int MPASGridController::get_ndv(int n)
{
    int ndv = 0;
    if(n == 2)
        ndv = get_ndvNames(n).size();
    else if(n == 3)
        ndv = ncdata->getNumV3ds();
    return ndv;
}

vector<string> MPASGridController::get_ndvNames(int n)
{
    vector<string> varnames;
    if(n == 2)
    {
        // "pic" (color by partition group), then the values to color by
        varnames = ncdata->getV2dNames();
        vector<string> names = ncdata->getRankVarNames();
        varnames.insert(varnames.end(), names.begin(), names.end());
    }
    else if(n == 3)
        varnames = ncdata->getV3dNames();
    return varnames;
}

string* MPASGridController::get_timestring()
{
    string tsv = string("Unknown");
    string* ts = new string[1];
    ts[0] = tsv;
    return ts;
}

void MPASGridController::set_fileNtime(int nf, int nt)
{
  //cout << "\nIn functions: <" << __PRETTY_FUNCTION__ << ">, line: " << __LINE__ << ", file: <" << __FILE__ << ">" << endl;
  //cout << "\tcurFile: " << nf << ", curTime: " << nt << ", varname: <" << _varname << ">" << endl;

    _curFile = nf;

    if(_preFile != _curFile)
    {
        ncdata->select_file(nf);
        _title = string("MPASGrid");
    }

    _preFile = _curFile;
}

void MPASGridController::_set_glbTime()
{
    int n;

    _glbTime = _curTime;
    for(n = 0; n < _curFile; ++n)
        _glbTime += _ntimes[n];
}

void MPASGridController::set_locator(Locator* l)
{
     locator = l;

     mpasgrid2dviewer->set_locator(l);
}

void MPASGridController::set_tl(int n)
{
      _tvalue = n;
     mpasgrid2dviewer->set_tvalue(n);
}

