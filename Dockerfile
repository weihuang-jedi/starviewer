# StarViewer: self-contained image (builds from src/, ships binary + colormaps + map data).
#
#   docker build -t starviewer .
#   docker run --rm starviewer -help
#   docker run --rm -v "$PWD:/work" starviewer demo            # synthetic data -> /work/starviewer-demo/
#   docker run --rm -v "$PWD:/work" starviewer -yaml /work/my.yaml -batch -o /work/out.png
#
# Batch mode runs under a private Xvfb automatically when no DISPLAY is set. With a DISPLAY
# (e.g. WSLg: -e DISPLAY -v /tmp/.X11-unix:/tmp/.X11-unix) the normal GUI opens.
# See doc/docker.md. For the development/harness images see harness/container/.

ARG UBUNTU=22.04

############################ build stage ############################
FROM ubuntu:${UBUNTU} AS build
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential gfortran cmake pkg-config ca-certificates \
        qtbase5-dev libqt5opengl5-dev \
        libgl1-mesa-dev libglu1-mesa-dev freeglut3-dev \
        libx11-dev libxrender-dev \
        libnetcdf-dev libnetcdf-c++4-dev libgdal-dev libyaml-cpp-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY src/ src/
ARG BUILD_TYPE=Release
ARG JOBS=4
# Same flags as harness/scripts/sv-container.sh build_inside.
RUN libdir=/usr/lib/$(gcc -print-multiarch) \
 && cmake -S src -B build -DCMAKE_BUILD_TYPE=${BUILD_TYPE} \
        -DNetCDF_INCLUDE_DIRS=/usr/include \
        "-DNetCDF_LIBRARIES=$libdir/libnetcdf.so;$libdir/libnetcdf_c++4.so" \
        "-DCMAKE_EXE_LINKER_FLAGS=-Wl,-rpath,$libdir -lOpenGL -lGL -lGLU -lX11 -lXrender -Wl,--copy-dt-needed-entries" \
 && cmake --build build -j${JOBS} \
 && install -D -m 755 build/main/starviewer /out/bin/starviewer

########################### runtime stage ###########################
FROM ubuntu:${UBUNTU}
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        libqt5core5a libqt5gui5 libqt5widgets5 libqt5opengl5 libqt5svg5 \
        libgl1 libglx-mesa0 libgl1-mesa-dri libglu1-mesa freeglut3 libgomp1 \
        libx11-6 libxrender1 libxext6 \
        libnetcdf19 libnetcdf-c++4-1 libgdal30 libyaml-cpp0.7 \
        xvfb xauth fonts-dejavu-core tini \
        python3-netcdf4 python3-numpy \
    && rm -rf /var/lib/apt/lists/*

ENV STARVIEWERHOME=/opt/starviewer \
    PATH=/opt/starviewer/bin:$PATH \
    QT_X11_NO_MITSHM=1 \
    LIBGL_ALWAYS_SOFTWARE=1 \
    LC_ALL=C.UTF-8

COPY --from=build /out/bin/starviewer /opt/starviewer/bin/starviewer
COPY colormaps/ /opt/starviewer/colormaps/
COPY data/      /opt/starviewer/data/
COPY yamlfiles/ /opt/starviewer/yamlfiles/
COPY harness/scripts/make_test_data.py /opt/starviewer/tools/make_test_data.py
COPY docker/entrypoint.sh /usr/local/bin/sv-entrypoint

# Fail the build on Git LFS pointer files (clone without git-lfs) or missing shared libraries.
RUN if grep -rlI --include='*.shp' --include='*.bmp' '^version https://git-lfs' /opt/starviewer/data | head -1 | grep -q .; then \
        echo "ERROR: data/ contains Git LFS pointers; run 'git lfs pull' before docker build" >&2; exit 1; fi \
 && ! ldd /opt/starviewer/bin/starviewer | grep 'not found' \
 && chmod 755 /usr/local/bin/sv-entrypoint

# Relative paths in YAML files (data/earth.bmp, colormaps/...) resolve against the working dir.
WORKDIR /opt/starviewer
# tini as PID 1 forwards SIGINT/SIGTERM (Ctrl+C, docker stop) to starviewer.
ENTRYPOINT ["tini", "--", "sv-entrypoint"]
CMD ["-help"]
