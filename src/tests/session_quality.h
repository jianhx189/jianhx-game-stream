#pragma once
// Run from the isolated MiniStream UI test process with QSettings redirected.
// The real StreamSegue cleanup callbacks run without opening a network session.
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QFile>
#include <QKeyEvent>
#include <QGuiApplication>
#include <memory>
#include "streaming/session.h"
#include "gui/streammenu.h"

struct SessionQualityTest {
    static int run(QQuickWindow* main) {
        const int init = SDL_InitSubSystem(SDL_INIT_VIDEO);
        if (init != 0) return 91;
        auto* handle = SDL_CreateWindow("MiniStream QA", 0, 0, 320, 240, SDL_WINDOW_HIDDEN);
        if (!handle) return 92;
        NvComputer device{};
        NvApp app;
        app.id = 42;
        Session first(&device, app);
        first.m_Window = handle;
        first.m_StreamConfig.width = 1920;
        first.m_StreamConfig.height = 1080;
        first.m_StreamConfig.fps = 60;
        first.m_StreamConfig.bitrate = 25000;
        first.m_StreamMenuOpen = true;
        if (first.requestQuality(1920,1080,60,25000) || first.requestQuality(0,0,0,-1)) return 93;
        first.enableDiagnostic();
        if (first.requestQuality(2560,1440,120,57000)) return 94;
        first.m_Diagnostic = false;
        auto* menu = StreamMenu::get();
        first.m_Window = nullptr;
        first.m_StreamMenuOpen = false;
        menu->attachSession(&first);
        for (int key : {int(Qt::Key_Escape),int(Qt::Key_F12)}) {
            emit first.menuRequested();
            QCoreApplication::processEvents();
            QWindow* panel = QGuiApplication::focusWindow();
            if (!panel || panel->objectName()!="streamControlPanel" || !menu->menuOpen()) return 104;
            QKeyEvent down(QEvent::KeyPress,key,Qt::NoModifier), up(QEvent::KeyRelease,key,Qt::NoModifier);
            QCoreApplication::sendEvent(panel,&down);
            QCoreApplication::sendEvent(panel,&up);
            if (menu->menuOpen() || first.m_StreamMenuOpen) return 105;
        }
        emit first.menuRequested();
        QCoreApplication::processEvents();
        auto* panel = QGuiApplication::focusWindow();
        if (!panel || !menu->menuOpen()) return 106;
        QVariant sample(QVariantMap{{"device","QA"},{"width",1920},{"height",1080},{"fpsTarget",60},{"kbps",25000}});
        QMetaObject::invokeMethod(panel,"openPanel",Q_ARG(QVariant,sample));
        panel->setProperty("draftWidth",2560);
        panel->setProperty("draftHeight",1440);
        panel->setProperty("draftFps",120);
        panel->setProperty("draftKbps",57000);
        auto* apply = panel->findChild<QObject*>("applyStreamQuality");
        first.m_Window = handle;
        if (!apply || !apply->property("enabled").toBool() || !QMetaObject::invokeMethod(apply,"click") ||
            menu->menuOpen() || !first.qualityPending() ||
            !first.m_PreserveHostApp || first.requestQuality(1920,1080,30,15000)) return 95;
        first.m_Window = nullptr;
        first.m_StreamMenuOpen = false;
        SDL_DestroyWindow(handle);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);

        auto engine = qmlEngine(main);
        QQmlContext scope(engine->rootContext());
        scope.setContextProperty("window", main);
        QFile source(":/gui/StreamSegue.qml");
        if (!source.open(QIODevice::ReadOnly)) return 96;
        QByteArray code = source.readAll();
        code.replace("Item {\n    property Session session",
          "Item {\n    property var streamSegueErrorDialog: ({ text: '' })\n"
          "    property var toolBar: ({ visible: true })\n"
          "    property var stackView: ({ depth: 2, get: function(i) {return null} })\n"
          "    property bool started: false\n    property Session session");
        code.replace("streamLoader.active = true","started = true");
        QQmlComponent component(engine);
        component.setData(code, QUrl("qrc:/gui/QualityTest.qml"));
        if (!component.isReady()) { qWarning()<<component.errorString();return 97; }
        std::unique_ptr<QObject> page(component.create(&scope));
        if (!page || !page->setProperty("session", QVariant::fromValue(&first))) return 98;
        QVariant result(0);
        if (!QMetaObject::invokeMethod(page.get(),"sessionFinished",Q_ARG(QVariant,result)) ||
            !page->property("waitingForCleanup").toBool()) return 99;
        if (!QMetaObject::invokeMethod(page.get(),"sessionReadyForDeletion") ||
            !page->property("started").toBool() || first.qualityPending() || first.takeQualitySession()) return 100;
        auto* next = page->property("session").value<Session*>();
        if (!next || next==&first || next->m_Computer != &device || next->m_App.id != 42 ||
            next->m_ResumeQuality.width != 2560 || next->m_ResumeQuality.height != 1440 ||
            next->m_ResumeQuality.fps != 120 || next->m_ResumeQuality.kbps != 57000) return 101;
        auto* prefs = first.m_Preferences;
        const int originalFps = prefs->fps;
        next->m_StreamConfig.width = 2560;
        next->m_StreamConfig.height = 1440;
        next->m_StreamConfig.fps = 120;
        next->m_StreamConfig.bitrate = 57000;
        next->observeDiagnosticVideo(QJsonObject{{"fps",0}});
        next->commitQuality();
        if (next->m_QualitySaved || originalFps != prefs->fps) return 102;
        next->observeDiagnosticVideo(QJsonObject{{"fps",119.5}});
        next->commitQuality();
        if (!next->m_QualitySaved || prefs->width!=2560 || prefs->height!=1440 ||
            prefs->fps!=120 || prefs->bitrateKbps!=57000) return 103;
        StreamMenu::get()->detachSession();
        main->setProperty("activeStream",QVariant::fromValue((QObject*)nullptr));
        return 0;
    }
};
