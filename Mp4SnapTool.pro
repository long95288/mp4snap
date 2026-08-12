# Mp4SnapTool.pro
QT += core gui widgets concurrent

CONFIG += c++17

TARGET = Mp4SnapTool
TEMPLATE = app

SOURCES += main.cpp video_grid.c
HEADERS += video_grid.h

# FFmpeg
LIBS += -lavcodec -lavformat -lavutil -lswscale -lm
