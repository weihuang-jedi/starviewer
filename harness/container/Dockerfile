# StarViewer dev image (Docker/Podman/CI): every package in starviewer.sif (see Dockerfile.sif) plus harness
# tools (Xvfb, mesa-utils, imagemagick, xdotool, valgrind, clang-tidy). Mirrors harness/container/starviewer.def.
#   docker build -t starviewer:dev -f harness/container/Dockerfile .
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8 QT_X11_NO_MITSHM=1

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential gfortran cmake git pkg-config ca-certificates \
        qtbase5-dev qt5-qmake qtchooser libqt5opengl5-dev libqt5svg5-dev \
        libgl1-mesa-dev libglu1-mesa-dev freeglut3-dev libgl1-mesa-dri mesa-utils \
        libx11-dev libxext-dev libxrender-dev libxft-dev libxinerama-dev libxcb-xinerama0 libgl1-mesa-glx \
        libnetcdf-dev libnetcdf-c++4-dev netcdf-bin libhdf5-dev zlib1g-dev \
        libgdal-dev gdal-bin python3-gdal libyaml-cpp-dev libcurl4-openssl-dev \
        xvfb xauth x11-apps x11-utils xdotool imagemagick \
        gdb vim valgrind clang-tidy cppcheck \
    && rm -rf /var/lib/apt/lists/*

# Source is bind-mounted at run time (docker run -v $PWD:/work/starviewer)
WORKDIR /work/starviewer
ENV STARVIEWERHOME=/work/starviewer
