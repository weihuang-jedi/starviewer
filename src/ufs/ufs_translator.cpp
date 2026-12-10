//$Id

#include <QtOpenGL>

#include "ufs_translator.h"
#include "colorTable.h"

#include <algorithm>
#include <stdexcept>

template<typename T>
string number2string(T n)
{
    string value;

    stringstream stream;
    stream << n;
    if(stream.fail())
    {
        cout << "\nfile: " << __FILE__ << ", line: " << __LINE__ << endl;
        cout << "\tFailed convert " << n << " to string." << endl;
        exit (-1);
    }

    value = stream.str();
    return value;
}

//Constructor
UFSTranslator::UFSTranslator(ColorTable* ct, NVOptions* opt,
                             YAMLHandler *yamlHandler, QWidget* parent)
             : BaseTranslator(ct, opt, parent)
{
    // cout << "\nEnter Funciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    // Checked before anything is allocated: a throw here leaves nothing behind
    // (~BaseTranslator only deletes earth/coastline/windvector, all still nullptr).
    ufs_controller = nullptr;
    wvct = nullptr;
    geometry = nullptr;

    vector<string> datafiles = yamlHandler->get_datafiles();
    if(datafiles.empty())
        throw std::runtime_error("input.data in " + yamlHandler->get_flnm() + " lists no data file");
    _filename = datafiles[0];
    // cout << "\t_filename: " << _filename << endl;

    nvoptions->set_xsec(-1);
    nvoptions->set_ysec(-1);
    nvoptions->set_zsec(0);
    nvoptions->set_tsec(0);

    string earthflnm = yamlHandler->get_earth_bmp();
    // cout << "\tearthflnm: " << earthflnm << endl;
    earth = new Earth(earthflnm);

    string clflnm = yamlHandler->get_coastline_file();
    // cout << "\tclflnm: " << clflnm << endl;
    coastline = new CoastLine(clflnm);

    string cmpath = yamlHandler->get_windvector_cmpath();
    string cmname = yamlHandler->get_windvector_cmname();
    // cout << "\tcmpath: " << cmpath << endl;
    // cout << "\tcmname: " << cmname << endl;
    wvct = new ColorTable(cmpath, cmname);

    // cout << "\tFunciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    ufs_controller = new UFSController(colorTable, wvct, nvoptions, earth, coastline, _filename.c_str());

    _timestr = new string[2];

    // cout << "Leave Funciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}

UFSTranslator::~UFSTranslator()
{
    if(NULL != ufs_controller)
        delete ufs_controller;
    if(NULL != wvct)
        delete wvct;
    if(NULL != _timestr)
        delete[] _timestr;
    // ufs_controller = NULL;
}

void UFSTranslator::setup()
{
    int n;

    // cout << "\nEnter Funciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    // cout << "\tFunciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    ufs_controller->setup();

    _jpgNotSaved = true;
    _startSave = false;

    makeCurrent();

    // cout << "\tFunciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    geometry = ufs_controller->get_geometry();

    // F9: pressfc if present, otherwise keep the controller's default variable.
    vector<string> v2dnames = ufs_controller->get_ndvNames(2);
    if(v2dnames.end() != std::find(v2dnames.begin(), v2dnames.end(), string("pressfc")))
    {
        _varname = string("pressfc");
        ufs_controller->set2dvarname(_varname);
    }
    else
        _varname = ufs_controller->get_varname();

    _minval = ufs_controller->get_minval();
    _maxval = ufs_controller->get_maxval();

    _title   = ufs_controller->get_title();
    _timestr[0] = ufs_controller->get_timestring();
    _maxFile = ufs_controller->get_nfiles();

  //_nTimes  = ufs_controller->get_ntimes();
    _maxTime = 1;
  //for(n = 0; n < _maxFile; ++n)
  //    _maxTime += _nTimes[n];

    if(_maxTime > 12)
        _maxTime = 12;

    // cout << "Leave Funciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}

/*******************************************************************/
/*************************  OpenGL Events  *************************/
/*******************************************************************/
//Show the image
void UFSTranslator::show()
{
    // cout << "\nEnter Funciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
  //glShadeModel(GL_SMOOTH);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if(nvoptions->get_tsec() != _glbTime)
    {
        _glbTime = nvoptions->get_tsec();

        _set_current_time();

        ufs_controller->set_fileNtime(_curFile, _curTime);
    }

  //cout << "\t" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    ufs_controller->draw();

    _varname = ufs_controller->get_varname();

  //cout << "\t_varname : " << _varname << endl;
  //cout << "\t" << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    setLabelColor();

    make_timeNpositionString();
    writeHeader();

    writeVarInfo();

    writeFrameInfo();

    if(locator->on())
        writeLocatorMsg();
    // cout << "Leave Funciton: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
}

void UFSTranslator::createVarInfo()
{
    _varinfo = QString(_varname.c_str()) + "\n"
             + QString(_timeinfo.c_str()) + "\n"
             + "Dim nx="+QString::number(geometry->get_nlon())
             + ", nlat=" + QString::number(geometry->get_nlat())
             + ", nlev=" + QString::number(geometry->get_nlev())
             + "\nVar min=" + QString::number(ufs_controller->get_minval())
             + ", max=" + QString::number(ufs_controller->get_maxval());
}

void UFSTranslator::writeVarInfo()
{
    createVarInfo();
    emit info(_varinfo);
}

void UFSTranslator::writeFrameInfo()
{
    if(nvoptions->get_cb(NV_ANIMATIONON))
    {
        _frameinfo = "Frame No. "+QString::number(_glbTime);
        emit frame(_frameinfo);
    }
}

void UFSTranslator::make_timeNpositionString()
{
    int framenumb = 0;

    framenumb = ufs_controller->get_curTime();
    if((0 <= framenumb) && (NULL != _timestr))
    {
      //cout << "\nfile: " << __FILE__ << ", line: " << __LINE__ << endl;
      //cout << "\tframenumb = " << framenumb << endl;
      //cout << "\t_timestr[" << framenumb << "] = <" << _timestr[framenumb] << ">" << endl;
      //_timeinfo = "          " + _timestr[framenumb];
        _timeinfo = _timestr[framenumb];
    }
    else
    {
        string tstr = number2string<int>(_glbTime);
        _timeinfo = "Time: ";
        _timeinfo += tstr;
    }

    _position = "Position: ";
    string xstr = number2string<int>(nvoptions->get_xsec());
    string ystr = number2string<int>(nvoptions->get_ysec());
    string zstr = number2string<int>(nvoptions->get_zsec());

    if(-1 < nvoptions->get_xsec())
        _position += "Longitude: " + xstr;
    if(-1 < nvoptions->get_ysec())
        _position += ", Latitude: " + ystr;
    if(0 < nvoptions->get_zsec())
        _position += ", Level: " + zstr;
}

#if 0
void UFSTranslator::SaveJpg(int n)
{
    bool withAlpha = true;
  //Copy from OpenGL
    QImage *image = new QImage(grabFrameBuffer(withAlpha));

    char flnm[128];

    if(image)
    {
        sprintf(flnm, "img%4.4d.jpg", n);
        image->save(flnm);
        delete image;
    }
}
#endif

//Select a variable
void UFSTranslator::select0dVar(const QString& str)
{
   cout << "0d var: <" << str.toStdString() << "> is selected." << endl;
}

void UFSTranslator::select1dVar(const QString& str)
{
   cout << "0d var: <" << str.toStdString() << "> is selected." << endl;
}

void UFSTranslator::select2dVar(const QString& str)
{
    // cout << "\nfile: " << __FILE__ << ", line: " << __LINE__ << endl;
    // cout << "1d var: <" << str.toStdString() << "> is selected." << endl;
 
    _varname = str.toStdString();

    ufs_controller->set1dvarname(_varname);

    sliderNspinX->set_max(geometry->get_nlon());
    sliderNspinX->setValue(0);
    sliderNspinY->set_max(geometry->get_nlat());
    sliderNspinY->set_min(0);
    sliderNspinY->setValue(0);
    sliderNspinZ->set_max(1);
    sliderNspinZ->setValue(0);
    sliderNspinT->set_max(geometry->get_nt());
    sliderNspinT->setValue(0);

    _minval = ufs_controller->get_minval();
    _maxval = ufs_controller->get_maxval();
    _title  = ufs_controller->get_title();

    _jpgNotSaved = true;
    _startSave = false;

    updateGL();
}

void UFSTranslator::select3dVar(const QString& str)
{
  //cout << "\nfile: " << __FILE__ << ", line: " << __LINE__ << endl;
  //cout << "2d var: <" << str.toStdString() << "> is selected." << endl;
 
    _varname = str.toStdString();

    ufs_controller->set3dvarname(_varname);

    sliderNspinX->set_max(geometry->get_nlon());
    sliderNspinX->setValue(0);
    sliderNspinY->set_max(geometry->get_nlat());
    sliderNspinY->set_min(0);
    sliderNspinZ->set_max(geometry->get_nlev());
    sliderNspinZ->setValue(0);
  //sliderNspinT->set_max(_ntim);
    sliderNspinT->set_max(1);
    sliderNspinT->setValue(0);

    _minval = ufs_controller->get_minval();
    _maxval = ufs_controller->get_maxval();
    _title  = ufs_controller->get_title();
 
    _jpgNotSaved = true;
    _startSave = false;

    updateGL();
}

void UFSTranslator::selectColorMap(const QString& str)
{
  //cout << "\nfile: <" << __FILE__ << ">, function: <" << __PRETTY_FUNCTION__
  //     << ">, line: " << __LINE__ << endl;
  //cout << "ColorMap: <" << str.toStdString() << "> is selected." << endl;

    colorTable->set_colorMap(str.toStdString());
    ufs_controller->set_colorTable(colorTable);

    updateGL();
}

int UFSTranslator::get_ndv(int n)
{
    return ufs_controller->get_ndv(n);
}

string* UFSTranslator::get_ndvNames(int n)
{
    vector<string> vecnames = ufs_controller->get_ndvNames(n);
    int numbvars = get_ndv(n);
    string* varnames = new string[numbvars];
  //cout << "n = " << n << endl;
  //cout << "numbvars = " << numbvars << endl;
  //cout << "vecnames.size() = " << vecnames.size() << endl;
    for (int i=0; i<numbvars; ++i) {
      //cout << "vecnames[" << i << "] = " << vecnames[i] << endl;
	varnames[i] = vecnames[i];
      //cout << "varnames[" << i << "] = " << varnames[i] << endl;
    }
    return varnames;
}

void UFSTranslator::update_frame()
{
    ++_glbTime;
    if(_glbTime >= _maxTime)
       _glbTime = 0;

    _set_current_time();
    ufs_controller->set_fileNtime(_curFile, _curTime);
    _timestr[0] = ufs_controller->get_timestring();

    if(nvoptions->get_cb(NV_ANIMATIONON))
    {
      //cout << "\nEnter Function: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;

      //cout << "\tAnimate time: " << _glbTime
      //     << ", _startSave = " << _startSave
      //     << ", _jpgNotSaved = " << _jpgNotSaved <<endl;

        if(_startSave)
        {
            if(_jpgNotSaved && nvoptions->get_cb(NV_SAVEJPG))
            {
               //cout << "\tFunction: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
               //cout << "\tBefore save jpeg for time: " << _glbTime << endl;

                 SaveJpg(_glbTime);

               //cout << "\tAfter ave jpeg for time: " << _glbTime << endl;
             }

             if((_glbTime + 1) == _maxTime)
             {
                 _startSave = false;
                 if(_jpgNotSaved)
                    _jpgNotSaved = false;
             }
         }

        if(nvoptions->get_cb(NV_SAVEJPG) && (0 == _glbTime))
            _startSave = true;

      //cout << "\tFunction: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
      //cout << "\t_curTime = " << _curTime << ", _glbTime = " << _glbTime << ", _maxTime = " << _maxTime << endl;
 
        nvoptions->set_tsec(_curTime);

      //cout << "Leave Function: " << __PRETTY_FUNCTION__ << ", file: " << __FILE__ << ", line: " << __LINE__ << endl;
    }

    updateGL();
}

void UFSTranslator::nextFrame()
{
    ++_glbTime;
    if(_glbTime >= _maxTime)
       _glbTime = 0;

    _set_current_time();
    ufs_controller->set_fileNtime(_curFile, _curTime);
    _timestr[0] = ufs_controller->get_timestring();

    updateGL();
}

void UFSTranslator::backFrame()
{
    --_glbTime;
    if(_glbTime < 0)
       _glbTime += _maxTime;

    _set_current_time();
    ufs_controller->set_fileNtime(_curFile, _curTime);
    _timestr[0] = ufs_controller->get_timestring();

    updateGL();
}


void UFSTranslator::set_light(Light* l)
{
    light = l;
  //ufs_controller->set_light(l);
}

void UFSTranslator::set_locator(Locator* l)
{
    locator = l;

    locator->set_dim(dim);
    locator->set_fovy(fovy);
    locator->set_zfar(zFar);
    locator->set_znear(zNear);

    ufs_controller->set_locator(l);
}

void UFSTranslator::writeLocatorMsg()
{
     _locatorinfo = "Location lon="+QString::number(locator->x())
               + ", lat=" + QString::number(locator->y());

    emit locator_msg(_locatorinfo);
}

#if 0
void UFSTranslator::initializeGL()
{
    initializeOpenGLFunctions(); // Sets up core 3.3 function hooks
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    // 1. Compile and link the shader source code files
    m_shaderProgram.addShaderFromSourceFile(QOpenGLShader::Vertex, ":/shaders/vertex_shader.glsl");
    m_shaderProgram.addShaderFromSourceFile(QOpenGLShader::Fragment, ":/shaders/fragment_shader.glsl");
    m_shaderProgram.link();

    // 2. Prepare mock spatial data: Triangle matching [X, Y, Z, R, G, B] formatting
    float triangleData[] = {
        -0.5f, -0.5f, 0.0f,  1.0f, 0.0f, 0.0f, // Left point (Red)
         0.5f, -0.5f, 0.0f,  0.0f, 1.0f, 0.0f, // Right point (Green)
         0.0f,  0.5f, 0.0f,  0.0f, 0.0f, 1.0f  // Top point (Blue)
    };

    // 3. Bind VAO (stores structural description states)
    m_vao.create();
    m_vao.bind();

    // 4. Send geometry layout straight up to GPU memory
    m_vbo.create();
    m_vbo.bind();
    m_vbo.allocate(triangleData, sizeof(triangleData));

    // 5. Describe how memory is aligned within the buffer block
    // Attribute 0 -> Position (3 floats)
    m_shaderProgram.enableAttributeArray(0);
    m_shaderProgram.setAttributeBuffer(0, GL_FLOAT, 0, 3, 6 * sizeof(float));

    // Attribute 1 -> Color (3 floats, starting offset after 3 positional floats)
    m_shaderProgram.enableAttributeArray(1);
    m_shaderProgram.setAttributeBuffer(1, GL_FLOAT, 3 * sizeof(float), 3, 6 * sizeof(float));

    m_vao.release(); // Unbind safely
    m_vbo.release();
}

void UFSTranslator::resizeGL(int w, int h)
{
    glViewport(0, 0, w, h);

    // Replaces legacy gluPerspective or glOrtho calculations
    m_projectionMatrix.setToIdentity();
    m_projectionMatrix.perspective(45.0f, static_cast<float>(w) / h, 0.1f, 100.0f);
}
#endif

/*******************************************************************/
/*************************  Batch API  *****************************/
/*******************************************************************/
int UFSTranslator::batch_num_levels()
{
    return geometry->get_nlev();   // 1 for 2-D variables
}

int UFSTranslator::batch_get_level()
{
    return ufs_controller->drawn_level();
}

bool UFSTranslator::batch_set_level(int fileLevel, string& err)
{
    int nlev = geometry->get_nlev();
    if((0 > fileLevel) || (nlev <= fileLevel))
    {
        err = "level " + to_string(fileLevel) + " out of range: '" + _varname + "' has "
            + to_string(nlev) + " level(s) (0.." + to_string(nlev - 1) + ")";
        return false;
    }

    // F11: file level L is drawn at zsec = nlev-1-L. Through setValueZ so that
    // NV_STATUS_CHANGED is set and the display-list cache is rebuilt (R12/R13).
    setValueZ(nlev - 1 - fileLevel);
    return true;
}

bool UFSTranslator::batch_slice_stats(double& mn, double& mx, double& mean)
{
    return ufs_controller->slice_stats(mn, mx, mean);
}
