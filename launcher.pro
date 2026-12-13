QT += core gui widgets network concurrent
CONFIG += c++17 release
CONFIG -= debug debug_and_release
TEMPLATE = app
PRE_TARGETDEPS += $$PWD/launcher.pro
TARGET = JingLiangLauncher
DESTDIR = ../build/bin
OBJECTS_DIR = ../build/obj
MOC_DIR = ../build/moc
RCC_DIR = ../build/rcc
UI_DIR = ../build/ui
contains(CONFIG, single_exe) {
    DESTDIR = $$PWD/../build-single/bin
    OBJECTS_DIR = $$PWD/../build-single/obj
    MOC_DIR = $$PWD/../build-single/moc
    RCC_DIR = $$PWD/../build-single/rcc
    UI_DIR = $$PWD/../build-single/ui
    CONFIG += static optimize_size
    # Match Qt's 4096-byte MIME section alignment so the PE has ordinary padding.
    QMAKE_LFLAGS += -static -static-libgcc -static-libstdc++ -Wl,--file-alignment,4096
    QTPLUGIN.platforms = qwindows qoffscreen
    QTPLUGIN.styles = -
    QTPLUGIN.imageformats = qico
}
DEFINES += WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0601
QMAKE_CXXFLAGS += -Wall -Wextra -finput-charset=UTF-8 -fexec-charset=UTF-8
LIBS += -lpsapi -liphlpapi -lws2_32 -ladvapi32 -lshell32 -luser32
RC_ICONS = icon.ico
win32-g++: QMAKE_RC += --codepage=65001
VERSION = 53.0.0.0
QMAKE_TARGET_COMPANY = 精良
QMAKE_TARGET_PRODUCT = 精良启动器
QMAKE_TARGET_DESCRIPTION = 精良启动器
SOURCES += $$files(*.cpp)
RESOURCES += resources.qrc
HEADERS += $$files(*.h)
