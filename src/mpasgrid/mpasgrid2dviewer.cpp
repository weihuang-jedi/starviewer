#include <QtOpenGL>

#include <mpasgrid2dviewer.h>
#include <mpasgridpartition.h>

#define	MINIDIST	1.0e-6

#define	GL_PI		3.1415926535897932
#define	ARC2DEG		(180.0/GL_PI)
#define DEG2ARC		(GL_PI/180.0)

#define LOWBOUND	45.0
#define HIGHBOUND	315.0

#define NEAR_NORTH_POLE	(90.0 - MINIDIST)
#define NEAR_SOUTH_POLE	(MINIDIST - 90.0)

#define	BLANKRANGE	9
#define FAR_NORTH	(90 - BLANKRANGE)
#define FAR_SOUTH	(BLANKRANGE - 90)

MPASGrid2dViewer::MPASGrid2dViewer(ColorTable *ct, NVOptions* opt)
{
    // cout << "Enter" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    colorTable = ct;
    nvoptions = opt;

    coastline = new CoastLine();

    texture1d = new Texture1d();
    texture1d->set_colors(ct->get_clen(), ct->get_cmap());
    texture1d->set_name(ct->get_name());

    locator = NULL;

    lister = new Lister();
    lister->setup(361, 181, 121);

    evaluator = new Evaluator();

    _var = NULL;
    _zlist = NULL;

    nvoptions->set_xsec(360);
    nvoptions->set_xsec2(360);
    nvoptions->set_ysec(180);
    nvoptions->set_ysec2(180);
    nvoptions->set_zsec(0);
    // cout << "Leave" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}

MPASGrid2dViewer::~MPASGrid2dViewer()
{
    if(NULL != locator)
        locator->turnOff();
    delete lister;
    delete coastline;
    delete texture1d;
    delete evaluator;
}

void MPASGrid2dViewer::set_geometry(MPASGridGeometry *gm)
{
    // cout << "Enter" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    geometry = gm;

    _initialize();
    // cout << "Leave" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}

void MPASGrid2dViewer::setup(string vn, int *var)
{
    size_t gridsize;
    // cout << "Enter" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    // cout << "\tvarname: " << vn << endl;

    reset();

    _varname  = vn;
    _var = var;
    // cout << "Leave" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}

void MPASGrid2dViewer::setup_values(string vn, const float* values)
{
    reset();

    _varname = vn;
    _rankvalues = values;
    _minval = _maxval = 0.0;

    if(NULL != values)
    {
        int np = _part.numPartitions();
        _minval = *min_element(values, values + np);
        _maxval = *max_element(values, values + np);
    }
}

// Color of partition n. Values use the same color table entries as the color bar,
// which leaves out the first two.
void MPASGrid2dViewer::_set_partition_color(int n)
{
    if(NULL == _rankvalues)
    {
        glColor3fv(_part.colorPtr(n));
        return;
    }

    int nc = colorTable->get_clen() - 2;
    double f = (_maxval > _minval) ? (_rankvalues[n] - _minval) / (_maxval - _minval) : 0.5;
    int i = max(0, min(nc - 1, (int) (f * nc)));
    glColor3fv(colorTable->get_cmap() + 3 * (i + 2));
}

void MPASGrid2dViewer::reset()
{
    lister->reinitialize(361, 181, 1);
}

void MPASGrid2dViewer::_initialize()
{
    lister->reinitialize(361, 181, 1);
}

void MPASGrid2dViewer::draw()
{
    // cout << "\nEnter" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    if(nvoptions->get_cb(NV_RESET))
    {
        _subsetVertices.clear();
        nvoptions->set_cb(NV_RESET, false);
        reset();
    }

    zcl = lister->get_zid(nvoptions->get_zsec());

    if(nvoptions->get_cb(NV_MPASGRID_SUBSET))
    {
        if(zcl)
            glCallList(zcl);
        else
        {
            if(nvoptions->get_cb(NV_SUBSET))
            {
                if(nvoptions->get_cb(NV_FLATON))
                    _flatSubset();
                else
                    _sphereSubset();
            }
        }

        return;
    }

    // cout << "\t_varname: <" << _varname << ">, zcl = " << zcl << ", xcl = " << xcl << endl;
    // cout << "\tnvoptions->get_cb(NV_FLATON) = " << nvoptions->get_cb(NV_FLATON) << endl;

    if(nvoptions->get_cb(NV_FLATON))
    {
        if(zcl)
            glCallList(zcl);
        else
        {
            // cout << "\t_varname: <" << _varname << ">, zcl = " << zcl << ", xcl = " << xcl << endl;
            // cout << "\tnvoptions->get_cb(NV_SUBSET) = " << nvoptions->get_cb(NV_SUBSET) << endl;
            if(nvoptions->get_cb(NV_SUBSET))
                _flatSubset();
            else
                _flatDisplay();
        }
    }
    else
    {
        if(zcl)
            glCallList(zcl);
        else
        {
            if(nvoptions->get_cb(NV_SUBSET))
                _sphereSubset();
            else
                _sphereDisplay();
        }
    }
    // cout << "Leave" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}

pnt3d MPASGrid2dViewer::nvop(pnt3d p, double height)
{
    pnt3d np;

    np.x = p.x / height;
    np.y = p.y / height;
    np.z = p.z / height;

    return np;
}

#if 1
void MPASGrid2dViewer::_sphereDisplay()
{
    zcl = 0;
    int c, v, i, k, n;

    // int n_partitions = mpaspartition->get_n_partitions();
    // int n_total_cells = mpaspartition->get_total_cells();
    // int max_cells_per_partition = mpaspartition->get_max_cells_per_partition();

    int nCells          = geometry->get_nCells();
    int nVertices       = geometry->get_nVertices();
    int maxEdges        = geometry->get_maxEdges();
    int vertexDegree    = geometry->get_vertexDegree();
    int* nEdgesOnCell   = geometry->get_nEdgesOnCell();
    int* verticesOnCell = geometry->get_verticesOnCell();

    double fact;
    float radius = 1.001;

    pnt3d pnt;
    pnt3d norm;

    // int* current_var_ptr;

    k = nvoptions->get_zsec();

    cout << "\nEnter " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    cout << "\t_varname: <" << _varname << ">" << endl;
    cout << "\tnvoptions->get_zsec() = " << nvoptions->get_zsec() << endl;
    cout << "\tnvoptions->get_tsec() = " << nvoptions->get_tsec() << ", vertexDegree = " << vertexDegree << endl;
    cout << "\tnCells = " << nCells << ", nVertices = " << nVertices << endl;
    // cout << "\tnic[0] = " << nic[0] << ", partition_assignment[0] = " << partition_assignment[0] << endl;
    cout << "\tnEdgesOnCell[0] = " << nEdgesOnCell[0] << ", verticesOnCell[0] = " << verticesOnCell[0] << endl;
    cout << "\tmaxEdges = " << maxEdges << endl;

    // current_var_ptr = _var;

    zcl = lister->get_zid(k);

    if(0 < zcl)
        return;

    locator->set_height(radius);

    zcl = glGenLists(1);
    glNewList(zcl, GL_COMPILE_AND_EXECUTE);

    cout << "\t" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    cout << "\tzcl = " << zcl << endl;

    glPushMatrix();

    const MpasPartition& part = _part;
    int n_partitions = part.numPartitions();
    int n_total_cells = part.numCells();
    int max_cells_per_partition = part.maxCellsPerPartition();
    const int* nic = part.nicPtr();
    const int* current_var_ptr = part.cellsPtr();

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);

    for (n = 0; n < n_partitions; ++n) {
        _set_partition_color(n);

        for (k = 0; k < nic[n]; ++k) {
            c = current_var_ptr[k + n * max_cells_per_partition];

            glBegin(GL_POLYGON);

            v = verticesOnCell[c * maxEdges];
            pnt = geometry->polar2xyz(v, radius);
            norm = nvop(pnt, radius);
            glNormal3d(norm.x, norm.y, norm.z);

            for (i = 0; i < nEdgesOnCell[c]; ++i) {
                v = verticesOnCell[i + c * maxEdges];
                pnt = geometry->polar2xyz(v, radius);
                glVertex3d(pnt.x, pnt.y, pnt.z);
            }
            glEnd();
        }
    }

    glDisable(GL_POLYGON_OFFSET_FILL);

    coastline->drawOnSphere(radius+0.01);
    // _draw_triangle(radius + 0.01);

    // --- Pass 2: Hierarchical Borders (slightly lifted above 'radius') ---
    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_CURRENT_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_1D);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_LINE_SMOOTH);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    double border_radius = radius * 1.001; // Lifts lines slightly off sphere surface to prevent z-fighting

    // 1. Thin subtle borders between q sub-groups (dark charcoal, semi-transparent)
    glLineWidth(2.0f);
    glColor4f(0.15f, 0.15f, 0.15f, 0.55f);
    glBegin(GL_LINES);
    for (const auto& edge : part.subEdges()) {
        if (edge.v1 < 0 || edge.v1 >= nVertices || edge.v2 < 0 || edge.v2 >= nVertices) continue;
        auto p1 = geometry->polar2xyz(edge.v1, border_radius);
        auto p2 = geometry->polar2xyz(edge.v2, border_radius);
        glVertex3d(p1.x, p1.y, p1.z);
        glVertex3d(p2.x, p2.y, p2.z);
    }
    glEnd();

    // 2. Thick bold borders between p parent groups (solid black or white)
    glLineWidth(5.0f);
    glColor4f(0.0f, 0.0f, 0.0f, 1.0f);
    glBegin(GL_LINES);
    for (const auto& edge : part.parentEdges()) {
        if (edge.v1 < 0 || edge.v1 >= nVertices || edge.v2 < 0 || edge.v2 >= nVertices) continue;
        auto p1 = geometry->polar2xyz(edge.v1, border_radius);
        auto p2 = geometry->polar2xyz(edge.v2, border_radius);
        glVertex3d(p1.x, p1.y, p1.z);
        glVertex3d(p2.x, p2.y, p2.z);
    }
    glEnd();

    // 3. White CPU core (MPI rank) number in the middle of each region
    if(nvoptions->get_cb(NV_CORENUMBERSON))
        _draw_partition_numbers(part, radius + 0.012);

    glPopAttrib();

    glPopMatrix();

    glEndList();

    // k was reused as a loop counter above, so ask for the level again
    lister->set_zid(nvoptions->get_zsec(), zcl);
    cout << "Leave " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}
#else
void MPASGrid2dViewer::_sphereDisplay()
{
    zcl = 0;
    int c, v, i, k, n;

    int n_partitions = mpaspartition->get_n_partitions();
    int n_total_cells = mpaspartition->get_total_cells();
    int max_cells_per_partition = mpaspartition->get_max_cells_per_partition();

    int nCells          = geometry->get_nCells();
    int nVertices       = geometry->get_nVertices();
    int maxEdges        = geometry->get_maxEdges();
    int vertexDegree    = geometry->get_vertexDegree();
    int* nEdgesOnCell   = geometry->get_nEdgesOnCell();
    int* verticesOnCell = geometry->get_verticesOnCell();

    double fact;
    float radius = 1.001;

    pnt3d pnt;
    pnt3d norm;

    int* current_var_ptr;

    k = nvoptions->get_zsec();

    cout << "\nEnter " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    cout << "\t_varname: <" << _varname << ">" << endl;
    cout << "\tnvoptions->get_zsec() = " << nvoptions->get_zsec() << endl;
    cout << "\tnvoptions->get_tsec() = " << nvoptions->get_tsec() << ", vertexDegree = " << vertexDegree << endl;
    cout << "\tnCells = " << nCells << ", nVertices = " << nVertices << endl;
    cout << "\tnic[0] = " << nic[0] << ", partition_assignment[0] = " << partition_assignment[0] << endl;
    cout << "\tnEdgesOnCell[0] = " << nEdgesOnCell[0] << ", verticesOnCell[0] = " << verticesOnCell[0] << endl;
    cout << "\tmaxEdges = " << maxEdges << endl;

    current_var_ptr = _var;

    zcl = lister->get_zid(k);

    if(0 < zcl)
        return;

    locator->set_height(radius);

    zcl = glGenLists(1);
    glNewList(zcl, GL_COMPILE_AND_EXECUTE);

    cout << "\t" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    cout << "\tzcl = " << zcl << endl;

    glPushMatrix();

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW); // MPAS verticesOnCell are counter-clockwise

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1, 1);

    glColor3d(1.0, 1.0, 1.0);

    glNormal3d(0.0, 0.0, 1.0);

    glEnable(GL_TEXTURE_1D);
    glBindTexture(GL_TEXTURE_1D, texture1d->get_textureID());

    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    glDisable(GL_TEXTURE_1D);
    glDisable(GL_TEXTURE_2D);

    cout << "\t" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    // Prevent z-fighting with any underlying base sphere at the same radius
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);

    for(n = 0; n < n_partitions; ++n)
    {
        int p_idx = n / q_count;
        int q_idx = n % q_count;

        float h = fmodf(p_idx * golden_ratio_conjugate, 1.0f);
        float s = (q_count == 4) ? sub_s[q_idx] : (0.50f + 0.45f * q_idx / (q_count - 1));
        float val = (q_count == 4) ? sub_v[q_idx] : (0.98f - 0.50f * q_idx / (q_count - 1));

        hsv2rgb(h, s, val, r, g, b);
        glColor3f(r, g, b);

        for(k = 0; k < nic[n]; k++)
        {
            // Remove '- 1' if current_var_ptr is already 0-based!
            c = current_var_ptr[k + n * max_cells_per_partition];

            v = verticesOnCell[c * maxEdges];
            pnt = latlon2xyz(latVertex[v], lonVertex[v]);
            norm = nvop(pnt, radius);
            glNormal3d(norm.x, norm.y, norm.z);

            glBegin(GL_POLYGON);
            for(i = 0; i < nEdgesOnCell[c]; i++)
            {
                v = verticesOnCell[i + c * maxEdges];
                pnt = latlon2xyz(latVertex[v], lonVertex[v]);
                glVertex3d(pnt.x, pnt.y, pnt.z);
            }
            glEnd();
        }
    }

    glDisable(GL_POLYGON_OFFSET_FILL);

    coastline->drawOnSphere(radius+0.01);

    glDisable(GL_TEXTURE_1D);

    // _draw_triangle(radius + 0.01);

    glPopMatrix();

    glEndList();

    lister->set_zid(k, zcl);
    cout << "Leave " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}
#endif

// Flat longitude-latitude map: x is longitude/180 in (-1, 1], y is latitude/180.
void MPASGrid2dViewer::_flatDisplay()
{
    int maxEdges        = geometry->get_maxEdges();
    int* nEdgesOnCell   = geometry->get_nEdgesOnCell();
    int* verticesOnCell = geometry->get_verticesOnCell();
    float height = 1.01;

    cout << "\nEnter " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;

    zcl = lister->get_zid(nvoptions->get_zsec());
    if(0 < zcl)
        return;

    const MpasPartition& part = _part;

    locator->set_height(height);

    zcl = glGenLists(1);
    glNewList(zcl, GL_COMPILE_AND_EXECUTE);

    glPushMatrix();

    // Everything lies in one plane, so draw in order instead of testing depth
    glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_CURRENT_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_1D);
    glDisable(GL_TEXTURE_2D);

    glNormal3d(0.0, 0.0, 1.0);

    vector<pnt2d> p(maxEdges + 1);

    glBegin(GL_TRIANGLES);
    for(int n = 0; n < part.numPartitions(); ++n)
    {
        _set_partition_color(n);

        for(int k = 0; k < part.cellCount(n); ++k)
        {
            int c = part.cellIndex(n, k);
            int ne = nEdgesOnCell[c];

            // Corners with continuous x, even across the date line. p[ne] is the
            // first corner again, reached by going around the cell.
            double xmin = 1.0e30, xmax = -1.0e30;
            pnt2d mid = {0.0, 0.0};
            for(int i = 0; i <= ne; ++i)
            {
                p[i] = geometry->latlon2xy(verticesOnCell[(i % ne) + c * maxEdges]);
                if(i > 0)
                {
                    while(p[i].x - p[i-1].x >  1.0) p[i].x -= 2.0;
                    while(p[i].x - p[i-1].x < -1.0) p[i].x += 2.0;
                }
                xmin = min(xmin, (double) p[i].x);
                xmax = max(xmax, (double) p[i].x);
                if(i < ne)
                {
                    mid.x += p[i].x / ne;
                    mid.y += p[i].y / ne;
                }
            }

            // Going around a cell that holds a pole changes the longitude by 360
            bool polar = fabs(p[ne].x - p[0].x) > 1.0;
            double ypole = (mid.y > 0.0) ? 0.5 : -0.5;

            // Draw again on the other side of the map if the cell crosses its edge
            for(int s = -1; s <= 1; ++s)
            {
                double dx = 2.0 * s;
                if(xmin + dx >= 1.0 || xmax + dx <= -1.0)
                    continue;

                for(int i = 0; i < ne; ++i)
                {
                    double x0 = max(-1.0, min(1.0, p[i].x + dx));
                    double x1 = max(-1.0, min(1.0, p[i+1].x + dx));

                    glVertex3d(x0, p[i].y, height);
                    glVertex3d(x1, p[i+1].y, height);
                    if(polar)
                    {
                        // Fill from the cell's edge up to the top (or bottom) of the map
                        glVertex3d(x1, ypole, height);

                        glVertex3d(x0, p[i].y, height);
                        glVertex3d(x1, ypole, height);
                        glVertex3d(x0, ypole, height);
                    }
                    else
                        glVertex3d(max(-1.0, min(1.0, mid.x + dx)), mid.y, height);
                }
            }
        }
    }
    glEnd();

    coastline->drawOnPlane(height);

    if(nvoptions->get_cb(NV_CORENUMBERSON))
    {
        glEnable(GL_LINE_SMOOTH);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        _draw_flat_partition_numbers(part, height);
    }

    glPopAttrib();

    glPopMatrix();

    glEndList();

    lister->set_zid(nvoptions->get_zsec(), zcl);
    cout << "Leave " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}

void MPASGrid2dViewer::reset_texture1d(ColorTable *ct)
{
    colorTable = ct;

    texture1d->reset();
    texture1d->set_colors(ct->get_clen(), ct->get_cmap());
    texture1d->set_name(ct->get_name());

    // The stored drawing holds the old colors
    if(NULL != _rankvalues)
        reset();
}

pnt3d MPASGrid2dViewer::latlon2xyz(double lat, double lon)
{
   pnt3d pnt;
   double delt = cos(lat);

   pnt.x = delt * sin(lon);
   pnt.y =        sin(lat);
   pnt.z = delt * cos(lon);

   return pnt;
}

pnt3d MPASGrid2dViewer::latlon2flat(double lat, double lon)
{
   pnt3d pnt;

   pnt.x = lon/180.0 - 1.0;
   pnt.y = lat/180.0;
   pnt.z = 1.001;

   return pnt;
}

void MPASGrid2dViewer::_draw_cross(double radius)
{
    int m, n;
    double x, y, z;
    double lon = (double) locator->x();
    double lat = (double) locator->y();
    double delt = radius * cos(lat * ARC);
    
    glLineWidth(2.0);
    glColor4d(1.0, 0.0, 1.0, 0.95);

  //m = 2 + (int) fabs(0.1*lat - 1.0);
    m = 2;

    glBegin(GL_LINE_STRIP);
        for(n = -m; n <= m; ++n)
        {
            x =   delt * sin((lon + n) * ARC);
            y = radius * sin(lat * ARC);
            z =   delt * cos((lon + n) * ARC);
            glVertex3f(x, y, z);
        }
    glEnd();

    m = 2;

    glBegin(GL_LINE_STRIP);
        for(n = -m; n <= m; ++n)
        {
            delt = radius * cos((lat + n) * ARC);
            x =   delt * sin(lon * ARC);
            y = radius * sin((lat + n) * ARC);
            z =   delt * cos(lon * ARC);
            glVertex3f(x, y, z);
        }
    glEnd();
}

void MPASGrid2dViewer::_draw_triangle(double radius)
{
    int c, i, v;
    int nVertices      = geometry->get_nVertices();
    int vertexDegree   = geometry->get_vertexDegree();
    int* verticesOnCell = geometry->get_verticesOnCell();

    pnt3d pnt;

    glPushMatrix();

  //Draw lines 
    glColor3f(0.0, 1.0, 1.0);

    for(v = 0; v < nVertices; ++v)
    {
        glBegin ( GL_LINE_STRIP );
        for(i = 0; i < vertexDegree; i++)
        {
            c = verticesOnCell[i+v*vertexDegree];
            pnt = geometry->polar2xyz(c, radius);
            glVertex3d(pnt.x, pnt.y, pnt.z);
        }

        c = verticesOnCell[v*vertexDegree];
        pnt = geometry->polar2xyz(c, radius);
        glVertex3d(pnt.x, pnt.y, pnt.z);

        glEnd();
    }

    glPopMatrix();
}

// Digits as line strokes: each is one polyline of x,y pairs in a box 2 wide and 4 high.
static const char* const digit_strokes[10] = {
    "10010314232110",     "0314100020",     "0314230020", "042412211001",
    "21011410",           "24040212211000", "24020110211201",
    "042410",             "120314231201102112", "00222314031223"
};

// Write a number in white with a thin dark edge, so it stays readable on pale
// regions. place(a, b, pass) puts one point, a to the right of and b above the
// middle of the number, in digit-box steps.
template <typename Place>
static void draw_number(int number, Place place)
{
    string label = to_string(number);
    double x0 = -0.5 * (3.0 * label.size() - 1.0);

    for(int pass = 0; pass < 2; ++pass)
    {
        glLineWidth(pass ? 1.8f : 4.5f);
        if(pass)
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        else
            glColor4f(0.0f, 0.0f, 0.0f, 0.8f);

        for(size_t j = 0; j < label.size(); ++j)
        {
            glBegin(GL_LINE_STRIP);
            for(const char* s = digit_strokes[label[j] - '0']; *s; s += 2)
                place(x0 + 3.0*j + (s[0] - '0'), (s[1] - '0') - 2.0, pass);
            glEnd();
        }
    }
}

// Find the middle of a partition's region, as a point on the unit sphere.
bool MPASGrid2dViewer::_partition_middle(const MpasPartition& part, int n, pnt3d& mid)
{
    int maxEdges        = geometry->get_maxEdges();
    int* nEdgesOnCell   = geometry->get_nEdgesOnCell();
    int* verticesOnCell = geometry->get_verticesOnCell();
    double cellsize = sqrt(4.0 * GL_PI / part.numCells());

    // The average of its cells' corners, put back on the sphere
    mid.x = mid.y = mid.z = 0.0;
    for(int k = 0; k < part.cellCount(n); ++k)
    {
        int c = part.cellIndex(n, k);
        for(int i = 0; i < nEdgesOnCell[c]; ++i)
        {
            pnt3d p = geometry->polar2xyz(verticesOnCell[i + c * maxEdges], 1.0);
            mid.x += p.x;
            mid.y += p.y;
            mid.z += p.z;
        }
    }
    double len = sqrt(mid.x*mid.x + mid.y*mid.y + mid.z*mid.z);
    if(len < 1.0e-12)
        return false;
    mid = nvop(mid, len);

    // The average can fall outside a strongly curved region; then use its nearest cell.
    double best = 1.0e30;
    pnt3d nearest = mid;
    for(int k = 0; k < part.cellCount(n); ++k)
    {
        pnt3d p = geometry->polar2xyz(verticesOnCell[part.cellIndex(n, k) * maxEdges], 1.0);
        double d = (p.x-mid.x)*(p.x-mid.x) + (p.y-mid.y)*(p.y-mid.y) + (p.z-mid.z)*(p.z-mid.z);
        if(d < best)
        {
            best = d;
            nearest = p;
        }
    }
    if(sqrt(best) > 1.5 * cellsize)
        mid = nearest;

    return true;
}

// Write each partition's number (0-based, the MPI rank) in the middle of its region.
// The digits lie on the sphere with north up, so they turn with the globe, and the
// depth test hides those on the far side.
void MPASGrid2dViewer::_draw_partition_numbers(const MpasPartition& part, double radius)
{
    // Digit height follows the average region size; u is one step of the digit box.
    // Larger digits than for 40 regions would cut into the sphere.
    double u = 0.40 * sqrt(4.0 * GL_PI / max(40, part.numPartitions())) / 6.0;

    // Test against the globe's depth, but don't let the dark edge block the white
    glDepthMask(GL_FALSE);

    for(int n = 0; n < part.numPartitions(); ++n)
    {
        pnt3d mid;
        if(!_partition_middle(part, n, mid))
            continue;

        // East and north directions at that point (y is the polar axis)
        pnt3d east = {1.0, 0.0, 0.0};
        double len = sqrt(mid.x*mid.x + mid.z*mid.z);
        if(len > 1.0e-6)
        {
            east.x =  mid.z / len;
            east.z = -mid.x / len;
        }
        pnt3d north;
        north.x = mid.y*east.z - mid.z*east.y;
        north.y = mid.z*east.x - mid.x*east.z;
        north.z = mid.x*east.y - mid.y*east.x;

        draw_number(n, [&](double a, double b, int pass)
        {
            pnt3d p;
            p.x = mid.x + u * (a*east.x + b*north.x);
            p.y = mid.y + u * (a*east.y + b*north.y);
            p.z = mid.z + u * (a*east.z + b*north.z);
            double s = (radius + 0.001 * pass) / sqrt(p.x*p.x + p.y*p.y + p.z*p.z);
            glVertex3d(p.x*s, p.y*s, p.z*s);
        });
    }

    glDepthMask(GL_TRUE);
}

// The same numbers on the flat map.
void MPASGrid2dViewer::_draw_flat_partition_numbers(const MpasPartition& part, double height)
{
    double u = 0.55 * sqrt(4.0 * GL_PI / part.numPartitions()) / 6.0 / GL_PI;

    for(int n = 0; n < part.numPartitions(); ++n)
    {
        pnt3d mid;
        if(!_partition_middle(part, n, mid))
            continue;

        // Keep the whole number inside the map
        double halfwidth = u * (1.5 * to_string(n).size() + 0.5);
        double x = atan2(mid.x, mid.z) / GL_PI;
        double y = asin(max(-1.0, min(1.0, mid.y))) / GL_PI;
        x = max(halfwidth - 1.0, min(1.0 - halfwidth, x));
        y = max(3.0*u - 0.5, min(0.5 - 3.0*u, y));

        draw_number(n, [&](double a, double b, int)
        {
            glVertex3d(x + u*a, y + u*b, height);
        });
    }
}

void MPASGrid2dViewer::_flatSubset()
{
    zcl = 0;
    int c, v, i, k, n;
    unsigned int m;

    int nVertices      = geometry->get_nVertices();
    int nCells         = geometry->get_nCells();
    int vertexDegree   = geometry->get_vertexDegree();
    int* verticesOnCell = geometry->get_verticesOnCell();

    double sv = 1.0;
    double fact;
    double height = 1.01;

    int* current_var_ptr;

    int nwest, neast, nsouth, nnorth;
    float west, east, south, north;
    float xc, yc;
    pnt2d pnt;

    k = nvoptions->get_zsec();

    current_var_ptr = _var;

    zcl = lister->get_zid(k);

    if(0 < zcl)
        return;

    zcl = glGenLists(1);
    glNewList(zcl, GL_COMPILE_AND_EXECUTE);

    locator->set_height(height);

    sv = 1.0 / (_workMaxVal - _workMinVal);

  //cout << "\n" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
  //cout << "\tnvoptions->get_cb(NV_SUBSET): <" << nvoptions->get_cb(NV_SUBSET) << ">" << endl;
  //cout << "\tnvoptions->get_minlon() = " << nvoptions->get_minlon() << endl;
  //cout << "\tnvoptions->get_maxlon() = " << nvoptions->get_maxlon() << endl;
  //cout << "\tnvoptions->get_minlat() = " << nvoptions->get_minlat() << endl;
  //cout << "\tnvoptions->get_maxlat() = " << nvoptions->get_maxlat() << endl;

    west = nvoptions->get_minlon()/180.0 - 1.0;
    east = nvoptions->get_maxlon()/180.0 - 1.0;
    south = nvoptions->get_minlat()/180.0 - 0.5;
    north = nvoptions->get_maxlat()/180.0 - 0.5;

    if(west > east)
    {
        xc = west;
        west = east;
        east = xc;
    }

    if(south > north)
    {
        yc = south;
        south = north;
        north = yc;
    }

    fact = nvoptions->get_maxlon() - nvoptions->get_minlon();
    if(80.0 < fact)
    {
        fact -= 80.0;
        fact /= 360.0;
        west += fact;
        east -= fact;
    }

    fact = nvoptions->get_maxlat() - nvoptions->get_minlat();
    if(50.0 < fact)
    {
        fact -= 50.0;
        fact /= 360.0;
        south += fact;
        north -= fact;
    }

    xc = 0.5*(west + east);
    yc = 0.5*(south + north);
 
    glTranslatef(-xc, -yc, 0.0);

    if(0 == _subsetVertices.size())
    {
        for(v = 0; v < nVertices; ++v)
        {
            neast = 0;
            nwest = 0;
            nsouth = 0;
            nnorth = 0;

            for(i = 0; i < vertexDegree; i++)
            {
                c = verticesOnCell[i+v*vertexDegree];
                pnt = geometry->latlon2xy(c);

                if(west > pnt.x)
                    ++nwest;
                if(east < pnt.x)
                    ++neast;
                if(south > pnt.y)
                    ++nsouth;
                if(north < pnt.y)
                    ++nnorth;
            }

            if(vertexDegree == nwest)
                continue;
            if(vertexDegree == neast)
                continue;
            if(vertexDegree == (nwest + neast))
                continue;
            if(vertexDegree == nsouth)
                continue;
            if(vertexDegree == nnorth)
                continue;

            _subsetVertices.push_back(v);
        }
    }

    glPushMatrix();

    glColor3f(1.0, 1.0, 1.0);

    glNormal3f(0.0, 0.0, 1.0);

    glEnable(GL_TEXTURE_1D);
    glBindTexture(GL_TEXTURE_1D, texture1d->get_textureID());

    glBegin(GL_TRIANGLES);
    for(m = 0; m < _subsetVertices.size(); ++m)
    {
        v = _subsetVertices[m];

        for(i = 0; i < vertexDegree; i++)
        {
            c = verticesOnCell[i+v*vertexDegree];
            fact = sv * (current_var_ptr[c] - _workMinVal);
            glTexCoord1d(fact);

            pnt = geometry->latlon2xy(c);
            glVertex3d(pnt.x, pnt.y, height);
        }
    }
    glEnd();

    glDisable(GL_TEXTURE_1D);

    coastline->drawOnPlane(height+0.001);

    glPopMatrix();

    glEndList();

    lister->set_zid(k, zcl);
}

void MPASGrid2dViewer::_sphereSubset()
{
    zcl = 0;
    int c, v, i, k, n;
    unsigned int m;

    int nCells         = geometry->get_nCells();
    int nVertices      = geometry->get_nVertices();
    int vertexDegree   = geometry->get_vertexDegree();
    int* verticesOnCell = geometry->get_verticesOnCell();

    double sv = 1.0;
    double fact;
    double height = 1.001;

    int* current_var_ptr;

    int nwest, neast, nsouth, nnorth;
    float west, east, south, north;
    float xc, yc;

    double* lon = geometry->get_lonVertex();
    double* lat = geometry->get_latVertex();

    pnt3d pnt;
    pnt3d norm;

    k = nvoptions->get_zsec();

    current_var_ptr = _var;

    zcl = lister->get_zid(k);

    if(0 < zcl)
        return;

    zcl = glGenLists(1);
  //glNewList(zcl, GL_COMPILE);
    glNewList(zcl, GL_COMPILE_AND_EXECUTE);

    locator->set_height(height);

    sv = 1.0 / (_workMaxVal - _workMinVal);

  //cout << "\n" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
  //cout << "\tnvoptions->get_cb(NV_SUBSET): <" << nvoptions->get_cb(NV_SUBSET) << ">" << endl;
  //cout << "\tnvoptions->get_minlon() = " << nvoptions->get_minlon() << endl;
  //cout << "\tnvoptions->get_maxlon() = " << nvoptions->get_maxlon() << endl;
  //cout << "\tnvoptions->get_minlat() = " << nvoptions->get_minlat() << endl;
  //cout << "\tnvoptions->get_maxlat() = " << nvoptions->get_maxlat() << endl;

    west = nvoptions->get_minlon() * ARC;
    east = nvoptions->get_maxlon() * ARC;
    south = nvoptions->get_minlat() * ARC;
    north = nvoptions->get_maxlat() * ARC;

    if(west > east)
    {
        xc = west;
        west = east;
        east = xc;
    }

    if(south > north)
    {
        yc = south;
        south = north;
        north = yc;
    }

    fact = nvoptions->get_maxlon() - nvoptions->get_minlon();
    if(80.0 < fact)
    {
        fact -= 80.0;
        fact *= ARC;
        west += 0.5 * fact;
        east -= 0.5 * fact;
    }

    fact = nvoptions->get_maxlat() - nvoptions->get_minlat();
    if(50.0 < fact)
    {
        fact -= 50.0;
        fact /= ARC;
        south += 0.5 * fact;
        north -= 0.5 * fact;
    }

    xc = 0.5*(west + east);
    yc = 0.5*(south + north);
 
    fact = height * cos(yc);

    pnt.x = fact * sin(xc);
    pnt.y = height * sin(yc);
    pnt.z = fact * cos(xc);

    glTranslatef(-pnt.x, -pnt.y, -pnt.z);

  //cout << "\n" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
  //cout << "\t_varname: <" << _varname << ">" << endl;
  //cout << "\tnVertices = " << nVertices << ", nvoptions->get_zsec() = " << nvoptions->get_zsec() << endl;

    if(0 == _subsetVertices.size())
    {
        for(v = 0; v < nVertices; ++v)
        {
            neast = 0;
            nwest = 0;
            nsouth = 0;
            nnorth = 0;

            for(i = 0; i < vertexDegree; i++)
            {
                c = verticesOnCell[i+v*vertexDegree];

                if(west > lon[c])
                    ++nwest;
                if(east < lon[c])
                    ++neast;
                if(south > lat[c])
                    ++nsouth;
                if(north < lat[c])
                    ++nnorth;
            }

            if(vertexDegree == nwest)
                continue;
            if(vertexDegree == neast)
                continue;
            if(vertexDegree == (nwest + neast))
                continue;
            if(vertexDegree == nsouth)
                continue;
            if(vertexDegree == nnorth)
                continue;

            _subsetVertices.push_back(v);
        }
    }

    glPushMatrix();

    glColor3f(1.0, 1.0, 1.0);

    glNormal3f(0.0, 0.0, 1.0);

    glEnable(GL_TEXTURE_1D);
    glBindTexture(GL_TEXTURE_1D, texture1d->get_textureID());

    glBegin(GL_TRIANGLES);
    for(m = 0; m < _subsetVertices.size(); ++m)
    {
        v = _subsetVertices[m];

        for(i = 0; i < vertexDegree; i++)
        {
            c = verticesOnCell[i+v*vertexDegree];
            fact = sv * (current_var_ptr[c] - _workMinVal);

            pnt = geometry->polar2xyz(c, height);

            norm = nvop(pnt, height);
            glNormal3d(norm.x, norm.y, norm.z);
            glTexCoord1d(fact);
            glVertex3d(pnt.x, pnt.y, pnt.z);
        }
    }
    glEnd();

    glDisable(GL_TEXTURE_1D);

    coastline->drawOnPlane(height+0.001);

    glPopMatrix();

    glEndList();

    lister->set_zid(k, zcl);
}

void MPASGrid2dViewer::draw_sphere_grids()
{
    int c, v, i, k, n;

    int nCells         = geometry->get_nCells();
    int nVertices      = geometry->get_nVertices();
    int vertexDegree   = geometry->get_vertexDegree();
    int* verticesOnCell = geometry->get_verticesOnCell();

    float radius;

    pnt3d pnt;
    pnt3d norm;

    k = nvoptions->get_zsec();

    radius = 1.01;

    locator->set_height(radius);

  //cout << "\n" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;

    glPushMatrix();

    glColor3d(1.0, 1.0, 0.0);

    glBegin(GL_POLYGON);
    for(v = 0; v < nVertices; ++v)
    {
        for(i = 0; i < vertexDegree; i++)
        {
            c = verticesOnCell[i+v*vertexDegree];
            pnt = geometry->polar2xyz(c, radius);

          //norm = nvop(pnt, height);
          //glNormal3d(norm.x, norm.y, norm.z);
            glVertex3d(pnt.x, pnt.y, pnt.z);
        }
    }
    glEnd();

#if 0
    coastline->draw(radius + 0.01);

    if(locator->on())
    {
      //cout << "\n" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
      //cout << "\tlocation = (" << locator->x() << ", " << locator->y() << ")" << endl;

        _draw_cross(height + 0.01);

        if((NULL != nvoptions) && nvoptions->get_cb(NV_GRIDON))
            _draw_triangle(radius + 0.01);
    }
#endif

    glPopMatrix();
}

void MPASGrid2dViewer::draw_plane_grids()
{
    int c, v, i, k, n, cp1, cp2;

    int nVertices      = geometry->get_nVertices();
    int nCells         = geometry->get_nCells();
    int vertexDegree   = geometry->get_vertexDegree();
    int* verticesOnCell = geometry->get_verticesOnCell();

    float x[5];
    float y[5];
    float dx;
    float height = 1.001;

    pnt2d pnt;
    pnt2d pnt0;
    pnt2d pnt1;
    pnt2d pnt2;

    k = nvoptions->get_zsec();

    locator->set_height(height);

    glPushMatrix();

    glColor3f(1.0, 1.0, 1.0);

    glNormal3f(0.0, 0.0, 1.0);

    for(v = 0; v < nVertices; ++v)
    {
        if(_innerPoints[v])
        {
            glBegin(GL_POLYGON);
            for(i = 0; i < vertexDegree; i++)
            {
                c = verticesOnCell[i+v*vertexDegree];
                pnt = geometry->latlon2xy(c);
                glVertex3d(pnt.x, pnt.y, height);
            }
            glEnd();
        }
    }

    for(v = 0; v < _nBoundaryPoints; ++v)
    {
        c = _boundaryPoints[3*v];
        cp1 = _boundaryPoints[3*v+1];
        cp2 = _boundaryPoints[3*v+2];

        pnt0 = geometry->latlon2xy(c);
        pnt1 = geometry->latlon2xy(cp1);
        pnt2 = geometry->latlon2xy(cp2);

        switch (_boundaryType[v])
        {
            case -2:
                 x[0] = pnt0.x - 2.0;
                 x[2] = pnt2.x;
                 x[4] = pnt1.x - 2.0;

                 y[0] = pnt0.y;
                 y[2] = pnt2.y;
                 y[4] = pnt1.y;

                 x[1] = -1.0;
                 x[3] = -1.0;

                 dx = x[1] - x[0];
                 y[1] = (1.0 - dx) * y[0] + dx * y[2];
                 dx = x[3] - x[4];
                 y[3] = (1.0 - dx) * y[4] + dx * y[2];

               //Handle triangle 1,2,3
                 glBegin(GL_POLYGON);
                 glVertex3d(x[1], y[1], height);
                 glVertex3d(x[2], y[2], height);
                 glVertex3d(x[3], y[3], height);
                 glEnd();

               //Handle triangle 0,1,3, 1, 3, 4
               //change their coords.
                 for(n = 0; n < 5; ++n)
                 {
                     x[n] += 2.0;
                 }

                 break;

            case -1:
                 x[0] = pnt0.x;
                 x[2] = pnt2.x - 2.0;
                 x[4] = pnt1.x;

                 y[0] = pnt0.y;
                 y[2] = pnt2.y;
                 y[4] = pnt1.y;

                 x[1] = -1.0;
                 x[3] = -1.0;

                 dx = x[0] - x[1];
                 y[1] = (1.0 - dx) * y[0] + dx * y[2];
                 dx = x[4] - x[3];
                 y[3] = (1.0 - dx) * y[4] + dx * y[2];

               //Handle triangle 1,2,3
                 glBegin(GL_POLYGON);
                 glVertex3d(x[1]+2.0, y[1], height);
                 glVertex3d(x[2]+2.0, y[2], height);
                 glVertex3d(x[3]+2.0, y[3], height);
                 glEnd();

                 break;

            case 1:
                 x[2] = pnt0.x;
                 x[0] = pnt1.x + 2.0;
                 x[4] = pnt2.x + 2.0;

                 y[2] = pnt0.y;
                 y[0] = pnt1.y;
                 y[4] = pnt2.y;

                 x[1] = 1.0;
                 x[3] = 1.0;

                 dx = x[0] - x[1];
                 y[1] = (1.0 - dx) * y[0] + dx * y[2];
                 dx = x[4] - x[3];
                 y[3] = (1.0 - dx) * y[4] + dx * y[2];

               //Handle triangle 1,2,3
                 glBegin(GL_POLYGON);
                 glVertex3d(x[1], y[1], height);
                 glVertex3d(x[2], y[2], height);
                 glVertex3d(x[3], y[3], height);
                 glEnd();

               //Handle triangle 0,1,3, 1, 3, 4
               //change their coords.
                 for(n = 0; n < 5; ++n)
                 {
                     x[n] -= 2.0;
                 }

                 break;

            case 2:
                 x[0] = pnt0.x;
                 x[4] = pnt1.x;
                 x[2] = pnt2.x + 2.0;

                 y[0] = pnt0.y;
                 y[4] = pnt1.y;
                 y[2] = pnt2.y;

                 x[1] = 1.0;
                 x[3] = 1.0;

                 dx = x[1] - x[0];
                 y[1] = (1.0 - dx) * y[0] + dx * y[2];
                 dx = x[3] - x[4];
                 y[3] = (1.0 - dx) * y[4] + dx * y[2];

               //Handle triangle 1,2,3
                 glBegin(GL_POLYGON);
                 glVertex3d(x[1]-2.0, y[1], height);
                 glVertex3d(x[2]-2.0, y[2], height);
                 glVertex3d(x[3]-2.0, y[3], height);
                 glEnd();

                 break;

            default:
                 cout << "\n" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
                 cout << "\tUnknown _boundaryType[" << v << " = " << _boundaryType[v] << endl;
                 break;
        }

      //Polygon 0, 1, 3, 4
        glBegin(GL_POLYGON);
        glVertex3d(x[0], y[0], height);
        glVertex3d(x[1], y[1], height);
        glVertex3d(x[3], y[3], height);
        glVertex3d(x[4], y[4], height);
        glEnd();
    }

    coastline->drawOnPlane(height+0.001);

    glPopMatrix();
}

