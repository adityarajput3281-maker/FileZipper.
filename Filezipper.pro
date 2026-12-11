QT += core gui widgets

CONFIG += c++11

TEMPLATE = app
TARGET = Filezipper

SOURCES += \
    main.cpp \
    mainwindow.cpp

HEADERS += \
    mainwindow.h \
    huffman.h

FORMS += \
    mainwindow.ui