HEADERS += \
    $$PWD/SecondaryScreen.h \
    $$PWD/SecondaryScreenRenderer.h

SOURCES += \
    $$PWD/SecondaryScreen.cpp \
    $$PWD/SecondaryScreenRenderer.cpp

# On Qt 6, the secondary screen renderer uses QRhi, which is part of the private API
greaterThan(QT_MAJOR_VERSION, 5): QT += gui-private
