QT += core network serialport testlib
CONFIG += c++17 testcase console debug
CONFIG -= debug_and_release app_bundle
TEMPLATE = app
ROOT = $$clean_path($$PWD/..)
INCLUDEPATH += $$ROOT $$ROOT/src/protocol $$ROOT/src/communication
SOURCES += $$files($$ROOT/src/protocol/*.cpp)
HEADERS += $$files($$ROOT/src/protocol/*.h) $$ROOT/src/data/DeviceData.h
DESTDIR = $$OUT_PWD/bin
OBJECTS_DIR = $$OUT_PWD/obj
MOC_DIR = $$OUT_PWD/generated
UI_DIR = $$OUT_PWD/generated
win32-msvc {
    QMAKE_CXXFLAGS += /utf-8
    QMAKE_LFLAGS_DEBUG += /INCREMENTAL:NO
}

contains(QT, widgets) {
    INCLUDEPATH += $$ROOT/src/app $$ROOT/src/widgets
    SOURCES += $$ROOT/src/app/mainwindow.cpp $$ROOT/src/app/StatusDisplay.cpp $$ROOT/src/app/ProtocolSettings.cpp
    SOURCES += $$files($$ROOT/src/widgets/*.cpp) $$files($$ROOT/src/communication/*.cpp)
    HEADERS += $$files($$ROOT/src/app/*.h) $$files($$ROOT/src/widgets/*.h) $$files($$ROOT/src/communication/*.h)
    RESOURCES += $$ROOT/resources/qt_phased_array_antenna.qrc
    FORMS += $$files($$ROOT/forms/*.ui)
} else {
    QT -= gui
    SOURCES += $$ROOT/src/communication/CommManager.cpp $$ROOT/src/communication/iCommunication.cpp
    HEADERS += $$ROOT/src/communication/CommManager.h $$ROOT/src/communication/icommunication.h
    SOURCES += $$ROOT/src/communication/SerialPort.cpp $$ROOT/src/communication/Tcp.cpp $$ROOT/src/communication/Udp.cpp
    HEADERS += $$ROOT/src/communication/SerialPort.h $$ROOT/src/communication/Tcp.h $$ROOT/src/communication/Udp.h
}
