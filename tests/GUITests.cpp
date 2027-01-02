#include <QApplication>
#include <QtTest>
#include <QObject>
#include <QWidget>
#include "../inc/SlideDeck.h"
#include "../inc/SlideDeckViewModel.h"
#include "../inc/Arrangement.h"
#include "../inc/ArrangementViewModel.h"
#include "../inc/Slide.h"
#include <QLineEdit>
#include <QListWidget>
#include <QTemporaryDir>
#include "../inc/Show.h"
#include "../inc/ShowViewModel.h"
#include "../inc/ShowSerializer.h"
#include "../inc/Library.h"
#include "../inc/LyricsEditorViewModel.h"
#include "../inc/LyricsSyntaxHighlighter.h"
#include "../inc/LayoutEditorViewModel.h"
#include <QTextDocument>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>
#include "../inc/DisplayEngine.h"
#include "../inc/SettingsManager.h"
#include "../inc/ProPresenterImporter.h"
#include "../inc/ScreenModel.h"
#include "../inc/VirtualDisplayOutput.h"
#include "../inc/AppContext.h"
#include "../inc/QuitEventFilter.h"
#include "../inc/CastMessageCodec.h"
#include "../inc/CastV2Client.h"
#include "../inc/ChromecastDiscovery.h"
#include "../inc/FontFileResolver.h"
#include "../inc/ChromecastDisplayOutput.h"
#include "../inc/ChromecastManager.h"
#include "../inc/WebStageServer.h"
#include "../inc/ControlServer.h"
#include "../inc/StageProtocol.h"
#include "../inc/TimerManager.h"
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QStandardPaths>
#include "../inc/MediaImageProvider.h"
#include <QTcpServer>
#include <QSslSocket>
#include <QSslCertificate>
#include <QSslKey>
#include <QProcess>
#include <QMediaPlayer>
#include <QVideoSink>
#include <QVideoFrame>
#include <QtEndian>
#include <rhi/qrhi.h>
#if defined(Q_OS_MACOS)
#include <IOSurface/IOSurface.h>
#include <objc/message.h>
#include <objc/runtime.h>
#elif defined(Q_OS_WIN)
#include <rhi/qrhi_platform.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/video/type-info.h>
#include <spa/param/buffers.h>
#include <spa/buffer/meta.h>
#include <spa/pod/builder.h>
#endif

class GUITests : public QObject {
    Q_OBJECT

    QTemporaryDir m_isolatedConfigDir;

private slots:
    void initTestCase() {
        // Isolate all test reads/writes from the user's live config/library directory
#if defined(Q_OS_LINUX)
        QVERIFY(m_isolatedConfigDir.isValid());
        qputenv("XDG_CONFIG_HOME", m_isolatedConfigDir.path().toUtf8());
#else
        QStandardPaths::setTestModeEnabled(true);
        if (Library::rootDir().contains(QLatin1String("qttest"), Qt::CaseInsensitive)) {
            QDir(Library::rootDir()).removeRecursively();
        }
#endif
        Library::ensureDirectories();
    }
    void cleanupTestCase() {
#if !defined(Q_OS_LINUX)
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)).removeRecursively();
        if (Library::rootDir().contains(QLatin1String("qttest"), Qt::CaseInsensitive)) {
            QDir(Library::rootDir()).removeRecursively();
        }
#endif
    }
    void init() {}
    void cleanup() {}

    void testSettingsManagerPracticeDelay() {
        SettingsManager sm;
        QCOMPARE(sm.practiceDelayMs(), 273);

        bool signalFired = false;
        QObject::connect(&sm, &SettingsManager::practiceDelayMsChanged, [&]() {
            signalFired = true;
        });

        sm.setPracticeDelayMs(350);
        QCOMPARE(sm.practiceDelayMs(), 350);
        QVERIFY(signalFired);
    }

    void testSettingsManagerServicesZoom() {
        SettingsManager sm;
        QCOMPARE(sm.servicesZoom(), 1.0);

        bool signalFired = false;
        QObject::connect(&sm, &SettingsManager::servicesZoomChanged, [&]() {
            signalFired = true;
        });

        sm.setServicesZoom(1.75);
        QCOMPARE(sm.servicesZoom(), 1.75);
        QVERIFY(signalFired);

        // Verify persistence across reload
        sm.flushPendingSave();
        SettingsManager smReloaded;
        smReloaded.loadSettings();
        QCOMPARE(smReloaded.servicesZoom(), 1.75);

        // Verify clamping to slider bounds [0.5, 2.5]
        sm.setServicesZoom(0.1);
        QCOMPARE(sm.servicesZoom(), 0.5);
        sm.setServicesZoom(5.0);
        QCOMPARE(sm.servicesZoom(), 2.5);

        // Restore default
        sm.setServicesZoom(1.0);
    }

    void testDisplayEngineAudienceDelay() {
        DisplayOptions opts;
        QCOMPARE(opts.audienceDelayMs, 273);

        DisplayEngine engine(opts);
        QCOMPARE(engine.audienceDelayMs(), 273);

        engine.setAudienceDelayMs(300);
        QCOMPARE(engine.audienceDelayMs(), 300);

        engine.setAudienceDelayMs(273);
        QCOMPARE(engine.audienceDelayMs(), 273);
    }

    void testLyricsEditorNewDeckPreviewReset() {
        LyricsEditorViewModel lyricsVM;
        auto* previewModel = qobject_cast<SlideDeckViewModel*>(lyricsVM.previewDeckModel());
        QVERIFY(previewModel != nullptr);

        // 1. Enter and parse first song lyrics
        lyricsVM.setRawLyricsText("[Verse 1]\nLine 1\n\nLine 2\n\n[Chorus]\nChorus 1");
        lyricsVM.updateDeckFromRawText();

        QCOMPARE(previewModel->slideCount(), 3);
        QCOMPARE(previewModel->slideAt(0)->plainText(), QString("Line 1"));
        QCOMPARE(previewModel->slideAt(1)->plainText(), QString("Line 2"));
        QCOMPARE(previewModel->slideAt(2)->plainText(), QString("Chorus 1"));

        // 2. Create a new deck
        lyricsVM.newDeck();

        // 3. Enter and parse second song lyrics
        lyricsVM.setRawLyricsText("[Verse 1]\nNew Song Line 1");
        lyricsVM.updateDeckFromRawText();

        // 4. Verify preview deck model updated to the new deck's slides and not the old one's
        QCOMPARE(previewModel->slideCount(), 1);
        QCOMPARE(previewModel->slideAt(0)->plainText(), QString("New Song Line 1"));
    }

    void testArrangementSequenceChange() {

        SlideDeck deck("Test Deck");
        
        QList<QStringList> verseSlides;
        verseSlides.append(QStringList() << "Line 1" << "Line 2");
        verseSlides.append(QStringList() << "Line 3");
        deck.addComponent("Verse 1", verseSlides);

        Arrangement* arr = deck.appendArrangement("Main");
        deck.setActiveArrangement("Main");

        SlideDeckViewModel viewModel(&deck);
        
        arr->setSequence(QStringList() << "Verse 1" << "Verse 1");
        viewModel.buildActiveSlides();
        
        QCOMPARE(viewModel.slideCount(), 4);
    }

    void testShowDeckMove() {
        Show show("Test Show");
        show.appendDeck("Deck 0");
        show.appendDeck("Deck 1");
        show.appendDeck("Deck 2");
        show.appendDeck("Deck 3");

        ShowViewModel showVM(&show);

        QCOMPARE(showVM.rowCount(), 4);
        showVM.setActiveIndex(0);
        QCOMPARE(showVM.activeIndex(), 0);

        // Move Deck 0 to index 2 (between Deck 2 and Deck 3)
        showVM.moveDeck(0, 2);

        QCOMPARE(show.deckAt(0)->name(), QString("Deck 1"));
        QCOMPARE(show.deckAt(1)->name(), QString("Deck 2"));
        QCOMPARE(show.deckAt(2)->name(), QString("Deck 0"));
        QCOMPARE(show.deckAt(3)->name(), QString("Deck 3"));

        // Active index should follow Deck 0 to index 2
        QCOMPARE(showVM.activeIndex(), 2);

        // Move Deck 3 (last) to index 0 (first)
        showVM.moveDeck(3, 0);
        QCOMPARE(show.deckAt(0)->name(), QString("Deck 3"));
        QCOMPARE(show.deckAt(1)->name(), QString("Deck 1"));
        QCOMPARE(show.deckAt(2)->name(), QString("Deck 2"));
        QCOMPARE(show.deckAt(3)->name(), QString("Deck 0"));

        // Active index was 2 (Deck 0), since moving from 3 to 0 shifted items right, Deck 0 is now index 3
        QCOMPARE(showVM.activeIndex(), 3);
    }

    void testSerializationRoundTrip() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString tempPath = tempDir.path();
        
        QString showFile = tempPath + "/TestShow.fohs";
        
        // 1. Create Data
        Show* originalShow = new Show("Test Show");
        originalShow->setSourceFile(showFile);
        
        SlideDeck* deck = originalShow->appendDeck("Song 1");
        deck->setSourceFile(tempPath + "/Song 1.fohd");
        deck->addComponent("Verse 1", {QStringList{"Line 1", "Line 2"}, QStringList{"Line 3"}});
        deck->addComponent("Chorus", {QStringList{"Chorus Line 1"}});
        
        Arrangement* arr = deck->appendArrangement("Main");
        arr->setSequence(QStringList{"Verse 1", "Chorus"});
        deck->setActiveArrangement("Main");
        
        // 2. Save
        ShowSerializer::saveShowToFile(originalShow);
        
        // 3. Load
        Show* loadedShow = ShowSerializer::loadFohsFile(showFile);
        QVERIFY(loadedShow != nullptr);
        
        // 4. Compare
        QCOMPARE(loadedShow->name(), QString("Test Show"));
        QCOMPARE(loadedShow->deckCount(), 1);
        
        SlideDeck* loadedDeck = loadedShow->deckAt(0);
        QCOMPARE(loadedDeck->name(), QString("Song 1"));
        QCOMPARE(loadedDeck->arrangementCount(), 1); // Only "Main" was added
        QCOMPARE(loadedDeck->activeArrangementName(), QString("Main"));
        
        auto comps = loadedDeck->components();
        QVERIFY(comps.contains("Verse 1"));
        QCOMPARE(comps["Verse 1"].size(), 2);
        QCOMPARE(comps["Verse 1"][0].lines.join(" "), QString("Line 1 Line 2"));
        
        // Cleanup
        delete originalShow;
        delete loadedShow;
    }

    void testDeckSwitchingSlideIndexReset() {
        SlideDeck deck1("Deck 1");
        deck1.addComponent("Chorus", {QStringList{"D1 Chorus Line 1"}});
        deck1.addComponent("Verse 1", {QStringList{"D1 V1 Line 1"}, QStringList{"D1 V1 Line 2"}});
        Arrangement* arr1 = deck1.appendArrangement("Main");
        arr1->setSequence(QStringList{"Chorus", "Verse 1"});
        deck1.setActiveArrangement("Main");

        SlideDeck deck2("Deck 2");
        deck2.addComponent("Verse 1", {QStringList{"D2 V1 Line 1"}, QStringList{"D2 V1 Line 2"}});
        deck2.addComponent("Chorus", {QStringList{"D2 Chorus Line 1"}});
        Arrangement* arr2 = deck2.appendArrangement("Main");
        arr2->setSequence(QStringList{"Verse 1", "Chorus"});
        deck2.setActiveArrangement("Main");

        DisplayOptions opts;
        DisplayEngine engine(opts);
        SlideDeckViewModel vm;

        QObject::connect(&vm, &SlideDeckViewModel::slidesRebuilt, [&]() {
            if (vm.isDeckSwitching()) {
                engine.setSlidesContent(vm.toSlideDataList());
            } else {
                engine.updateSlidesContent(vm.toSlideDataList());
            }
        });

        vm.setDeck(&deck1);
        QCOMPARE(vm.slideCount(), 3);
        vm.setSelectedSlideIndex(2);
        engine.jumpToSlide(2);
        QCOMPARE(vm.selectedSlideIndex(), 2);
        QCOMPARE(engine.currentSlideNumber(), 3);

        int indexObservedDuringRebuilt = -1;
        QObject::connect(&vm, &SlideDeckViewModel::slidesRebuilt, [&]() {
            indexObservedDuringRebuilt = vm.selectedSlideIndex();
        });

        // Switch to deck2
        vm.setDeck(&deck2);
        QCOMPARE(indexObservedDuringRebuilt, 0);
        QCOMPARE(vm.selectedSlideIndex(), 0);
        QCOMPARE(engine.currentSlideNumber(), 1);
        QCOMPARE(engine.currentSlideText(), QString("D2 V1 Line 1"));
    }

    void testShowViewModelSameDeckClickPreservesSelection() {
        Show show("Test Show");
        SlideDeck* deck1 = show.appendDeck("Deck 1");
        deck1->addComponent("Verse 1", {QStringList{"Line 1"}, QStringList{"Line 2"}});
        Arrangement* arr1 = deck1->appendArrangement("Main");
        arr1->setSequence(QStringList{"Verse 1"});
        deck1->setActiveArrangement("Main");

        SlideDeck* deck2 = show.appendDeck("Deck 2");
        deck2->addComponent("Verse 1", {QStringList{"Deck 2 Line 1"}, QStringList{"Deck 2 Line 2"}});
        Arrangement* arr2 = deck2->appendArrangement("Main");
        arr2->setSequence(QStringList{"Verse 1"});
        deck2->setActiveArrangement("Main");

        ShowViewModel showVm(&show);
        SlideDeckViewModel slideVm;
        DisplayOptions opts;
        DisplayEngine engine(opts);

        QObject::connect(&showVm, &ShowViewModel::activeDeckChanged, &slideVm, &SlideDeckViewModel::setDeck);
        QObject::connect(&slideVm, &SlideDeckViewModel::slidesRebuilt, [&]() {
            if (slideVm.isDeckSwitching()) {
                engine.setSlidesContent(slideVm.toSlideDataList());
            } else {
                engine.updateSlidesContent(slideVm.toSlideDataList());
            }
        });

        // Select first deck
        showVm.setActiveIndex(0);
        QCOMPARE(showVm.activeIndex(), 0);
        QCOMPARE(slideVm.selectedSlideIndex(), 0);

        // Select 2nd slide in deck 1
        slideVm.setSelectedSlideIndex(1);
        engine.jumpToSlide(1);
        QCOMPARE(slideVm.selectedSlideIndex(), 1);
        QCOMPARE(engine.currentSlideNumber(), 2);

        // Click deck 1 again (already active)
        bool activeDeckEmitted = false;
        QObject::connect(&showVm, &ShowViewModel::activeDeckChanged, [&]() {
            activeDeckEmitted = true;
        });
        showVm.setActiveIndex(0);
        QVERIFY(!activeDeckEmitted);
        QCOMPARE(slideVm.selectedSlideIndex(), 1);
        QCOMPARE(engine.currentSlideNumber(), 2);

        // Now switch to deck 2
        showVm.setActiveIndex(1);
        QVERIFY(activeDeckEmitted);
        QCOMPARE(showVm.activeIndex(), 1);
        QCOMPARE(slideVm.selectedSlideIndex(), 0);
        QCOMPARE(engine.currentSlideNumber(), 1);
        QCOMPARE(engine.currentSlideText(), QString("Deck 2 Line 1"));
    }

    void testProPresenterRtfUnicodeAndApostrophes() {
        // ProPresenter 7 RTF with \u8217 ? (smart right single quote) and \u8216 ? (smart left single quote)
        QByteArray rtf1 = "{\\rtf0\\ansi\\ansicpg1252\\uc1 That I put my faith in Jesus\\par\\u8216 ?Cause He\\u8217 ?s never let me down}";
        QString res1 = ProPresenterImporter::extractTextFromRtf(rtf1);
        QCOMPARE(res1, QString("That I put my faith in Jesus\n'Cause He's never let me down"));

        // ProPresenter RTF with \u8217 and no space before ?
        QByteArray rtf2 = "{\\rtf0\\ansi\\ansicpg1252\\uc1 When everything around me is shaken\\par I\\u8217 ?ve never been more glad}";
        QString res2 = ProPresenterImporter::extractTextFromRtf(rtf2);
        QCOMPARE(res2, QString("When everything around me is shaken\nI've never been more glad"));

        // Hex escape apostrophe \'92 / \'27
        QByteArray rtf3 = "{\\rtf0\\ansi\\ansicpg1252 He\\'92s faithful}";
        QString res3 = ProPresenterImporter::extractTextFromRtf(rtf3);
        QCOMPARE(res3, QString("He's faithful"));
    }

    void testArrangementComponentRemovalSlideIntegrity() {
        SlideDeck deck("Test Arrangement Deck");
        deck.addComponent("Verse 1", {QStringList{"V1-1"}, QStringList{"V1-2"}, QStringList{"V1-3"}});
        deck.addComponent("Chorus", {QStringList{"C-1"}, QStringList{"C-2"}});
        deck.addComponent("Verse 2", {QStringList{"V2-1"}, QStringList{"V2-2"}, QStringList{"V2-3"}});
        deck.addComponent("Bridge", {QStringList{"B-1"}, QStringList{"B-2"}});
        deck.addComponent("Ending", {QStringList{"E-1"}});

        Arrangement* arr = deck.appendArrangement("Main");
        arr->setSequence(QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus", "Bridge", "Ending"});
        deck.setActiveArrangement("Main");

        SlideDeckViewModel vm;
        vm.setDeck(&deck);
        ArrangementViewModel arrVm(&deck);

        QCOMPARE(vm.slideCount(), 13);
        QCOMPARE(arrVm.rowCount(), 6);

        // Verify initial isFirst flags and texts
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("V1-1"));
        QCOMPARE(vm.data(vm.index(1, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-1"));
        QCOMPARE(vm.data(vm.index(5, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(5, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("V2-1"));
        QCOMPARE(vm.data(vm.index(8, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(8, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-1"));
        QCOMPARE(vm.data(vm.index(10, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(10, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("B-1"));
        QCOMPARE(vm.data(vm.index(12, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(12, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("E-1"));

        // 1. Remove middle component "Verse 2" (index 2 in sequence)
        arrVm.removeComponent(2);
        QCOMPARE(arrVm.rowCount(), 5);
        QCOMPARE(vm.slideCount(), 10);

        // Verify Verse 1 (0..2)
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Verse 1"));
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("V1-1"));
        QCOMPARE(vm.data(vm.index(1, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);

        // Verify first Chorus (3..4)
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Chorus"));
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-1"));
        QCOMPARE(vm.data(vm.index(4, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);
        QCOMPARE(vm.data(vm.index(4, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));

        // Verify second Chorus (5..6) which immediately follows the removed Verse 2
        QCOMPARE(vm.data(vm.index(5, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Chorus"));
        QCOMPARE(vm.data(vm.index(5, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(5, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-1"));
        QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);
        QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));

        // Verify Bridge (7..8)
        QCOMPARE(vm.data(vm.index(7, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Bridge"));
        QCOMPARE(vm.data(vm.index(7, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(7, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("B-1"));
        QCOMPARE(vm.data(vm.index(8, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);

        // Verify Ending (9)
        QCOMPARE(vm.data(vm.index(9, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Ending"));
        QCOMPARE(vm.data(vm.index(9, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(9, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("E-1"));

        // 2. Remove first component "Verse 1" (index 0)
        arrVm.removeComponent(0);
        QCOMPARE(arrVm.rowCount(), 4);
        QCOMPARE(vm.slideCount(), 7);

        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Chorus"));
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-1"));
        QCOMPARE(vm.data(vm.index(1, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Chorus"));
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(4, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Bridge"));
        QCOMPARE(vm.data(vm.index(4, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Ending"));
        QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);

        // 3. Remove last component "Ending" (index 3)
        arrVm.removeComponent(3);
        QCOMPARE(arrVm.rowCount(), 3);
        QCOMPARE(vm.slideCount(), 6);
        QCOMPARE(vm.data(vm.index(5, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Bridge"));
        QCOMPARE(vm.data(vm.index(5, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("B-2"));
    }

    void testArrangementComponentInsertionAndMoveSlideIntegrity() {
        SlideDeck deck("Test Insertion Deck");
        deck.addComponent("Verse 1", {QStringList{"V1-1"}, QStringList{"V1-2"}});
        deck.addComponent("Chorus", {QStringList{"C-1"}, QStringList{"C-2"}});
        deck.addComponent("Bridge", {QStringList{"B-1"}, QStringList{"B-2"}});

        Arrangement* arr = deck.appendArrangement("Main");
        arr->setSequence(QStringList{"Chorus", "Chorus"});
        deck.setActiveArrangement("Main");

        SlideDeckViewModel vm;
        vm.setDeck(&deck);
        ArrangementViewModel arrVm(&deck);

        QCOMPARE(vm.slideCount(), 4);

        // Insert "Verse 1" at index 1 -> ["Chorus", "Verse 1", "Chorus"]
        arrVm.insertComponent(1, "Verse 1");
        QCOMPARE(arrVm.rowCount(), 3);
        QCOMPARE(vm.slideCount(), 6);

        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Chorus"));
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Verse 1"));
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("V1-1"));
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::IsFirstRole).toBool(), false);
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("V1-2"));
        QCOMPARE(vm.data(vm.index(4, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Chorus"));
        QCOMPARE(vm.data(vm.index(4, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(4, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-1"));

        // Insert "Bridge" at index 0 -> ["Bridge", "Chorus", "Verse 1", "Chorus"]
        arrVm.insertComponent(0, "Bridge");
        QCOMPARE(arrVm.rowCount(), 4);
        QCOMPARE(vm.slideCount(), 8);
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Bridge"));
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Chorus"));
        QCOMPARE(vm.data(vm.index(2, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);

        // Move "Bridge" from index 0 to index 3 -> ["Chorus", "Verse 1", "Chorus", "Bridge"]
        arrVm.moveComponent(0, 3);
        QCOMPARE(arrVm.rowCount(), 4);
        QCOMPARE(vm.slideCount(), 8);
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Chorus"));
        QCOMPARE(vm.data(vm.index(0, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::ComponentNameRole).toString(), QString("Bridge"));
        QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::IsFirstRole).toBool(), true);
        QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("B-1"));
        QCOMPARE(vm.data(vm.index(7, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("B-2"));
    }

    void testLiveSlidePreservationDuringArrangementEditing() {
        SlideDeck deck("Live Presentation Deck");
        deck.addComponent("Verse 1", {QStringList{"V1-1"}, QStringList{"V1-2"}});
        deck.addComponent("Chorus", {QStringList{"C-1"}, QStringList{"C-2"}});
        deck.addComponent("Bridge", {QStringList{"B-1"}, QStringList{"B-2"}});

        Arrangement* arr = deck.appendArrangement("Main");
        arr->setSequence(QStringList{"Verse 1", "Chorus", "Bridge"});
        deck.setActiveArrangement("Main");

        SlideDeckViewModel vm;
        vm.setDeck(&deck);
        ArrangementViewModel arrVm(&deck);

        DisplayOptions opts;
        DisplayEngine engine(opts);
        engine.setSlidesContent(vm.toSlideDataList());

        QObject::connect(&vm, &SlideDeckViewModel::slidesUpdated, [&]() {
            engine.updateSlidesContent(vm.toSlideDataList());
        });
        QObject::connect(&vm, &SlideDeckViewModel::slidesRebuilt, [&]() {
            engine.updateSlidesContent(vm.toSlideDataList());
        });

        // 1. Initially select slide index 3 ("C-2")
        vm.setSelectedSlideIndex(3);
        engine.jumpToSlide(3);

        QCOMPARE(vm.selectedSlideIndex(), 3);
        QCOMPARE(engine.currentSlideNumber(), 4);
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 2. Insert "Bridge" before the live slide at index 0 -> sequence becomes ["Bridge", "Verse 1", "Chorus", "Bridge"]
        arrVm.insertComponent(0, "Bridge");
        QCOMPARE(vm.slideCount(), 8);
        QCOMPARE(vm.selectedSlideIndex(), 5); // Shifted by 2
        QCOMPARE(engine.currentSlideNumber(), 6);
        QCOMPARE(vm.data(vm.index(5, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 3. Remove "Verse 1" (index 1) before the live slide -> sequence becomes ["Bridge", "Chorus", "Bridge"]
        arrVm.removeComponent(1);
        QCOMPARE(vm.slideCount(), 6);
        QCOMPARE(vm.selectedSlideIndex(), 3); // Shifted back by 2
        QCOMPARE(engine.currentSlideNumber(), 4);
        QCOMPARE(vm.data(vm.index(3, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 4. Move "Chorus" (index 1) to index 0 -> sequence becomes ["Chorus", "Bridge", "Bridge"]
        arrVm.moveComponent(1, 0);
        QCOMPARE(vm.slideCount(), 6);
        QCOMPARE(vm.selectedSlideIndex(), 1); // "Chorus" is now at index 0, so C-2 is at slide index 1
        QCOMPARE(engine.currentSlideNumber(), 2);
        QCOMPARE(vm.data(vm.index(1, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 5. Remove trailing "Bridge" (index 2) after live slide -> sequence becomes ["Chorus", "Bridge"]
        arrVm.removeComponent(2);
        QCOMPARE(vm.slideCount(), 4);
        QCOMPARE(vm.selectedSlideIndex(), 1);
        QCOMPARE(engine.currentSlideNumber(), 2);
        QCOMPARE(vm.data(vm.index(1, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 6. User selects a different slide (Bridge at index 3) and edits its text while "C-2" is live
        vm.setSelectedSlideIndex(3);
        QCOMPARE(vm.selectedSlideIndex(), 3);
        vm.setSlideText(3, "B-2 Edited");
        vm.saveAllEdits();

        // Verify that DisplayEngine still holds "C-2" and has NOT jumped to index 3
        QCOMPARE(engine.currentSlideNumber(), 2);
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 7. Exiting Arrangement Editing: UI selection must return to the held live slide
        int liveIndex = engine.currentSlideNumber() - 1;
        vm.setSelectedSlideIndex(liveIndex);
        QCOMPARE(vm.selectedSlideIndex(), 1);
        QCOMPARE(vm.data(vm.index(vm.selectedSlideIndex(), 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));
        QCOMPARE(engine.currentSlideText(), QString("C-2"));
    }

    void testMultiInstanceArrangementLiveSlidePreservation() {
        SlideDeck deck("Multi-Instance Deck");
        deck.addComponent("Verse 1", {QStringList{"V1-1"}, QStringList{"V1-2"}});
        deck.addComponent("Chorus", {QStringList{"C-1"}, QStringList{"C-2"}});
        deck.addComponent("Verse 2", {QStringList{"V2-1"}, QStringList{"V2-2"}});
        deck.addComponent("Bridge", {QStringList{"B-1"}, QStringList{"B-2"}});

        Arrangement* arr = deck.appendArrangement("Main");
        arr->setSequence(QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus", "Bridge"});
        deck.setActiveArrangement("Main");

        SlideDeckViewModel vm;
        vm.setDeck(&deck);
        ArrangementViewModel arrVm(&deck);

        DisplayOptions opts;
        DisplayEngine engine(opts);
        engine.setSlidesContent(vm.toSlideDataList());

        QObject::connect(&vm, &SlideDeckViewModel::slidesUpdated, [&]() {
            engine.updateSlidesContent(vm.toSlideDataList());
        });
        QObject::connect(&vm, &SlideDeckViewModel::slidesRebuilt, [&]() {
            engine.updateSlidesContent(vm.toSlideDataList());
        });

        // 1. Initially select and present the last slide of the last Chorus instance (index 7, "C-2")
        // Sequence layout:
        // [0, 1]: Verse 1
        // [2, 3]: Chorus 1 ("C-1", "C-2")
        // [4, 5]: Verse 2 ("V2-1", "V2-2")
        // [6, 7]: Chorus 2 ("C-1", "C-2") -> selected
        // [8, 9]: Bridge ("B-1", "B-2")
        QCOMPARE(vm.slideCount(), 10);
        vm.setSelectedSlideIndex(7);
        engine.jumpToSlide(7);

        QCOMPARE(vm.selectedSlideIndex(), 7);
        QCOMPARE(engine.currentSlideNumber(), 8);
        QCOMPARE(vm.data(vm.index(7, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 2. User enters Edit Arrangement mode and appends an additional Chorus beyond it near the end of slides
        // Sequence becomes: ["Verse 1", "Chorus", "Verse 2", "Chorus", "Bridge", "Chorus"]
        // Total slides: 12. Chorus 3 is at indices [10, 11].
        arrVm.appendComponent("Chorus");
        QCOMPARE(arrVm.rowCount(), 6);
        QCOMPARE(vm.slideCount(), 12);

        // Verify that live slide in DisplayEngine is still slide index 7 (Slide 8, "C-2")
        QCOMPARE(engine.currentSlideNumber(), 8);
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 3. While in Edit Arrangement mode, user selects the last slide of the newly added Chorus (index 11)
        vm.setSelectedSlideIndex(11);
        QCOMPARE(vm.selectedSlideIndex(), 11);
        QCOMPARE(vm.data(vm.index(11, 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));

        // User saves/flushes edits while editing arrangement
        vm.saveAllEdits();

        // Verify DisplayEngine still holds Chorus 2 (index 7, "C-2") and has NOT jumped to Chorus 3 (index 11)
        QCOMPARE(engine.currentSlideNumber(), 8);
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 4. User clicks button to exit arrangement editing mode
        // UI must restore selection to the held live slide (index 7), NOT index 11
        int liveIndex = engine.currentSlideNumber() - 1;
        vm.setSelectedSlideIndex(liveIndex);

        QCOMPARE(vm.selectedSlideIndex(), 7);
        QCOMPARE(vm.data(vm.index(vm.selectedSlideIndex(), 0), SlideDeckViewModel::SlideTextRole).toString(), QString("C-2"));
        QCOMPARE(engine.currentSlideNumber(), 8);
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // 5. Test adjacent duplicate component instances: Insert Chorus right after Chorus 2 (index 4)
        // Sequence becomes: ["Verse 1", "Chorus", "Verse 2", "Chorus", "Chorus", "Bridge", "Chorus"]
        arrVm.insertComponent(4, "Chorus");
        QCOMPARE(arrVm.rowCount(), 7);
        QCOMPARE(vm.slideCount(), 14);

        // Live slide was Chorus 2 index 7, which was before the insertion point (index 4 in arrangement sequence = slide 8)
        // So slide 7 should remain at slide index 7!
        QCOMPARE(engine.currentSlideNumber(), 8);
        QCOMPARE(engine.currentSlideText(), QString("C-2"));

        // Exit arrangement editing
        liveIndex = engine.currentSlideNumber() - 1;
        vm.setSelectedSlideIndex(liveIndex);
        QCOMPARE(vm.selectedSlideIndex(), 7);
    }

    void testPresentationSlideAdvancementAndRetreat() {
        Show show("Test Show");
        SlideDeck* deck1 = show.appendDeck("Song 1");
        deck1->addComponent("Verse 1", {QStringList{"S1 Line 1"}, QStringList{"S1 Line 2"}});
        Arrangement* arr1 = deck1->appendArrangement("Main");
        arr1->setSequence(QStringList{"Verse 1"});
        deck1->setActiveArrangement("Main");

        SlideDeck* deck2 = show.appendDeck("Song 2");
        deck2->addComponent("Verse 1", {QStringList{"S2 Line 1"}, QStringList{"S2 Line 2"}});
        Arrangement* arr2 = deck2->appendArrangement("Main");
        arr2->setSequence(QStringList{"Verse 1"});
        deck2->setActiveArrangement("Main");

        ShowViewModel showVm(&show);
        SlideDeckViewModel slideVm;
        DisplayOptions opts;
        DisplayEngine engine(opts);

        showVm.setActiveIndex(0);
        slideVm.setDeck(show.deckAt(0));
        engine.setSlidesContent(slideVm.toSlideDataList());
        engine.start();

        QVERIFY(engine.isRunning());
        QCOMPARE(slideVm.slideCount(), 2);
        QCOMPARE(slideVm.selectedSlideIndex(), 0);
        QCOMPARE(engine.currentSlideNumber(), 1);
        QCOMPARE(engine.currentSlideText(), QString("S1 Line 1"));

        // Advance slide 1 -> 2
        slideVm.setSelectedSlideIndex(1);
        engine.jumpToSlide(1);
        QCOMPARE(slideVm.selectedSlideIndex(), 1);
        QCOMPARE(engine.currentSlideNumber(), 2);
        QCOMPARE(engine.currentSlideText(), QString("S1 Line 2"));

        // Advance to next song in same show (Song 1 -> Song 2)
        showVm.setActiveIndex(1);
        slideVm.setDeck(show.deckAt(1));
        engine.setSlidesContent(slideVm.toSlideDataList());
        slideVm.setSelectedSlideIndex(0);
        engine.jumpToSlide(0);
        QCOMPARE(showVm.activeIndex(), 1);
        QCOMPARE(slideVm.selectedSlideIndex(), 0);
        QCOMPARE(engine.currentSlideNumber(), 1);
        QCOMPARE(engine.currentSlideText(), QString("S2 Line 1"));

        // Retreat back to Song 1
        showVm.setActiveIndex(0);
        slideVm.setDeck(show.deckAt(0));
        engine.setSlidesContent(slideVm.toSlideDataList());
        slideVm.setSelectedSlideIndex(slideVm.slideCount() - 1);
        engine.jumpToSlide(slideVm.selectedSlideIndex());
        QCOMPARE(showVm.activeIndex(), 0);
        QCOMPARE(slideVm.selectedSlideIndex(), 1);
        QCOMPARE(engine.currentSlideNumber(), 2);
        QCOMPARE(engine.currentSlideText(), QString("S1 Line 2"));

        engine.stop();
        QVERIFY(!engine.isRunning());
    }

    void testVideoDeckSwitchNoFlash() {
        Show show("Video Transition Test");
        SlideDeck* deck1 = show.appendDeck("Video Song 1");
        deck1->setGlobalBackgroundMedia("/tmp/video1.mp4");
        deck1->addComponent("Intro", {QStringList{""}});
        deck1->addComponent("Verse 1", {QStringList{"Deck 1 Verse"}});
        Arrangement* arr1 = deck1->appendArrangement("Default");
        arr1->setSequence(QStringList{"Intro", "Verse 1"});
        deck1->setActiveArrangement("Default");

        SlideDeck* deck2 = show.appendDeck("Video Song 2");
        deck2->setGlobalBackgroundMedia("/tmp/video2.mp4");
        deck2->addComponent("Intro", {QStringList{""}});
        deck2->addComponent("Verse 1", {QStringList{"Deck 2 Verse"}});
        Arrangement* arr2 = deck2->appendArrangement("Default");
        arr2->setSequence(QStringList{"Intro", "Verse 1"});
        deck2->setActiveArrangement("Default");

        ShowViewModel showVm(&show);
        SlideDeckViewModel slideVm;
        DisplayOptions opts;
        opts.audienceDelayMs = 273;
        DisplayEngine engine(opts);

        int bgChangedCount = 0;
        QObject::connect(&engine, &DisplayEngine::globalBackgroundMediaChanged, [&]() {
            bgChangedCount++;
        });

        QObject::connect(&showVm, &ShowViewModel::activeDeckChanged, &slideVm, &SlideDeckViewModel::setDeck);
        QObject::connect(&slideVm, &SlideDeckViewModel::slidesRebuilt, [&]() {
            if (showVm.activeDeck()) {
                engine.setGlobalBackgroundMedia(showVm.activeDeck()->globalBackgroundMedia(), false);
            } else {
                engine.setGlobalBackgroundMedia("", false);
            }
            if (slideVm.isDeckSwitching()) {
                engine.setSlidesContent(slideVm.toSlideDataList());
            } else {
                engine.updateSlidesContent(slideVm.toSlideDataList());
            }
        });

        showVm.setActiveIndex(0);
        slideVm.setDeck(show.deckAt(0));
        engine.setGlobalBackgroundMedia(deck1->globalBackgroundMedia(), false);
        engine.setSlidesContent(slideVm.toSlideDataList());
        engine.jumpToSlide(1);
        QCOMPARE(engine.currentSlideText(), QString("Deck 1 Verse"));
        QCOMPARE(engine.globalBackgroundMedia(), QString("/tmp/video1.mp4"));

        // Switch from Video Song 1 -> Video Song 2
        bgChangedCount = 0;
        showVm.setActiveIndex(1);
        QCOMPARE(bgChangedCount, 1);
        QCOMPARE(engine.globalBackgroundMedia(), QString("/tmp/video2.mp4"));
        QCOMPARE(engine.currentSlideNumber(), 1);
        QCOMPARE(engine.currentSlideText(), QString(""));

        // Switch back from Video Song 2 -> last slide of Video Song 1 atomically via setPendingDeckInitialSlide(-1)
        // (must land directly on slide 2 "Deck 1 Verse" in ONE update without flashing slide 1 ""!)
        QStringList observedTextsOnRetreat;
        const QMetaObject::Connection retreatSpyConn = QObject::connect(
            &engine, &DisplayEngine::currentSlideChanged, [&]() {
                observedTextsOnRetreat.append(engine.currentSlideText());
            });
        engine.setPendingDeckInitialSlide(-1);
        showVm.setActiveIndex(0);
        QObject::disconnect(retreatSpyConn);
        QCOMPARE(engine.globalBackgroundMedia(), QString("/tmp/video1.mp4"));
        QCOMPARE(engine.currentSlideNumber(), 2);
        QCOMPARE(engine.currentSlideText(), QString("Deck 1 Verse"));
        QCOMPARE(observedTextsOnRetreat, QStringList{QStringLiteral("Deck 1 Verse")});

        // Verify LiveOutputWindow.qml uses dual per-slot geometry-latched BgSlots, KeepLastFrame, and opaque root color
        QFile qmlFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LiveOutputWindow.qml");
        QVERIFY(qmlFile.open(QIODevice::ReadOnly | QIODevice::Text));
        QString qmlContent = QString::fromUtf8(qmlFile.readAll());
        QVERIFY(qmlContent.contains("endOfStreamPolicy: VideoOutput.KeepLastFrame"));
        QVERIFY(qmlContent.contains("if (root.isTransparentLayout) return \"transparent\""));
        QVERIFY(qmlContent.contains("component BgSlot : Item"));
        QVERIFY(qmlContent.contains("id: backgroundLayer"));
        QVERIFY(qmlContent.contains("id: bgSlotA"));
        QVERIFY(qmlContent.contains("id: bgSlotB"));
    }

    void testSlideNavigationNoAutoRepeatAndDebounce() {
        QFile mainQml(QString(QT_TESTCASE_SOURCEDIR) + "/qml/Main.qml");
        QVERIFY(mainQml.open(QIODevice::ReadOnly | QIODevice::Text));
        QString mainContent = QString::fromUtf8(mainQml.readAll());
        QVERIFY(mainContent.contains("autoRepeat: false"));
        QVERIFY(mainContent.contains("canStepSlide()"));

        QFile servicesQml(QString(QT_TESTCASE_SOURCEDIR) + "/qml/ServicesView.qml");
        QVERIFY(servicesQml.open(QIODevice::ReadOnly | QIODevice::Text));
        QString servicesContent = QString::fromUtf8(servicesQml.readAll());
        QVERIFY(servicesContent.contains("if (event.isAutoRepeat)"));
        QVERIFY(servicesContent.contains("slideGrid.canStepSlide()"));

        QFile liveQml(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LiveOutputWindow.qml");
        QVERIFY(liveQml.open(QIODevice::ReadOnly | QIODevice::Text));
        QString liveContent = QString::fromUtf8(liveQml.readAll());
        QVERIFY(liveContent.contains("if (event.isAutoRepeat)"));
    }

    void testVirtualObsDisplayScreenModelAndSerialization() {
        ScreenModel model;
        QStringList displays = model.getHardwareDisplays();
        QVERIFY(displays.size() >= 4);
        QCOMPARE(displays[0], QString("Unassigned"));
        QCOMPARE(displays[1], QString("Virtual Display (OBS)"));
        QCOMPARE(displays[2], QString("Chromecast"));
        QCOMPARE(displays[3], QString("Web Display"));

        // Verify bidirectional ComboBox <-> hardwareDisplayIndex mapping
        QCOMPARE(model.comboIndexForHardwareDisplay(ScreenConfig::UnassignedDisplay), 0);
        QCOMPARE(model.comboIndexForHardwareDisplay(ScreenConfig::VirtualObsDisplay), 1);
        QCOMPARE(model.comboIndexForHardwareDisplay(ScreenConfig::ChromecastDisplay), 2);
        QCOMPARE(model.comboIndexForHardwareDisplay(ScreenConfig::WebDisplay), 3);
        QCOMPARE(model.hardwareDisplayForComboIndex(0), ScreenConfig::UnassignedDisplay);
        QCOMPARE(model.hardwareDisplayForComboIndex(1), ScreenConfig::VirtualObsDisplay);
        QCOMPARE(model.hardwareDisplayForComboIndex(2), ScreenConfig::ChromecastDisplay);
        QCOMPARE(model.hardwareDisplayForComboIndex(3), ScreenConfig::WebDisplay);
        QCOMPARE(model.hardwareDisplayForComboIndex(4), 0);

        // Add a virtual OBS screen with custom resolution
        model.addScreen("OBS Overlay");
        QCOMPARE(model.rowCount(), 1);
        model.updateScreen(0, "OBS Overlay", ScreenConfig::VirtualObsDisplay, 1920, 1080, false, true, false, false);

        QList<ScreenConfig> screens = model.screens();
        QCOMPARE(screens.size(), 1);
        QVERIFY(screens[0].isVirtualObsDisplay());
        QCOMPARE(screens[0].hardwareDisplayIndex, ScreenConfig::VirtualObsDisplay);
        QCOMPARE(screens[0].width, 1920);
        QCOMPARE(screens[0].height, 1080);

        // Verify JSON serialization round-trip preserves VirtualObsDisplay (-3)
        QJsonObject json = screens[0].toJson();
        ScreenConfig loaded = ScreenConfig::fromJson(json);
        QVERIFY(loaded.isVirtualObsDisplay());
        QCOMPARE(loaded.hardwareDisplayIndex, ScreenConfig::VirtualObsDisplay);
        QCOMPARE(loaded.name, QString("OBS Overlay"));
        QCOMPARE(loaded.width, 1920);
        QCOMPARE(loaded.height, 1080);
    }

    void testVirtualObsDisplayHeadlessEngineAndPipeWireSink() {
        auto sink = VirtualDisplayOutput::createPlatformSink();
        QVERIFY(sink != nullptr);
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
        QVERIFY(!sink->requiresCpuReadback());
#endif
        QVERIFY(sink->initialize("OBS Test Stream", 640, 360));
        QVERIFY(sink->isActive());
        QVERIFY(sink->backendDescription().contains("OBS Test Stream"));

        // Submit a test RGBA frame with 0-alpha transparent background and opaque text pixel
        QImage testFrame(640, 360, QImage::Format_RGBA8888_Premultiplied);
        testFrame.fill(Qt::transparent);
        testFrame.setPixelColor(10, 10, QColor(255, 255, 255, 255));
        sink->submitFrame(nullptr, nullptr, testFrame);

#if defined(Q_OS_MACOS)
        // Verify true zero-copy Metal QRhiTexture -> SyphonMetalServer IOSurface GPU path
        QRhiMetalInitParams metalParams;
        std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::Metal, &metalParams));
        QVERIFY(rhi != nullptr);

        std::unique_ptr<QRhiTexture> rhiTex(rhi->newTexture(
            QRhiTexture::RGBA8,
            QSize(640, 360),
            1,
            QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        QVERIFY(rhiTex->create());

        QImage gpuTestImage(640, 360, QImage::Format_RGBA8888_Premultiplied);
        gpuTestImage.fill(Qt::transparent);
        gpuTestImage.setPixelColor(10, 10, QColor(0, 255, 0, 255));

        QRhiCommandBuffer* cb = nullptr;
        QCOMPARE(rhi->beginOffscreenFrame(&cb), QRhi::FrameOpSuccess);
        QRhiResourceUpdateBatch* u = rhi->nextResourceUpdateBatch();
        u->uploadTexture(rhiTex.get(), gpuTestImage);
        cb->resourceUpdate(u);
        rhi->endOffscreenFrame();

        // Submit with an empty QImage() to prove zero CPU readback is used
        sink->submitFrame(rhi.get(), rhiTex.get(), QImage());
        // Wait briefly for the async Metal GPU publish command buffer to complete
        QTest::qWait(50);

        // Parse the IOSurfaceID from backendDescription ("Syphon Metal (FOHMedia - OBS Test Stream, ID <id>)")
        QString desc = sink->backendDescription();
        QVERIFY(desc.contains("Syphon Metal"));
        int idIdx = desc.lastIndexOf("ID ");
        QVERIFY(idIdx > 0);
        uint32_t surfaceId = desc.mid(idIdx + 3).chopped(1).toUInt();
        QVERIFY(surfaceId > 0);

        IOSurfaceRef sharedSurface = IOSurfaceLookup(surfaceId);
        QVERIFY(sharedSurface != nullptr);
        QCOMPARE(static_cast<int>(IOSurfaceGetWidth(sharedSurface)), 640);
        QCOMPARE(static_cast<int>(IOSurfaceGetHeight(sharedSurface)), 360);

        QCOMPARE(IOSurfaceLock(sharedSurface, kIOSurfaceLockReadOnly, nullptr), kIOReturnSuccess);
        const auto* base = static_cast<const uint8_t*>(IOSurfaceGetBaseAddress(sharedSurface));
        const size_t stride = IOSurfaceGetBytesPerRow(sharedSurface);
        QVERIFY(base != nullptr);
        // Pixel (0, 0) must be transparent (0, 0, 0, 0)
        QCOMPARE(base[0], uint8_t(0));
        QCOMPARE(base[1], uint8_t(0));
        QCOMPARE(base[2], uint8_t(0));
        QCOMPARE(base[3], uint8_t(0));
        // Pixel (10, 10) in top-left Metal input lands at row (360 - 1 - 10) = 349 in Syphon's
        // bottom-left IOSurface convention (flipped:YES), in BGRA8: B=0, G=255, R=0, A=255
        const uint8_t* p10 = base + (360 - 1 - 10) * stride + 10 * 4;
        QCOMPARE(p10[0], uint8_t(0));
        QCOMPARE(p10[1], uint8_t(255));
        QCOMPARE(p10[2], uint8_t(0));
        QCOMPARE(p10[3], uint8_t(255));
        IOSurfaceUnlock(sharedSurface, kIOSurfaceLockReadOnly, nullptr);
        CFRelease(sharedSurface);
#elif defined(Q_OS_WIN)
        // Helper to create an independent second D3D11 device on the same DXGI adapter as QRhi
        // (supports single-GPU PCs, dual-GPU Optimus/PowerXpress laptops, and virtio-gpu/WARP VMs).
        auto createReceiverD3D11Device = [](QRhi* senderRhi, ID3D11Device** outDev, ID3D11DeviceContext** outCtx) -> HRESULT {
            *outDev = nullptr;
            *outCtx = nullptr;
            D3D_FEATURE_LEVEL fl{};

            if (senderRhi && senderRhi->backend() == QRhi::D3D11) {
                const auto* handles = static_cast<const QRhiD3D11NativeHandles*>(senderRhi->nativeHandles());
                auto* srcDev = handles ? static_cast<ID3D11Device*>(handles->dev) : nullptr;
                if (srcDev) {
                    IDXGIDevice* dxgiDev = nullptr;
                    if (SUCCEEDED(srcDev->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDev))) && dxgiDev) {
                        IDXGIAdapter* adapter = nullptr;
                        const HRESULT adapterHr = dxgiDev->GetAdapter(&adapter);
                        dxgiDev->Release();
                        if (SUCCEEDED(adapterHr) && adapter) {
                            const HRESULT hr = D3D11CreateDevice(
                                adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                nullptr, 0, D3D11_SDK_VERSION, outDev, &fl, outCtx);
                            adapter->Release();
                            if (SUCCEEDED(hr) && *outDev && *outCtx) {
                                return hr;
                            }
                            if (*outCtx) { (*outCtx)->Release(); *outCtx = nullptr; }
                            if (*outDev) { (*outDev)->Release(); *outDev = nullptr; }
                        }
                    }
                }
            }

            HRESULT hr = D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr, 0, D3D11_SDK_VERSION, outDev, &fl, outCtx);
            if (SUCCEEDED(hr) && *outDev && *outCtx) {
                return hr;
            }
            if (*outCtx) { (*outCtx)->Release(); *outCtx = nullptr; }
            if (*outDev) { (*outDev)->Release(); *outDev = nullptr; }

            return D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr, 0, D3D11_SDK_VERSION, outDev, &fl, outCtx);
        };

        // Verify true zero-copy D3D11 QRhiTexture -> Spout2 DXGI shared texture GPU path
        QRhiD3D11InitParams d3dParams;
        std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::D3D11, &d3dParams));
        QVERIFY(rhi != nullptr);

        std::unique_ptr<QRhiTexture> rhiTex(rhi->newTexture(
            QRhiTexture::RGBA8,
            QSize(640, 360),
            1,
            QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        QVERIFY(rhiTex->create());

        QImage gpuTestImage(640, 360, QImage::Format_RGBA8888_Premultiplied);
        gpuTestImage.fill(Qt::transparent);
        gpuTestImage.setPixelColor(10, 10, QColor(0, 255, 0, 255));

        QRhiCommandBuffer* cb = nullptr;
        QCOMPARE(rhi->beginOffscreenFrame(&cb), QRhi::FrameOpSuccess);
        QRhiResourceUpdateBatch* u = rhi->nextResourceUpdateBatch();
        u->uploadTexture(rhiTex.get(), gpuTestImage);
        cb->resourceUpdate(u);
        rhi->endOffscreenFrame();

        // Submit with an empty QImage() to prove zero CPU readback is used
        sink->submitFrame(rhi.get(), rhiTex.get(), QImage());

        QString desc = sink->backendDescription();
        QVERIFY(desc.contains("Spout2 DXGI"));
        QVERIFY(desc.contains("Handle 0x"));

        // Verify Spout2 SharedTextureInfo shared memory layout and synchronization primitives
        #pragma pack(push, 1)
        struct TestSpoutSharedTextureInfo {
            uint32_t shareHandle;
            uint32_t width;
            uint32_t height;
            uint32_t format;
            uint32_t usage;
            uint8_t  description[256];
            uint32_t partnerId;
        };
        #pragma pack(pop)

        HANDLE hInfoMap = OpenFileMappingA(FILE_MAP_READ, FALSE, "FOHMedia - OBS Test Stream");
        QVERIFY(hInfoMap != nullptr);
        auto* info = static_cast<const TestSpoutSharedTextureInfo*>(
            MapViewOfFile(hInfoMap, FILE_MAP_READ, 0, 0, sizeof(TestSpoutSharedTextureInfo)));
        QVERIFY(info != nullptr);
        QCOMPARE(info->width, uint32_t(640));
        QCOMPARE(info->height, uint32_t(360));
        QCOMPARE(info->format, uint32_t(DXGI_FORMAT_R8G8B8A8_UNORM));
        QVERIFY(info->shareHandle != 0);
        HANDLE sharedHandle = reinterpret_cast<HANDLE>(static_cast<uintptr_t>(info->shareHandle));
        UnmapViewOfFile(info);
        CloseHandle(hInfoMap);

        // Verify texture access mutex and frame counter semaphore exist and incremented
        HANDLE hAccessMutex = OpenMutexA(SYNCHRONIZE, FALSE, "FOHMedia - OBS Test Stream_SpoutAccessMutex");
        QVERIFY(hAccessMutex != nullptr);
        QCOMPARE(WaitForSingleObject(hAccessMutex, 100), WAIT_OBJECT_0);

        HANDLE hCountSem = OpenSemaphoreA(SYNCHRONIZE | SEMAPHORE_MODIFY_STATE, FALSE, "FOHMedia - OBS Test Stream_Count_Semaphore");
        QVERIFY(hCountSem != nullptr);
        LONG prevCount = 0;
        QCOMPARE(WaitForSingleObject(hCountSem, 0), WAIT_OBJECT_0);
        QVERIFY(ReleaseSemaphore(hCountSem, 1, &prevCount) != 0);
        QVERIFY(prevCount >= 1);
        CloseHandle(hCountSem);

        // Open the DXGI shared handle on a SECOND independent D3D11 device (simulating OBS Studio)
        ID3D11Device* rxDevice = nullptr;
        ID3D11DeviceContext* rxContext = nullptr;
        HRESULT hr = createReceiverD3D11Device(rhi.get(), &rxDevice, &rxContext);
        QVERIFY(SUCCEEDED(hr) && rxDevice && rxContext);

        ID3D11Texture2D* openedTex = nullptr;
        hr = rxDevice->OpenSharedResource(sharedHandle, __uuidof(ID3D11Texture2D),
                                          reinterpret_cast<void**>(&openedTex));
        QVERIFY(SUCCEEDED(hr) && openedTex);

        D3D11_TEXTURE2D_DESC openedDesc{};
        openedTex->GetDesc(&openedDesc);
        QCOMPARE(openedDesc.Width, UINT(640));
        QCOMPARE(openedDesc.Height, UINT(360));
        QCOMPARE(openedDesc.Format, DXGI_FORMAT_R8G8B8A8_UNORM);

        D3D11_TEXTURE2D_DESC stagingDesc = openedDesc;
        stagingDesc.Usage = D3D11_USAGE_STAGING;
        stagingDesc.BindFlags = 0;
        stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        stagingDesc.MiscFlags = 0;

        ID3D11Texture2D* stagingTex = nullptr;
        hr = rxDevice->CreateTexture2D(&stagingDesc, nullptr, &stagingTex);
        QVERIFY(SUCCEEDED(hr) && stagingTex);

        rxContext->CopyResource(stagingTex, openedTex);
        ReleaseMutex(hAccessMutex);
        CloseHandle(hAccessMutex);

        D3D11_MAPPED_SUBRESOURCE mapped{};
        hr = rxContext->Map(stagingTex, 0, D3D11_MAP_READ, 0, &mapped);
        QVERIFY(SUCCEEDED(hr) && mapped.pData);

        const auto* base = static_cast<const uint8_t*>(mapped.pData);
        // Pixel (0, 0) must be transparent (0, 0, 0, 0)
        QCOMPARE(base[0], uint8_t(0));
        QCOMPARE(base[1], uint8_t(0));
        QCOMPARE(base[2], uint8_t(0));
        QCOMPARE(base[3], uint8_t(0));
        // Pixel (10, 10) in top-left D3D11 RGBA8 must be opaque green (R=0, G=255, B=0, A=255)
        const uint8_t* p10 = base + 10 * mapped.RowPitch + 10 * 4;
        QCOMPARE(p10[0], uint8_t(0));
        QCOMPARE(p10[1], uint8_t(255));
        QCOMPARE(p10[2], uint8_t(0));
        QCOMPARE(p10[3], uint8_t(255));

        rxContext->Unmap(stagingTex, 0);
        stagingTex->Release();
        openedTex->Release();
        rxContext->Release();
        rxDevice->Release();

        // Verify multi-sender SpoutSenderNames contiguous compaction on unregister
        auto sink2 = VirtualDisplayOutput::createPlatformSink();
        QVERIFY(sink2->initialize("OBS Test Stream 2", 640, 360));
        sink->shutdown();
        QVERIFY(!sink->isActive());

        HANDLE hNamesMap = OpenFileMappingA(FILE_MAP_READ, FALSE, "SpoutSenderNames");
        QVERIFY(hNamesMap != nullptr);
        auto* namesBuf = static_cast<const char*>(MapViewOfFile(hNamesMap, FILE_MAP_READ, 0, 0, 0));
        QVERIFY(namesBuf != nullptr);
        bool foundSecondContiguous = false;
        for (size_t i = 0; i < 64; ++i) {
            const char* slot = namesBuf + i * 256;
            if (slot[0] == '\0') break;
            if (std::strcmp(slot, "FOHMedia - OBS Test Stream 2") == 0) {
                foundSecondContiguous = true;
            }
            QVERIFY(std::strcmp(slot, "FOHMedia - OBS Test Stream") != 0);
        }
        QVERIFY(foundSecondContiguous);
        UnmapViewOfFile(namesBuf);
        CloseHandle(hNamesMap);

        // Verify QQuickRenderControl defaults to QRhi::D3D11 on Windows 11 and renders zero-copy into SpoutFrameSink
        {
            QQuickRenderControl rc;
            QQuickWindow rcWindow(&rc);
            rcWindow.setColor(QColor(0, 0, 0, 0));
            rcWindow.setGeometry(0, 0, 640, 360);
            QVERIFY(rc.initialize());
            QRhi* rcRhi = rc.rhi();
            QVERIFY(rcRhi != nullptr);
            QCOMPARE(rcRhi->backend(), QRhi::D3D11);

            std::unique_ptr<QRhiTexture> rcTex(rcRhi->newTexture(
                QRhiTexture::RGBA8, QSize(640, 360), 1,
                QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
            QVERIFY(rcTex->create());
            std::unique_ptr<QRhiRenderBuffer> rcDs(rcRhi->newRenderBuffer(
                QRhiRenderBuffer::DepthStencil, QSize(640, 360), 1));
            QVERIFY(rcDs->create());
            QRhiTextureRenderTargetDescription rtDesc(QRhiColorAttachment(rcTex.get()));
            rtDesc.setDepthStencilBuffer(rcDs.get());
            std::unique_ptr<QRhiTextureRenderTarget> rcRt(rcRhi->newTextureRenderTarget(rtDesc));
            std::unique_ptr<QRhiRenderPassDescriptor> rcRp(rcRt->newCompatibleRenderPassDescriptor());
            rcRt->setRenderPassDescriptor(rcRp.get());
            QVERIFY(rcRt->create());
            rcWindow.setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(rcRt.get()));

            QQmlEngine qmlEngine;
            QQmlComponent comp(&qmlEngine);
            comp.setData("import QtQuick\nRectangle { x: 10; y: 10; width: 20; height: 20; color: '#0000ff' }", QUrl());
            std::unique_ptr<QQuickItem> item(qobject_cast<QQuickItem*>(comp.create()));
            QVERIFY(item != nullptr);
            item->setParentItem(rcWindow.contentItem());

            rc.polishItems();
            rc.beginFrame();
            rc.sync();
            rc.render();
            rc.endFrame();

            auto rcSink = VirtualDisplayOutput::createPlatformSink();
            QVERIFY(rcSink->initialize("QQuickRC Test", 640, 360));
            rcSink->submitFrame(rcRhi, rcTex.get(), QImage());

            HANDLE hRcInfo = OpenFileMappingA(FILE_MAP_READ, FALSE, "FOHMedia - QQuickRC Test");
            QVERIFY(hRcInfo != nullptr);
            auto* rcInfo = static_cast<const TestSpoutSharedTextureInfo*>(
                MapViewOfFile(hRcInfo, FILE_MAP_READ, 0, 0, sizeof(TestSpoutSharedTextureInfo)));
            QVERIFY(rcInfo != nullptr);
            QCOMPARE(rcInfo->width, uint32_t(640));
            QCOMPARE(rcInfo->height, uint32_t(360));
            QCOMPARE(rcInfo->format, uint32_t(DXGI_FORMAT_R8G8B8A8_UNORM));
            QVERIFY(rcInfo->shareHandle != 0);
            HANDLE rcHandle = reinterpret_cast<HANDLE>(static_cast<uintptr_t>(rcInfo->shareHandle));
            UnmapViewOfFile(rcInfo);
            CloseHandle(hRcInfo);

            ID3D11Device* verifyDev = nullptr;
            ID3D11DeviceContext* verifyCtx = nullptr;
            QVERIFY(SUCCEEDED(createReceiverD3D11Device(rcRhi, &verifyDev, &verifyCtx)));
            ID3D11Texture2D* verifyShared = nullptr;
            QVERIFY(SUCCEEDED(verifyDev->OpenSharedResource(
                rcHandle, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&verifyShared))));
            D3D11_TEXTURE2D_DESC vDesc{};
            verifyShared->GetDesc(&vDesc);
            vDesc.Usage = D3D11_USAGE_STAGING;
            vDesc.BindFlags = 0;
            vDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            vDesc.MiscFlags = 0;
            ID3D11Texture2D* verifyStage = nullptr;
            QVERIFY(SUCCEEDED(verifyDev->CreateTexture2D(&vDesc, nullptr, &verifyStage)));
            verifyCtx->CopyResource(verifyStage, verifyShared);
            D3D11_MAPPED_SUBRESOURCE vMap{};
            QVERIFY(SUCCEEDED(verifyCtx->Map(verifyStage, 0, D3D11_MAP_READ, 0, &vMap)));
            const auto* vBase = static_cast<const uint8_t*>(vMap.pData);
            // Corner (0,0) transparent
            QCOMPARE(vBase[0], uint8_t(0));
            QCOMPARE(vBase[1], uint8_t(0));
            QCOMPARE(vBase[2], uint8_t(0));
            QCOMPARE(vBase[3], uint8_t(0));
            // Rectangle at (15,15) is opaque blue (R=0, G=0, B=255, A=255)
            const uint8_t* p15 = vBase + 15 * vMap.RowPitch + 15 * 4;
            QCOMPARE(p15[0], uint8_t(0));
            QCOMPARE(p15[1], uint8_t(0));
            QCOMPARE(p15[2], uint8_t(255));
            QCOMPARE(p15[3], uint8_t(255));
            verifyCtx->Unmap(verifyStage, 0);
            verifyStage->Release();
            verifyShared->Release();
            verifyCtx->Release();
            verifyDev->Release();

            rcSink->shutdown();
            item.reset();
        }

        sink2->shutdown();
#endif

        sink->shutdown();
        QVERIFY(!sink->isActive());

        // Test DisplayEngine starting with a Virtual Display (OBS) screen
        ScreenModel screenModel;
        screenModel.addScreen("OBS Lower Third");
        screenModel.updateScreen(0, "OBS Lower Third", ScreenConfig::VirtualObsDisplay, 640, 360, false, true, false, false);

        DisplayOptions opts;
        opts.audienceDelayMs = 0;
        DisplayEngine engine(opts);
        engine.setScreenModel(&screenModel);

        SlideData slide1;
        slide1.componentName = "Verse 1";
        slide1.lines = QStringList{"Virtual OBS Line 1", "Virtual OBS Line 2"};
        engine.setSlidesContent({slide1});

        // Verify platform sink works cleanly through start/stop lifecycle
        engine.start();
        QVERIFY(engine.isRunning());
        engine.stop();
        QVERIFY(!engine.isRunning());
    }

    void testAppContextFormatShortcut() {
        AppContext ctx;
        QCOMPARE(ctx.formatShortcut(""), QString());
        QCOMPARE(ctx.formatShortcut("Ctrl+N"), QKeySequence("Ctrl+N").toString(QKeySequence::NativeText));
        QCOMPARE(ctx.formatShortcut("Ctrl+Alt+R"), QKeySequence("Ctrl+Alt+R").toString(QKeySequence::NativeText));
    }

    void testShowViewModelSelectNextAndPreviousDeckAcrossServices() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString tempPath = tempDir.path();

        // Create Show 1 (2 decks)
        Show show1("Service 1");
        show1.setSourceFile(tempPath + "/Service1.fohs");
        SlideDeck* s1d1 = show1.appendDeck("S1 Deck 1");
        s1d1->setSourceFile(tempPath + "/S1_Deck1.fohd");
        SlideDeck* s1d2 = show1.appendDeck("S1 Deck 2");
        s1d2->setSourceFile(tempPath + "/S1_Deck2.fohd");
        ShowSerializer::saveShowToFile(&show1);

        // Create Show 2 (empty, 0 decks)
        Show show2("Service 2 Empty");
        show2.setSourceFile(tempPath + "/Service2.fohs");
        ShowSerializer::saveShowToFile(&show2);

        // Create Show 3 (2 decks)
        Show show3("Service 3");
        show3.setSourceFile(tempPath + "/Service3.fohs");
        SlideDeck* s3d1 = show3.appendDeck("S3 Deck 1");
        s3d1->setSourceFile(tempPath + "/S3_Deck1.fohd");
        SlideDeck* s3d2 = show3.appendDeck("S3 Deck 2");
        s3d2->setSourceFile(tempPath + "/S3_Deck2.fohd");
        ShowSerializer::saveShowToFile(&show3);

        ShowViewModel vm(nullptr);
        vm.loadShow(tempPath + "/Service1.fohs");
        vm.loadShow(tempPath + "/Service2.fohs");
        vm.loadShow(tempPath + "/Service3.fohs");

        // Flat layout: [0: S1 Deck 1, 1: S1 Deck 2, 2: Service 2 placeholder, 3: S3 Deck 1, 4: S3 Deck 2]
        QCOMPARE(vm.rowCount(), 5);
        vm.setActiveIndex(0);
        QCOMPARE(vm.activeDeck()->name(), QString("S1 Deck 1"));

        // Stepping up at first deck clamps
        vm.selectPreviousDeck();
        QCOMPARE(vm.activeIndex(), 0);

        // Step down through Service 1 -> skips empty Service 2 -> Service 3
        vm.selectNextDeck();
        QCOMPARE(vm.activeIndex(), 1);
        QCOMPARE(vm.activeDeck()->name(), QString("S1 Deck 2"));

        vm.selectNextDeck();
        QCOMPARE(vm.activeIndex(), 3);
        QCOMPARE(vm.activeDeck()->name(), QString("S3 Deck 1"));

        vm.selectNextDeck();
        QCOMPARE(vm.activeIndex(), 4);
        QCOMPARE(vm.activeDeck()->name(), QString("S3 Deck 2"));

        // Stepping down at last deck clamps
        vm.selectNextDeck();
        QCOMPARE(vm.activeIndex(), 4);

        // Step back up through Service 3 -> skips empty Service 2 -> Service 1
        vm.selectPreviousDeck();
        QCOMPARE(vm.activeIndex(), 3);
        QCOMPARE(vm.activeDeck()->name(), QString("S3 Deck 1"));

        vm.selectPreviousDeck();
        QCOMPARE(vm.activeIndex(), 1);
        QCOMPARE(vm.activeDeck()->name(), QString("S1 Deck 2"));

        vm.selectPreviousDeck();
        QCOMPARE(vm.activeIndex(), 0);
        QCOMPARE(vm.activeDeck()->name(), QString("S1 Deck 1"));
    }

    void testCastMessageCodecRoundTripAndFraming() {
        // 1. UTF-8 string payload round-trip
        CastMessage msg;
        msg.sourceId = "sender-0";
        msg.destinationId = "receiver-0";
        msg.namespaceName = "urn:x-cast:org.fohmedia.stage";
        msg.payloadType = CastMessage::PayloadType::String;
        msg.payloadUtf8 = R"({"type":"state","slideText":"Joy to the world"})";

        const QByteArray framed1 = CastMessageCodec::framePacket(msg);
        QVERIFY(framed1.size() > 4);

        // 2. Binary payload round-trip
        CastMessage binMsg;
        binMsg.sourceId = "sender-1";
        binMsg.destinationId = "transport-99";
        binMsg.namespaceName = "urn:x-cast:com.google.cast.tp.deviceauth";
        binMsg.payloadType = CastMessage::PayloadType::Binary;
        binMsg.payloadBinary = QByteArray("\x01\x02\x00\xFF\x7F", 5);
        const QByteArray framed2 = CastMessageCodec::framePacket(binMsg);

        // Feed partial bytes, then remaining bytes + second packet back-to-back
        QByteArray stream;
        CastMessage decoded;
        QString err;

        stream.append(framed1.left(3));
        QVERIFY(!CastMessageCodec::tryUnframePacket(stream, decoded, &err));
        QVERIFY(err.isEmpty());

        stream.append(framed1.mid(3, 5));
        QVERIFY(!CastMessageCodec::tryUnframePacket(stream, decoded, &err));
        QVERIFY(err.isEmpty());

        stream.append(framed1.mid(8));
        stream.append(framed2);

        QVERIFY(CastMessageCodec::tryUnframePacket(stream, decoded, &err));
        QVERIFY(err.isEmpty());
        QCOMPARE(decoded.sourceId, msg.sourceId);
        QCOMPARE(decoded.destinationId, msg.destinationId);
        QCOMPARE(decoded.namespaceName, msg.namespaceName);
        QCOMPARE(decoded.payloadType, CastMessage::PayloadType::String);
        QCOMPARE(decoded.payloadUtf8, msg.payloadUtf8);

        QVERIFY(CastMessageCodec::tryUnframePacket(stream, decoded, &err));
        QVERIFY(err.isEmpty());
        QCOMPARE(decoded.payloadType, CastMessage::PayloadType::Binary);
        QCOMPARE(decoded.payloadBinary, binMsg.payloadBinary);
        QVERIFY(stream.isEmpty());

        // 3. Invalid zero-length frame must report error
        QByteArray badFrame(4, '\0');
        QVERIFY(!CastMessageCodec::tryUnframePacket(badFrame, decoded, &err));
        QVERIFY(!err.isEmpty());
    }

    void testChromecastMdnsPacketParser() {
        auto appendLabels = [](QByteArray& pkt, const QStringList& labels) {
            for (const QString& l : labels) {
                QByteArray u = l.toUtf8();
                pkt.append(static_cast<char>(u.size()));
                pkt.append(u);
            }
            pkt.append('\0');
        };
        auto appendU16 = [](QByteArray& pkt, quint16 v) {
            char b[2];
            qToBigEndian<quint16>(v, reinterpret_cast<uchar*>(b));
            pkt.append(b, 2);
        };
        auto appendU32 = [](QByteArray& pkt, quint32 v) {
            char b[4];
            qToBigEndian<quint32>(v, reinterpret_cast<uchar*>(b));
            pkt.append(b, 4);
        };

        // Packet 1: Response with PTR + SRV + TXT (without A record yet)
        QByteArray pkt1;
        appendU16(pkt1, 0);      // ID
        appendU16(pkt1, 0x8400); // Flags: QR=1, AA=1
        appendU16(pkt1, 0);      // QDCOUNT
        appendU16(pkt1, 3);      // ANCOUNT: PTR, SRV, TXT
        appendU16(pkt1, 0);      // NSCOUNT
        appendU16(pkt1, 0);      // ARCOUNT

        // RR 1: PTR _googlecast._tcp.local -> StageLeft._googlecast._tcp.local
        const quint16 serviceNameOffset = static_cast<quint16>(pkt1.size());
        appendLabels(pkt1, {"_googlecast", "_tcp", "local"});
        appendU16(pkt1, 12); // PTR
        appendU16(pkt1, 1);  // IN
        appendU32(pkt1, 120);
        QByteArray ptrRdata;
        ptrRdata.append(static_cast<char>(9));
        ptrRdata.append("StageLeft");
        // Pointer compression back to _googlecast._tcp.local
        appendU16(ptrRdata, static_cast<quint16>(0xC000 | serviceNameOffset));
        appendU16(pkt1, static_cast<quint16>(ptrRdata.size()));
        const quint16 instanceNameOffset = static_cast<quint16>(pkt1.size());
        pkt1.append(ptrRdata);

        // RR 2: SRV StageLeft._googlecast._tcp.local -> stage-left.local:8009
        appendU16(pkt1, static_cast<quint16>(0xC000 | instanceNameOffset));
        appendU16(pkt1, 33); // SRV
        appendU16(pkt1, 1);
        appendU32(pkt1, 120);
        QByteArray srvRdata;
        appendU16(srvRdata, 0);    // priority
        appendU16(srvRdata, 0);    // weight
        appendU16(srvRdata, 8009); // port
        appendLabels(srvRdata, {"stage-left", "local"});
        appendU16(pkt1, static_cast<quint16>(srvRdata.size()));
        pkt1.append(srvRdata);

        // RR 3: TXT StageLeft._googlecast._tcp.local (id, fn, md)
        appendU16(pkt1, static_cast<quint16>(0xC000 | instanceNameOffset));
        appendU16(pkt1, 16); // TXT
        appendU16(pkt1, 1);
        appendU32(pkt1, 120);
        QByteArray txtRdata;
        for (const QByteArray& kv : {QByteArray("id=cc-uuid-1234"),
                                     QByteArray("fn=Stage Left TV"),
                                     QByteArray("md=Google TV Streamer")}) {
            txtRdata.append(static_cast<char>(kv.size()));
            txtRdata.append(kv);
        }
        appendU16(pkt1, static_cast<quint16>(txtRdata.size()));
        pkt1.append(txtRdata);

        // Packet 2: A record resolving stage-left.local -> 192.168.1.45
        QByteArray pkt2;
        appendU16(pkt2, 0);
        appendU16(pkt2, 0x8400);
        appendU16(pkt2, 0);
        appendU16(pkt2, 1);
        appendU16(pkt2, 0);
        appendU16(pkt2, 0);
        appendLabels(pkt2, {"stage-left", "local"});
        appendU16(pkt2, 1); // A
        appendU16(pkt2, 1);
        appendU32(pkt2, 120);
        appendU16(pkt2, 4);
        pkt2.append(static_cast<char>(192));
        pkt2.append(static_cast<char>(168));
        pkt2.append(static_cast<char>(1));
        pkt2.append(static_cast<char>(45));

        ChromecastDiscovery discovery;
        discovery.processDatagram(pkt1);
        QCOMPARE(discovery.rowCount(), 0); // Waiting for A record

        discovery.processDatagram(pkt2);
        QCOMPARE(discovery.rowCount(), 1);
        const QVariantMap dev = discovery.deviceAt(0);
        QCOMPARE(dev["id"].toString(), QString("cc-uuid-1234"));
        QCOMPARE(dev["name"].toString(), QString("Stage Left TV"));
        QCOMPARE(dev["model"].toString(), QString("Google TV Streamer"));
        QCOMPARE(dev["host"].toString(), QString("192.168.1.45"));
        QCOMPARE(dev["port"].toInt(), 8009);
        QVERIFY(discovery.data(discovery.index(0, 0), ChromecastDiscovery::DisplayLabelRole)
                    .toString().contains("Stage Left TV"));
        QCOMPARE(discovery.data(discovery.index(0, 0), Qt::DisplayRole).toString(),
                 discovery.data(discovery.index(0, 0), ChromecastDiscovery::DisplayLabelRole).toString());
        QCOMPARE(discovery.displayLabels(), QStringList{"Stage Left TV (Google TV Streamer - 192.168.1.45)"});
    }

    void testChromecastScreenModelAndSerialization() {
        ScreenModel model;
        model.addScreen("Stage Cast");
        model.updateScreen(0, "Stage Cast", ScreenConfig::ChromecastDisplay, 1920, 1080, false, true, false, false);

        QVERIFY(model.addChromecastTarget(0, "cc-1", "Stage Left", "192.168.1.45", 8009, false));
        QVERIFY(model.addChromecastTarget(0, "", "Stage Right", "192.168.1.46", 8009, true));
        // Duplicate host:port must not add a third row
        QVERIFY(!model.addChromecastTarget(0, "cc-dup", "Stage Left Renamed", "192.168.1.45", 8009, false));

        QList<ScreenConfig> screens = model.screens();
        QCOMPARE(screens.size(), 1);
        QVERIFY(screens[0].isChromecastDisplay());
        QCOMPARE(screens[0].chromecastTargets.size(), 2);
        QCOMPARE(screens[0].chromecastTargets[0].name, QString("Stage Left Renamed"));
        QCOMPARE(screens[0].chromecastTargets[1].isManual, true);

        // JSON round-trip
        const QJsonObject json = screens[0].toJson();
        const ScreenConfig loaded = ScreenConfig::fromJson(json);
        QVERIFY(loaded.isChromecastDisplay());
        QCOMPARE(loaded.chromecastTargets.size(), 2);
        QCOMPARE(loaded.chromecastTargets[0].host, QString("192.168.1.45"));
        QCOMPARE(loaded.chromecastTargets[1].host, QString("192.168.1.46"));
        QCOMPARE(loaded.chromecastTargets[1].port, static_cast<quint16>(8009));

        model.removeChromecastTarget(0, 0);
        QCOMPARE(model.screens()[0].chromecastTargets.size(), 1);
        QCOMPARE(model.screens()[0].chromecastTargets[0].host, QString("192.168.1.46"));
    }

    void testFontFileResolverAndChunking() {
        FontFileResolver resolver;
        // Resolve a standard system font (or bundled Bebas Neue if resource is available)
        ResolvedFont font = resolver.resolveFont("DejaVu Sans", false, false);
        if (!font.valid) {
            font = resolver.resolveFont("Arial", false, false);
        }
        if (!font.valid) {
            font = resolver.resolveFont("Sans", false, false);
        }
        QVERIFY2(font.valid, "Expected FontFileResolver to resolve at least one system TTF/OTF font");
        QVERIFY(!font.rawBytes.isEmpty());

        const QStringList chunks = FontFileResolver::chunkFontBase64(font.rawBytes, 40000);
        QVERIFY(!chunks.isEmpty());
        QByteArray reconstructedB64;
        for (const QString& c : chunks) {
            QVERIFY(c.size() <= 40000);
            reconstructedB64.append(c.toLatin1());
        }
        QCOMPARE(QByteArray::fromBase64(reconstructedB64), font.rawBytes);
    }

    void testTimerManagerChromecastSnapshotAndSignals() {
        TimerManager tm;
        int stateSignals = 0;
        QObject::connect(&tm, &TimerManager::timerStateChanged, [&]() { ++stateSignals; });

        tm.addTimer("Wall Clock", TimerManager::Clock, 0, QDateTime::currentDateTime());
        tm.addTimer("Sermon", TimerManager::CountdownDuration, 120000, QDateTime::currentDateTime());
        QCOMPARE(stateSignals, 2);

        const QString clockId = tm.data(tm.index(0), TimerManager::IdRole).toString();
        const QString sermonId = tm.data(tm.index(1), TimerManager::IdRole).toString();

        tm.updateClock(clockId, "Wall Clock", "UTC", true, false, "HH:mm:ss");
        QCOMPARE(stateSignals, 3);

        tm.startTimer(sermonId);
        QCOMPARE(stateSignals, 4);

        const int beforeTicks = stateSignals;
        QTest::qWait(250); // Allow internal 100ms tick() timer to run
        QCOMPARE(stateSignals, beforeTicks); // Normal ticks MUST NOT emit timerStateChanged()

        const QJsonArray snap = tm.toChromecastTimersJson();
        QCOMPARE(snap.size(), 2);
        const QJsonObject clockObj = snap[0].toObject();
        QCOMPARE(clockObj["type"].toString(), QString("clock"));
        QCOMPARE(clockObj["timezone"].toString(), QString("UTC"));
        QCOMPARE(clockObj["utcOffsetSec"].toInt(), 0);
        QCOMPARE(clockObj["formatString"].toString(), QString("HH:mm:ss"));

        const QJsonObject sermonObj = snap[1].toObject();
        QCOMPARE(sermonObj["type"].toString(), QString("countdownDuration"));
        QCOMPARE(sermonObj["state"].toString(), QString("running"));
        QVERIFY(sermonObj["endEpochMs"].toDouble() > 0.0);

        tm.stopTimer(sermonId);
        QCOMPARE(stateSignals, 5);
        tm.resetTimer(sermonId);
        QCOMPARE(stateSignals, 6);
    }

    void testCastV2ClientLoopbackHandshakeAndMultiChromecastEngine() {
        if (!QSslSocket::supportsSsl()) {
            QSKIP("QSslSocket TLS support unavailable in this Qt build");
        }

        // Generate an ephemeral self-signed localhost TLS cert/key for loopback mock Chromecast servers
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString certPath = tempDir.filePath("mock_cast.crt");
        const QString keyPath = tempDir.filePath("mock_cast.key");

        QProcess openssl;
        openssl.start("openssl", {
            "req", "-x509", "-newkey", "rsa:2048", "-nodes",
            "-keyout", keyPath, "-out", certPath,
            "-days", "1", "-subj", "/CN=localhost"
        });
        if (!openssl.waitForFinished(10000) || openssl.exitCode() != 0) {
            QSKIP("openssl CLI unavailable to generate ephemeral self-signed test cert");
        }

        QFile certFile(certPath);
        QFile keyFile(keyPath);
        QVERIFY(certFile.open(QIODevice::ReadOnly));
        QVERIFY(keyFile.open(QIODevice::ReadOnly));
        const QSslCertificate cert(&certFile, QSsl::Pem);
        const QSslKey key(&keyFile, QSsl::Rsa, QSsl::Pem);
        QVERIFY(!cert.isNull());
        QVERIFY(!key.isNull());

        class MockChromecastServer : public QTcpServer {
        public:
            QSslCertificate cert;
            QSslKey key;
            QString expectedAppId;
            QString transportId = "transport-mock-1";
            QString sessionId = "session-mock-1";
            bool launched = false;
            int launchCount = 0;
            bool stopped = false;
            int timeSyncCount = 0;
            bool receivedAnchor = false;
            QPointer<QSslSocket> lastSocket;
            QString lastSenderId;
            QList<QJsonObject> layoutMessages;
            QList<QJsonObject> stateMessages;
            QList<QJsonObject> identifyMessages;
            QSet<QString> receivedMediaIds;

            void simulateScreensaverTakeover() {
                if (!lastSocket || lastSenderId.isEmpty()) return;
                CastMessage out;
                out.sourceId = "receiver-0";
                out.destinationId = lastSenderId;
                out.namespaceName = CastV2Client::kReceiverNamespace;
                out.payloadType = CastMessage::PayloadType::String;
                QJsonObject payload{
                    {"type", "RECEIVER_STATUS"},
                    {"requestId", 0},
                    {"status", QJsonObject{{"applications", QJsonArray()}}}
                };
                out.payloadUtf8 = QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact));
                lastSocket->write(CastMessageCodec::framePacket(out));
            }

            MockChromecastServer(const QSslCertificate& c, const QSslKey& k, const QString& appId, QObject* parent = nullptr)
                : QTcpServer(parent), cert(c), key(k), expectedAppId(appId) {}

        protected:
            void incomingConnection(qintptr socketDescriptor) override {
                auto* sock = new QSslSocket(this);
                if (!sock->setSocketDescriptor(socketDescriptor)) {
                    sock->deleteLater();
                    return;
                }
                sock->setLocalCertificate(cert);
                sock->setPrivateKey(key);
                lastSocket = sock;
                auto* buf = new QByteArray();

                QObject::connect(sock, &QIODevice::readyRead, sock, [this, sock, buf]() {
                    buf->append(sock->readAll());
                    CastMessage msg;
                    QString err;
                    while (CastMessageCodec::tryUnframePacket(*buf, msg, &err)) {
                        lastSenderId = msg.sourceId;
                        const QJsonObject obj = QJsonDocument::fromJson(msg.payloadUtf8.toUtf8()).object();
                        const QString type = obj["type"].toString();

                        auto reply = [&](const QString& src, const QString& ns, const QJsonObject& payload) {
                            CastMessage out;
                            out.sourceId = src;
                            out.destinationId = msg.sourceId;
                            out.namespaceName = ns;
                            out.payloadType = CastMessage::PayloadType::String;
                            out.payloadUtf8 = QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact));
                            sock->write(CastMessageCodec::framePacket(out));
                        };

                        if (msg.namespaceName == CastV2Client::kHeartbeatNamespace && type == "PING") {
                            reply("receiver-0", CastV2Client::kHeartbeatNamespace, {{"type", "PONG"}});
                        } else if (msg.namespaceName == CastV2Client::kReceiverNamespace) {
                            if (type == "GET_STATUS") {
                                reply("receiver-0", CastV2Client::kReceiverNamespace, {
                                    {"type", "RECEIVER_STATUS"},
                                    {"requestId", obj["requestId"]},
                                    {"status", QJsonObject{{"applications", QJsonArray()}}}
                                });
                            } else if (type == "LAUNCH" && obj["appId"].toString() == expectedAppId) {
                                launched = true;
                                ++launchCount;
                                transportId = QString("transport-mock-%1").arg(launchCount);
                                sessionId = QString("session-mock-%1").arg(launchCount);
                                QJsonObject app{
                                    {"appId", expectedAppId},
                                    {"transportId", transportId},
                                    {"sessionId", sessionId}
                                };
                                reply("receiver-0", CastV2Client::kReceiverNamespace, {
                                    {"type", "RECEIVER_STATUS"},
                                    {"requestId", obj["requestId"]},
                                    {"status", QJsonObject{{"applications", QJsonArray{app}}}}
                                });
                            } else if (type == "STOP") {
                                stopped = true;
                            }
                        } else if (msg.namespaceName == CastV2Client::kConnectionNamespace &&
                                   type == "CONNECT" && msg.destinationId == transportId) {
                            reply(transportId, CastV2Client::kStageNamespace, {
                                {"type", "hello"},
                                {"version", 1},
                                {"supportsChunkAck", true},
                                {"bundledFonts", QJsonArray{"Bebas Neue"}}
                            });
                        } else if (msg.namespaceName == CastV2Client::kStageNamespace) {
                            if (type == "time_sync") {
                                ++timeSyncCount;
                                reply(transportId, CastV2Client::kStageNamespace, {
                                    {"type", "time_sync_ack"},
                                    {"seq", obj["seq"]},
                                    {"t0", obj["t0"]},
                                    {"castPerfMs", 1234.5 + timeSyncCount * 50.0}
                                });
                            } else if (type == "clock_anchor") {
                                receivedAnchor = true;
                            } else if (type == "layout") {
                                layoutMessages.append(obj);
                            } else if (type == "state") {
                                stateMessages.append(obj);
                            } else if (type == "identify") {
                                identifyMessages.append(obj);
                            } else if (type == "media_chunk" || type == "font_chunk") {
                                if (type == "media_chunk") {
                                    receivedMediaIds.insert(obj["mediaId"].toString());
                                }
                                reply(transportId, CastV2Client::kStageNamespace, {
                                    {"type", "chunk_ack"},
                                    {"count", 1}
                                });
                            }
                        }
                    }
                });

                QObject::connect(sock, &QAbstractSocket::disconnected, sock, [sock, buf]() {
                    delete buf;
                    sock->deleteLater();
                });

                sock->startServerEncryption();
            }
        };

        const QString testAppId = "TESTAPP1";
        MockChromecastServer mock1(cert, key, testAppId);
        MockChromecastServer mock2(cert, key, testAppId);
        QVERIFY(mock1.listen(QHostAddress::LocalHost, 0));
        QVERIFY(mock2.listen(QHostAddress::LocalHost, 0));

        // Configure 1 logical Chromecast screen with 2 target devices (1-to-many fan-out)
        ScreenModel screenModel;
        screenModel.addScreen("Stage");
        screenModel.updateScreen(0, "Stage", ScreenConfig::ChromecastDisplay, 1920, 1080, false, true, false, false);
        QVERIFY(screenModel.addChromecastTarget(0, "m1", "Stage Left", "127.0.0.1", mock1.serverPort(), true));
        QVERIFY(screenModel.addChromecastTarget(0, "m2", "Stage Right", "127.0.0.1", mock2.serverPort(), true));

        SettingsManager settings;
        QCOMPARE(settings.chromecastAppId(), QString("059248BC"));
        settings.loadSettings();
        const QString prevAppId = settings.chromecastAppId();
        const bool prevStopOnEnd = settings.chromecastStopOnEnd();
        settings.setChromecastAppId(testAppId);
        settings.setChromecastStopOnEnd(true);

        TimerManager timerManager;
        timerManager.addTimer("Wall", TimerManager::Clock, 0, QDateTime::currentDateTime());

        ChromecastManager ccManager;
        ccManager.setSettingsManager(&settings);

        DisplayOptions opts;
        opts.audienceDelayMs = 273; // Verify Chromecast ignores audienceDelayMs (0 ms instant update)
        DisplayEngine engine(opts);
        engine.setScreenModel(&screenModel);
        engine.setChromecastManager(&ccManager);
        engine.setTimerManager(&timerManager);
        engine.setSettingsManager(&settings);
        engine.setComponentColorResolver([](const QString&, const QColor&) { return QColor("#0072C6"); });

        SlideData s1;
        s1.componentName = "Verse 1";
        s1.groupSlideIndex = 0;
        s1.groupSlideCount = 2;
        s1.lines = {"Line One", "Line Two"};
        SlideData s2;
        s2.componentName = "Verse 1";
        s2.groupSlideIndex = 1;
        s2.groupSlideCount = 2;
        s2.lines = {"Line Three"};
        engine.setSlidesContent({s1, s2});

        engine.start();
        QVERIFY(engine.isRunning());
        QCOMPARE(engine.activeChromecastOutputCount(), 1);

        // Wait for both loopback mock Chromecasts to finish TLS + LAUNCH + 3-sample clock sync + layout + state
        QTRY_VERIFY_WITH_TIMEOUT(
            mock1.receivedAnchor && mock2.receivedAnchor &&
            !mock1.layoutMessages.isEmpty() && !mock2.layoutMessages.isEmpty() &&
            !mock1.stateMessages.isEmpty() && !mock2.stateMessages.isEmpty(),
            5000);

        QVERIFY(mock1.launched);
        QVERIFY(mock2.launched);
        QCOMPARE(mock1.timeSyncCount, 3);
        QCOMPARE(mock2.timeSyncCount, 3);
        QCOMPARE(mock1.stateMessages.last()["slideText"].toString(), QString("Line One\nLine Two"));
        QCOMPARE(mock2.stateMessages.last()["nextSlideText"].toString(), QString("Line Three"));
        QCOMPARE(mock1.stateMessages.last()["timers"].toArray().size(), 1);

        // Advance slide -> BOTH Chromecasts must receive instant (0 ms, << 273 ms) state updates
        const int count1Before = static_cast<int>(mock1.stateMessages.size());
        const int count2Before = static_cast<int>(mock2.stateMessages.size());
        engine.advanceSlides(1);

        QTRY_VERIFY_WITH_TIMEOUT(
            mock1.stateMessages.size() > count1Before && mock2.stateMessages.size() > count2Before,
            150);
        QCOMPARE(mock1.stateMessages.last()["slideText"].toString(), QString("Line Three"));
        QCOMPARE(mock2.stateMessages.last()["slideText"].toString(), QString("Line Three"));

        // Identify device #1
        ccManager.identifyDevice("Stage", "Stage Left", "127.0.0.1", mock1.serverPort());
        QTRY_VERIFY_WITH_TIMEOUT(!mock1.identifyMessages.isEmpty(), 1000);
        QCOMPARE(mock1.identifyMessages.last()["screenName"].toString(), QString("Stage"));

        // Simulate TV screensaver / Backdrop kicking our app out -> CastV2Client must auto-relaunch & restore state
        const int layoutsBeforeTakeover = static_cast<int>(mock1.layoutMessages.size());
        const int statesBeforeTakeover = static_cast<int>(mock1.stateMessages.size());
        mock1.simulateScreensaverTakeover();
        QTRY_VERIFY_WITH_TIMEOUT(
            mock1.launchCount == 2 &&
            mock1.layoutMessages.size() > layoutsBeforeTakeover &&
            mock1.stateMessages.size() > statesBeforeTakeover,
            3000);
        QCOMPARE(mock1.stateMessages.last()["slideText"].toString(), QString("Line Three"));

        // Verify cross-deck Show prefetch: while presenting Deck 0 (lyrics), an upcoming Media Deck's
        // foreground video in Deck 1 is prefetched onto Chromecasts BEFORE switching to Deck 1!
        {
            Library::ensureDirectories();
            Library::ensureDefaultImageLayout();

            const QString upcomingVidName = QStringLiteral("__upcoming_deck_prefetch_vid.mp4");
            const QString upcomingVidPath = QDir(Library::mediaDir()).filePath(upcomingVidName);
            const auto cleanupVid = qScopeGuard([&]() { QFile::remove(upcomingVidPath); });
            {
                QFile vf(upcomingVidPath);
                QVERIFY(vf.open(QIODevice::WriteOnly));
                // Valid minimal Cast-native MP4 payload (< 48 MiB -> 0ms direct passthrough)
                vf.write(QByteArrayLiteral("\x00\x00\x00\x18""ftypmp42\x00\x00\x00\x00mp42isom"));
                vf.write(QByteArray(1024, '\0'));
            }

            Show crossShow;
            crossShow.setName(QStringLiteral("Prefetch Service"));
            SlideDeck* lyricsDeck = crossShow.appendDeck(QStringLiteral("Song 1"));
            {
                QMap<QString, QList<SlideData>> comps;
                SlideData ls;
                ls.lines = {QStringLiteral("Sing along")};
                comps.insert(QStringLiteral("Verse 1"), {ls});
                lyricsDeck->setComponents(comps);
                lyricsDeck->setComponentOrder({QStringLiteral("Verse 1")});
                lyricsDeck->appendArrangement(QStringLiteral("Default"))->setSequence({QStringLiteral("Verse 1")});
                lyricsDeck->setActiveArrangement(QStringLiteral("Default"));
            }
            SlideDeck* mediaDeck = crossShow.appendDeck(QStringLiteral("Media Deck"));
            {
                QMap<QString, QList<SlideData>> comps;
                SlideData intro;
                intro.lines = {QString()};
                SlideData vidSlide;
                vidSlide.lines = {QString()};
                vidSlide.foregroundImage = upcomingVidName;
                comps.insert(QStringLiteral("Intro"), {intro});
                comps.insert(QStringLiteral("Images"), {vidSlide});
                mediaDeck->setComponents(comps);
                mediaDeck->setComponentOrder({QStringLiteral("Intro"), QStringLiteral("Images")});
                mediaDeck->appendArrangement(QStringLiteral("Master"))->setSequence({QStringLiteral("Intro"), QStringLiteral("Images")});
                mediaDeck->setActiveArrangement(QStringLiteral("Master"));
            }
            crossShow.setDeckLayoutForScreen(0, QStringLiteral("Stage"), QStringLiteral("StageDefault"));
            crossShow.setDeckLayoutForScreen(1, QStringLiteral("Stage"), QStringLiteral("ImageDefault"));

            ShowViewModel crossShowVm(&crossShow);
            SlideDeckViewModel crossDeckVm(crossShowVm.activeDeck());
            engine.setShowViewModel(&crossShowVm);
            crossShowVm.setActiveIndex(0);
            crossDeckVm.setDisplayLayouts(crossShowVm.activeDeckDisplayLayouts(), false);
            crossDeckVm.setDeck(crossShowVm.activeDeck());
            engine.setSlidesContent(crossDeckVm.toSlideDataList());

            QTRY_VERIFY_WITH_TIMEOUT(
                mock1.receivedMediaIds.contains(upcomingVidName) &&
                mock2.receivedMediaIds.contains(upcomingVidName),
                3000);
            engine.setShowViewModel(nullptr);
        }

        // Stop presentation -> both Chromecasts receive STOP
        engine.stop();
        QTRY_VERIFY_WITH_TIMEOUT(mock1.stopped && mock2.stopped, 2000);

        // Restore user's settings
        settings.setChromecastAppId(prevAppId);
        settings.setChromecastStopOnEnd(prevStopOnEnd);
    }

    void testWebDisplayScreenModelAndWebStageServerHttpAndWebSocket() {
        // 1. Verify RFC 6455 Sec-WebSocket-Accept vector from RFC 6455 Section 1.3
        QCOMPARE(WebStageServer::computeWebSocketAcceptKey("dGhlIHNhbXBsZSBub25jZQ=="),
                 QByteArray("s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));

        // 2. Verify ScreenModel WebDisplay (-5) + webMirrorEnabled serialization round-trip
        ScreenModel screenModel;
        screenModel.addScreen("Web Stage");
        screenModel.updateScreen(0, "Web Stage", ScreenConfig::WebDisplay, 1920, 1080, false, true, false, false);
        screenModel.addScreen("Drums");
        screenModel.updateScreen(1, "Drums", ScreenConfig::ChromecastDisplay, 1920, 1080, false, true, false, false);
        QVERIFY(screenModel.setData(screenModel.index(1, 0), true, ScreenModel::WebMirrorEnabledRole));

        const ScreenConfig loadedWeb = ScreenConfig::fromJson(screenModel.screens()[0].toJson());
        QVERIFY(loadedWeb.isWebDisplay());
        QVERIFY(loadedWeb.servesWebViewers());

        const ScreenConfig loadedMirror = ScreenConfig::fromJson(screenModel.screens()[1].toJson());
        QVERIFY(loadedMirror.isChromecastDisplay());
        QVERIFY(loadedMirror.webMirrorEnabled);
        QVERIFY(loadedMirror.servesWebViewers());

        // 3. Start WebStageServer on ephemeral loopback port
        WebStageServer server;
        server.setEnabledScreenNames({"Web Stage", "Drums"});
        QVERIFY(server.start(0));
        QVERIFY(server.isListening());
        const quint16 port = static_cast<quint16>(server.port());
        QVERIFY(port > 0);

        // 4. Verify HTTP GET /api/screens returns enabled screens JSON
        {
            QTcpSocket httpSock;
            httpSock.connectToHost(QHostAddress::LocalHost, port);
            QVERIFY(httpSock.waitForConnected(2000));
            httpSock.write("GET /api/screens HTTP/1.1\r\nHost: localhost\r\n\r\n");
            httpSock.flush();
            QByteArray resp;
            QTRY_VERIFY_WITH_TIMEOUT((resp.append(httpSock.readAll()), resp.contains("Web Stage") && resp.contains("Drums")), 2000);
            QVERIFY(resp.startsWith("HTTP/1.1 200 OK"));
        }

        // 5. Perform real RFC 6455 WebSocket upgrade + masked client frames + DisplayEngine integration
        auto encodeMaskedClientText = [](const QJsonObject& obj) {
            const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
            QByteArray frame;
            frame.append(static_cast<char>(0x81)); // FIN + text
            const uchar mask[4] = {0x37, 0xFA, 0x21, 0x3D};
            if (payload.size() <= 125) {
                frame.append(static_cast<char>(0x80 | payload.size()));
            } else {
                frame.append(static_cast<char>(0x80 | 126));
                char lenBytes[2];
                qToBigEndian<quint16>(static_cast<quint16>(payload.size()), reinterpret_cast<uchar*>(lenBytes));
                frame.append(lenBytes, 2);
            }
            frame.append(reinterpret_cast<const char*>(mask), 4);
            for (qsizetype i = 0; i < payload.size(); ++i) {
                frame.append(static_cast<char>(static_cast<uchar>(payload[i]) ^ mask[i & 3]));
            }
            return frame;
        };

        auto decodeServerFrames = [](QByteArray& buf, QList<QJsonObject>& outObjs) {
            while (buf.size() >= 2) {
                const auto* d = reinterpret_cast<const uchar*>(buf.constData());
                const quint8 opcode = d[0] & 0x0F;
                quint64 len = d[1] & 0x7F;
                qsizetype hdr = 2;
                if (len == 126) {
                    if (buf.size() < 4) break;
                    len = qFromBigEndian<quint16>(d + 2);
                    hdr = 4;
                } else if (len == 127) {
                    if (buf.size() < 10) break;
                    len = qFromBigEndian<quint64>(d + 2);
                    hdr = 10;
                }
                if (buf.size() < hdr + static_cast<qsizetype>(len)) break;
                const QByteArray payload = buf.mid(hdr, static_cast<qsizetype>(len));
                buf.remove(0, hdr + static_cast<qsizetype>(len));
                if (opcode == 0x01) {
                    const QJsonDocument doc = QJsonDocument::fromJson(payload);
                    if (doc.isObject()) outObjs.append(doc.object());
                }
            }
        };

        QTcpSocket wsSock;
        wsSock.connectToHost(QHostAddress::LocalHost, port);
        QVERIFY(wsSock.waitForConnected(2000));
        wsSock.write(
            "GET /ws?screen=Web%20Stage HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n");
        wsSock.flush();

        QByteArray wsRx;
        QTRY_VERIFY_WITH_TIMEOUT((wsRx.append(wsSock.readAll()), wsRx.contains("\r\n\r\n")), 2000);
        const qsizetype hdrEnd = wsRx.indexOf("\r\n\r\n");
        const QByteArray upgradeHdr = wsRx.left(hdrEnd);
        wsRx.remove(0, hdrEnd + 4);
        QVERIFY(upgradeHdr.startsWith("HTTP/1.1 101 Switching Protocols"));
        QVERIFY(upgradeHdr.contains("s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));
        QCOMPARE(server.connectedClientCount("Web Stage"), 1);

        QList<QJsonObject> received;
        int syncAcksSent = 0;
        bool receivedAnchor = false;
        auto pumpWs = [&]() {
            wsRx.append(wsSock.readAll());
            const int prevCount = static_cast<int>(received.size());
            decodeServerFrames(wsRx, received);
            for (int i = prevCount; i < received.size(); ++i) {
                const QJsonObject& obj = received[i];
                const QString type = obj["type"].toString();
                if (type == "time_sync") {
                    ++syncAcksSent;
                    wsSock.write(encodeMaskedClientText({
                        {"type", "time_sync_ack"},
                        {"seq", obj["seq"]},
                        {"t0", obj["t0"]},
                        {"castPerfMs", 500.0 + syncAcksSent * 40.0}
                    }));
                    wsSock.flush();
                } else if (type == "clock_anchor") {
                    receivedAnchor = true;
                }
            }
        };

        // Complete 3-sample NTP-lite clock sync over WebSocket
        QTRY_VERIFY_WITH_TIMEOUT((pumpWs(), receivedAnchor), 2000);
        QCOMPARE(syncAcksSent, 3);

        // Start DisplayEngine headlessly with WebDisplay screen -> instant layout + state push
        DisplayOptions opts;
        opts.audienceDelayMs = 273;
        DisplayEngine engine(opts);
        engine.setScreenModel(&screenModel);
        engine.setWebStageServer(&server);
        engine.setComponentColorResolver([](const QString&, const QColor&) { return QColor("#0072C6"); });

        SlideData s1;
        s1.componentName = "Chorus";
        s1.lines = {"Web Slide One"};
        SlideData s2;
        s2.componentName = "Chorus";
        s2.lines = {"Web Slide Two"};
        engine.setSlidesContent({s1, s2});

        // Remove Chromecast screen so engine runs purely headless with WebDisplay only
        screenModel.removeScreen(1);
        engine.start();
        QVERIFY(engine.isRunning());
        QCOMPARE(engine.activeWebScreenCount(), 1);

        auto hasStateText = [&](const QString& text) {
            pumpWs();
            for (const auto& obj : received) {
                if (obj["type"].toString() == "state" && obj["slideText"].toString() == text) return true;
            }
            return false;
        };
        auto hasMsgType = [&](const QString& type) {
            pumpWs();
            for (const auto& obj : received) {
                if (obj["type"].toString() == type) return true;
            }
            return false;
        };

        QTRY_VERIFY_WITH_TIMEOUT(hasMsgType("layout") && hasStateText("Web Slide One"), 1000);

        // Instant slide advance (0 ms, << 273 ms)
        engine.advanceSlides(1);
        QTRY_VERIFY_WITH_TIMEOUT(hasStateText("Web Slide Two"), 150);

        // Identify connected web viewers
        server.identifyScreen("Web Stage");
        QTRY_VERIFY_WITH_TIMEOUT(hasMsgType("identify"), 1000);

        // Stop presentation -> browser receives clean "waiting" state while staying connected
        const int beforeStop = static_cast<int>(received.size());
        engine.stop();
        QTRY_VERIFY_WITH_TIMEOUT((pumpWs(), [&]() {
            for (int i = beforeStop; i < received.size(); ++i) {
                if (received[i]["type"].toString() == "waiting") return true;
            }
            return false;
        }()), 1000);
        QCOMPARE(server.connectedClientCount("Web Stage"), 1);

        // Also verify "Audience" WebDisplay resolves to "Default" layout (not "StageDefault")
        {
            ScreenModel audModel;
            audModel.addScreen("Audience");
            audModel.updateScreen(0, "Audience", ScreenConfig::WebDisplay, 1920, 1080, false, true, false, false);

            WebStageServer audServer;
            audServer.setEnabledScreenNames({"Audience"});
            QVERIFY(audServer.start(0));
            const quint16 audPort = static_cast<quint16>(audServer.port());

            QTcpSocket audWs;
            audWs.connectToHost(QHostAddress::LocalHost, audPort);
            QVERIFY(audWs.waitForConnected(2000));
            audWs.write(
                "GET /ws?screen=Audience HTTP/1.1\r\n"
                "Host: localhost\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                "Sec-WebSocket-Version: 13\r\n\r\n");
            audWs.flush();
            QByteArray audRx;
            QTRY_VERIFY_WITH_TIMEOUT((audRx.append(audWs.readAll()), audRx.contains("\r\n\r\n")), 2000);
            audRx.remove(0, audRx.indexOf("\r\n\r\n") + 4);

            DisplayEngine audEngine(opts);
            audEngine.setScreenModel(&audModel);
            audEngine.setWebStageServer(&audServer);
            audEngine.setSlidesContent({s1});
            audEngine.start();

            QList<QJsonObject> audMsgs;
            QString resolvedLayoutName;
            QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                audRx.append(audWs.readAll());
                decodeServerFrames(audRx, audMsgs);
                for (const auto& m : audMsgs) {
                    if (m["type"].toString() == "layout") {
                        resolvedLayoutName = m["layoutName"].toString();
                        return true;
                    }
                }
                return false;
            }()), 1500);
            QCOMPARE(resolvedLayoutName, QString("Default"));
            audEngine.stop();
            audWs.disconnectFromHost();
            audServer.stop();
        }

        wsSock.disconnectFromHost();
        QTRY_COMPARE_WITH_TIMEOUT(server.connectedClientCount("Web Stage"), 0, 1000);
        server.stop();
    }

    void testLyricsSyntaxHighlighterDarkModeAdaptation() {
        // Pure black ([PassThrough]/[Blank]) must lift to readable slate on dark background
        const QColor adaptedBlack = LyricsSyntaxHighlighter::adaptColorForDarkMode(QColor("#000000"));
        QVERIFY(adaptedBlack.isValid());
        QVERIFY(adaptedBlack.lightnessF() >= 0.55f);

        // Heavily darkened component color (e.g. Verse 4 after darker(300)) must stay bright and keep hue
        const QColor darkVerse = QColor("#0072C6").darker(300);
        const QColor adaptedDarkVerse = LyricsSyntaxHighlighter::adaptColorForDarkMode(darkVerse);
        QVERIFY(adaptedDarkVerse.lightnessF() >= 0.64f);
        QVERIFY(adaptedDarkVerse.lightnessF() <= 0.80f);

        // Invalid color falls back to warm amber accent
        const QColor adaptedInvalid = LyricsSyntaxHighlighter::adaptColorForDarkMode(QColor());
        QVERIFY(adaptedInvalid.isValid());
        QVERIFY(adaptedInvalid.lightnessF() >= 0.50f);

        // Background pill tint should be subtle translucent alpha
        const QColor tagBg = LyricsSyntaxHighlighter::tagBackgroundForDarkMode(adaptedDarkVerse);
        QVERIFY(tagBg.alpha() > 0 && tagBg.alpha() <= 60);
    }

    void testLyricsSyntaxHighlighterRules() {
        QTextDocument doc;
        LyricsSyntaxHighlighter highlighter(&doc);
        highlighter.setColorResolver([](const QString& name, const QColor& fallback) {
            if (name.startsWith("Verse")) return QColor("#0072C6");
            if (name.startsWith("Chorus")) return QColor("#D8005A");
            if (name == "PassThrough") return QColor("#000000");
            return fallback;
        });

        auto formatAt = [](const QTextBlock& block, int pos) -> QTextCharFormat {
            const auto ranges = block.layout()->formats();
            for (const auto& r : ranges) {
                if (pos >= r.start && pos < r.start + r.length) {
                    return r.format;
                }
            }
            return QTextCharFormat();
        };

        const QString sampleLyrics =
            "Orphaned line before header\n"
            "[Verse 1]\n"
            "Amazing grace, how sweet the sound\n"
            "It's saved a wretch like me (Oh yeah)\n"
            "\n"
            "\n"
            "Second slide line here\n"
            "\n"
            "[Chorus]\n"
            "First chorus line\n"
            "\n"
            "[Chorus]\n"
            "Duplicate chorus body\n"
            "\n"
            "[PassThrough]\n"
            "Valid passthrough line\n"
            "\n"
            "[Unclosed Tag\n"
            "Line under unclosed tag\n"
            "\n"
            "Second slide under unclosed tag\n"
            "\n"
            "[Outro]\n"
            "Valid outro line\n"
            "[]";

        doc.setPlainText(sampleLyrics);
        highlighter.rehighlight();

        // Plain text must remain 100% unmodified
        QCOMPARE(doc.toPlainText(), sampleLyrics);

        // Block 0: Orphaned line -> italic muted color, StateNoComponent
        QTextBlock b0 = doc.findBlockByNumber(0);
        QCOMPARE(b0.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateNoComponent));
        QVERIFY(formatAt(b0, 0).fontItalic());

        // Block 1: [Verse 1] -> bold, adapted blue foreground, translucent background, StateAfterHeader
        QTextBlock b1 = doc.findBlockByNumber(1);
        QCOMPARE(b1.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateAfterHeader));
        const QTextCharFormat verseNameFmt = formatAt(b1, 2);
        QCOMPARE(verseNameFmt.fontWeight(), static_cast<int>(QFont::Bold));
        QVERIFY(verseNameFmt.foreground().color().lightnessF() >= 0.64f);
        QVERIFY(verseNameFmt.background().color().alpha() > 0);

        // Block 2: "Amazing grace, how sweet the sound" -> even slide + amber comma
        QTextBlock b2 = doc.findBlockByNumber(2);
        QCOMPARE(b2.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentEven));
        const QColor evenSlideColor = formatAt(b2, 0).foreground().color();
        const QColor commaColor = formatAt(b2, 13).foreground().color();
        QVERIFY(commaColor != evenSlideColor);

        // Block 3: "It's saved a wretch like me (Oh yeah)" -> apostrophe stays normal, (Oh yeah) is italic blue
        QTextBlock b3 = doc.findBlockByNumber(3);
        QCOMPARE(b3.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentEven));
        QCOMPARE(formatAt(b3, 2).foreground().color(), evenSlideColor); // apostrophe in "It's"
        const QTextCharFormat parenFmt = formatAt(b3, static_cast<int>(b3.text().indexOf("Oh")));
        QVERIFY(parenFmt.fontItalic());
        QVERIFY(parenFmt.foreground().color() != evenSlideColor);

        // Block 6: "Second slide line here" after double blank line -> odd slide color distinct from even slide
        QTextBlock b6 = doc.findBlockByNumber(6);
        QCOMPARE(b6.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentOdd));
        const QColor oddSlideColor = formatAt(b6, 0).foreground().color();
        QVERIFY(oddSlideColor != evenSlideColor);

        // Block 8: First [Chorus] -> valid header
        QTextBlock b8 = doc.findBlockByNumber(8);
        QCOMPARE(b8.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateAfterHeader));
        QVERIFY(formatAt(b8, 2).underlineStyle() != QTextCharFormat::WaveUnderline);

        // Block 11: Duplicate [Chorus] -> wavy underline error, StateInDuplicate
        QTextBlock b11 = doc.findBlockByNumber(11);
        QCOMPARE(b11.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInDuplicate));
        QCOMPARE(formatAt(b11, 2).underlineStyle(), QTextCharFormat::WaveUnderline);

        // Block 12: Duplicate body -> italic muted, StateInDuplicate
        QTextBlock b12 = doc.findBlockByNumber(12);
        QCOMPARE(b12.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInDuplicate));
        QVERIFY(formatAt(b12, 0).fontItalic());

        // Block 14: [PassThrough] (black base color) -> lifted to readable light foreground
        QTextBlock b14 = doc.findBlockByNumber(14);
        QCOMPARE(b14.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateAfterHeader));
        QVERIFY(formatAt(b14, 2).foreground().color().lightnessF() >= 0.55f);

        // Block 15: Valid line under [PassThrough] -> StateInComponentEven
        QTextBlock b15 = doc.findBlockByNumber(15);
        QCOMPARE(b15.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentEven));

        // Block 17: [Unclosed Tag after a valid section -> wavy underline warning & transitions to StateNoComponent
        QTextBlock b17 = doc.findBlockByNumber(17);
        QCOMPARE(formatAt(b17, 1).underlineStyle(), QTextCharFormat::WaveUnderline);
        QCOMPARE(b17.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateNoComponent));

        // Block 18 & 20: Lines under unclosed tag (even after a valid section & blank line) are italicized warnings
        QTextBlock b18 = doc.findBlockByNumber(18);
        QCOMPARE(b18.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateNoComponent));
        QVERIFY(formatAt(b18, 0).fontItalic());
        QTextBlock b20 = doc.findBlockByNumber(20);
        QCOMPARE(b20.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateNoComponent));
        QVERIFY(formatAt(b20, 0).fontItalic());

        // Block 22 & 23: Subsequent valid [Outro] restores normal section & lyric highlighting
        QTextBlock b22 = doc.findBlockByNumber(22);
        QCOMPARE(b22.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateAfterHeader));
        QTextBlock b23 = doc.findBlockByNumber(23);
        QCOMPARE(b23.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentEven));
        QVERIFY(!formatAt(b23, 0).fontItalic());

        // Block 24: [] -> wavy underline error and resets to StateNoComponent
        QTextBlock b24 = doc.findBlockByNumber(24);
        QCOMPARE(b24.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateNoComponent));
        QCOMPARE(formatAt(b24, 0).underlineStyle(), QTextCharFormat::WaveUnderline);

        // Rename first [Chorus] (block 8) to [Chorus 1] -> second [Chorus] (block 11) should become valid!
        QTextCursor cursor(b8);
        cursor.select(QTextCursor::BlockUnderCursor);
        cursor.insertText(b8.blockNumber() > 0 ? "\n[Chorus 1]" : "[Chorus 1]");
        QCoreApplication::processEvents();

        QTextBlock updatedSecondChorus = doc.findBlockByNumber(11);
        QCOMPARE(updatedSecondChorus.text(), QString("[Chorus]"));
        QCOMPARE(updatedSecondChorus.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateAfterHeader));
        QVERIFY(formatAt(updatedSecondChorus, 2).underlineStyle() != QTextCharFormat::WaveUnderline);
    }

    void testSettingsManagerLyricsEditorFont() {
        SettingsManager sm;
        sm.loadSettings();
        const QString originalFamily = sm.lyricsEditorFontFamily();
        const int originalSize = sm.lyricsEditorFontSize();

        bool familySignaled = false;
        bool sizeSignaled = false;
        QObject::connect(&sm, &SettingsManager::lyricsEditorFontFamilyChanged, [&]() {
            familySignaled = true;
        });
        QObject::connect(&sm, &SettingsManager::lyricsEditorFontSizeChanged, [&]() {
            sizeSignaled = true;
        });

        const QString testFamily = (originalFamily == "DejaVu Sans Mono") ? "Monospace" : "DejaVu Sans Mono";
        const int testSize = (originalSize == 18) ? 16 : 18;

        sm.setLyricsEditorFontFamily(testFamily);
        sm.setLyricsEditorFontSize(testSize);
        QCOMPARE(sm.lyricsEditorFontFamily(), testFamily);
        QCOMPARE(sm.lyricsEditorFontSize(), testSize);
        QVERIFY(familySignaled);
        QVERIFY(sizeSignaled);

        // Verify persistence across reload
        sm.flushPendingSave();
        SettingsManager smReloaded;
        smReloaded.loadSettings();
        QCOMPARE(smReloaded.lyricsEditorFontFamily(), testFamily);
        QCOMPARE(smReloaded.lyricsEditorFontSize(), testSize);

        // Verify size clamping and 0 reset
        sm.setLyricsEditorFontSize(4);
        QCOMPARE(sm.lyricsEditorFontSize(), 10);
        sm.setLyricsEditorFontSize(99);
        QCOMPARE(sm.lyricsEditorFontSize(), 32);
        sm.setLyricsEditorFontSize(0);
        QCOMPARE(sm.lyricsEditorFontSize(), 0);

        // Verify AppContext monospace font enumeration returns at least one family
        AppContext ctx;
        QVERIFY(!ctx.monospaceFontFamilies().isEmpty());

        // Restore original user settings
        sm.setLyricsEditorFontFamily(originalFamily);
        sm.setLyricsEditorFontSize(originalSize);
    }

    void testStageProtocolSharedHelpersAndZeroCopyFraming() {
        // 1. CastMessageCodec::frameUtf8Packet must match framePacket byte-for-byte
        const QByteArray payloadUtf8 = QByteArrayLiteral("{\"type\":\"state\",\"slideText\":\"Hello \\u266a\"}");
        CastMessage castMsg;
        castMsg.sourceId = "sender-1";
        castMsg.destinationId = "receiver-1";
        castMsg.namespaceName = "urn:x-cast:org.linuxfoh.fohmedia.stage";
        castMsg.payloadType = CastMessage::PayloadType::String;
        castMsg.payloadUtf8 = QString::fromUtf8(payloadUtf8);
        const QByteArray viaQString = CastMessageCodec::framePacket(castMsg);
        const QByteArray viaUtf8 = CastMessageCodec::frameUtf8Packet(
            QByteArrayLiteral("sender-1"),
            QByteArrayLiteral("receiver-1"),
            QByteArrayLiteral("urn:x-cast:org.linuxfoh.fohmedia.stage"),
            payloadUtf8);
        QCOMPARE(viaUtf8, viaQString);

        // 2. StageProtocol::ClockSyncTracker 3-sample min-RTT selection
        StageProtocol::ClockSyncTracker tracker;
        tracker.reset();
        // Sample 1: RTT = 100 ms (host 1000 -> 1100), receiver perfNow = 500
        const QJsonObject p1 = tracker.beginNextPing(1000);
        QCOMPARE(p1["seq"].toInt(), 1);
        QCOMPARE(p1["t0"].toDouble(), 1000.0);
        QVERIFY(tracker.inFlight);
        bool accepted = false;
        QJsonObject ack1;
        ack1["seq"] = 1;
        ack1["t0"] = p1["t0"];
        ack1["castPerfMs"] = 500.0;
        QVERIFY(!tracker.processAck(ack1, 1100, accepted));
        QVERIFY(accepted);

        // Stale seq must be rejected
        QJsonObject staleAck;
        staleAck["seq"] = 99;
        staleAck["t0"] = 1000.0;
        staleAck["castPerfMs"] = 510.0;
        QVERIFY(!tracker.processAck(staleAck, 1110, accepted));
        QVERIFY(!accepted);

        // Sample 2: RTT = 10 ms (best! host 2000 -> 2010), receiver perfNow = 1500
        // Estimated midpoint host time = 2005 => epochAtPerfZero = 2005 - 1500 = 505.0
        const QJsonObject p2 = tracker.beginNextPing(2000);
        QCOMPARE(p2["seq"].toInt(), 2);
        QJsonObject ack2;
        ack2["seq"] = 2;
        ack2["t0"] = p2["t0"];
        ack2["castPerfMs"] = 1500.0;
        QVERIFY(!tracker.processAck(ack2, 2010, accepted));
        QVERIFY(accepted);

        // Sample 3: RTT = 80 ms (worse than sample 2), should complete 3 samples but keep sample 2's anchor
        const QJsonObject p3 = tracker.beginNextPing(3000);
        QCOMPARE(p3["seq"].toInt(), 3);
        QJsonObject ack3;
        ack3["seq"] = 3;
        ack3["t0"] = p3["t0"];
        ack3["castPerfMs"] = 2600.0;
        QVERIFY(tracker.processAck(ack3, 3080, accepted));
        QVERIFY(accepted);
        QCOMPARE(tracker.bestRttMs, 10.0);
        QCOMPARE(tracker.bestEpochAtPerfZero, 505.0);
        const QJsonObject anchor = tracker.buildAnchorMessage();
        QCOMPARE(anchor["type"].toString(), QString("clock_anchor"));
        QCOMPARE(anchor["epochAtPerfZero"].toDouble(), 505.0);
        QCOMPARE(anchor["rttMs"].toDouble(), 10.0);

        // 3. StageProtocol::buildLayoutPayload pre-serializes once and deduplicates fonts
        SlideLayout layout;
        layout.width = 1920;
        layout.height = 1080;
        layout.backgroundColor = QColor(10, 20, 30, 255);
        layout.fontFamily = "CustomTestFont";
        layout.isBold = true;
        SlideLayoutTimer timerEl;
        timerEl.timerId = "clk";
        timerEl.fontFamily = "CustomTestFont";
        timerEl.isBold = true;
        timerEl.isItalic = false;
        layout.timers.append(timerEl);

        const StageProtocol::LayoutPayload payload = StageProtocol::buildLayoutPayload(layout, "StageDefault", false);
        QVERIFY(payload.isValid());
        QCOMPARE(payload.layoutName, QString("StageDefault"));
        QCOMPARE(payload.requiredFonts.size(), 1);
        QCOMPARE(payload.requiredFonts.first().family, QString("CustomTestFont"));
        const QJsonObject parsed = QJsonDocument::fromJson(payload.compactJsonUtf8).object();
        QCOMPARE(parsed["type"].toString(), QString("layout"));
        QCOMPARE(parsed["layoutName"].toString(), QString("StageDefault"));
        QCOMPARE(StageProtocol::toCssColor(QColor(255, 0, 128, 255)), QString("rgba(255, 0, 128, 1.0000)"));
        QVERIFY(StageProtocol::isBuiltinOrGenericFont("Arial"));
        QVERIFY(!StageProtocol::isBuiltinOrGenericFont("CustomTestFont"));
    }

    void testAudienceDissolveTransitionAndGpuPipeline() {
        // 1. App-wide SettingsManager transition persistence & duration auto-logic
        // Back up existing settings.json so tests never clobber user preferences.
        const QString settingsPath = QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
                                         .absoluteFilePath(QStringLiteral("settings.json"));
        QByteArray originalSettingsBytes;
        bool hadOriginalSettings = false;
        {
            QFile orig(settingsPath);
            if (orig.open(QIODevice::ReadOnly)) {
                originalSettingsBytes = orig.readAll();
                hadOriginalSettings = true;
            }
        }
        auto restoreSettings = qScopeGuard([&]() {
            if (hadOriginalSettings) {
                QFile out(settingsPath);
                if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    out.write(originalSettingsBytes);
                }
            } else {
                QFile::remove(settingsPath);
            }
        });

        {
            SettingsManager sm;
            QCOMPARE(sm.transitionType(), QString("Cut"));
            QCOMPARE(sm.transitionDurationMs(), 0);

            // Selecting Dissolve while duration is 0 ms auto-bumps to 500 ms
            sm.selectTransitionType(QStringLiteral("Dissolve"));
            QCOMPARE(sm.transitionType(), QString("Dissolve"));
            QCOMPARE(sm.transitionDurationMs(), 500);

            // Custom duration is preserved when switching between non-Cut transitions
            sm.setTransitionDurationMs(1200);
            sm.selectTransitionType(QStringLiteral("Fade"));
            QCOMPARE(sm.transitionType(), QString("Fade"));
            QCOMPARE(sm.transitionDurationMs(), 1200);

            // Selecting Cut automatically resets duration to 0 ms
            sm.selectTransitionType(QStringLiteral("Cut"));
            QCOMPARE(sm.transitionType(), QString("Cut"));
            QCOMPARE(sm.transitionDurationMs(), 0);

            // Selecting Dissolve again from 0 ms auto-bumps back to 500 ms
            sm.selectTransitionType(QStringLiteral("Dissolve"));
            QCOMPARE(sm.transitionType(), QString("Dissolve"));
            QCOMPARE(sm.transitionDurationMs(), 500);

            // Verify app-wide persistence across reload
            sm.flushPendingSave();
            SettingsManager smReloaded;
            smReloaded.loadSettings();
            QCOMPARE(smReloaded.transitionType(), QString("Dissolve"));
            QCOMPARE(smReloaded.transitionDurationMs(), 500);
        }

        // 2. Verify SettingsView.qml & Main.qml bindings
        {
            QFile settingsQml(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SettingsView.qml");
            QVERIFY(settingsQml.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString content = QString::fromUtf8(settingsQml.readAll());
            QVERIFY(content.contains("\"Dissolve\""));
            QVERIFY(content.contains("AppContext.settingsManager.transitionType"));
            QVERIFY(content.contains("AppContext.settingsManager.selectTransitionType("));
            QVERIFY(content.contains("AppContext.settingsManager.transitionDurationMs"));

            QFile mainQml(QString(QT_TESTCASE_SOURCEDIR) + "/qml/Main.qml");
            QVERIFY(mainQml.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString mainContent = QString::fromUtf8(mainQml.readAll());
            QVERIFY(mainContent.contains("value: AppContext.settingsManager.transitionType"));
            QVERIFY(mainContent.contains("value: AppContext.settingsManager.transitionDurationMs"));
        }

        // 3. Real GPU RHI + compiled cross_dissolve.frag.qsb + render-thread Animators via QQuickRenderControl
        //    (exercises the exact same headless RHI pipeline used by VirtualDisplayOutput)
        const int kW = 320;
        const int kH = 180;
        QQuickRenderControl renderControl;
        QQuickWindow quickWindow(&renderControl);
        quickWindow.setColor(QColor(0, 0, 0, 0));
        quickWindow.setGeometry(0, 0, kW, kH);
        if (!renderControl.initialize()) {
            QSKIP("Headless QQuickRenderControl RHI backend unavailable in this environment");
        }

        QRhi* rhi = renderControl.rhi();
        QVERIFY(rhi != nullptr);

        std::unique_ptr<QRhiTexture> colorTex(rhi->newTexture(
            QRhiTexture::RGBA8, QSize(kW, kH), 1,
            QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        QVERIFY(colorTex->create());
        std::unique_ptr<QRhiRenderBuffer> dsBuf(rhi->newRenderBuffer(
            QRhiRenderBuffer::DepthStencil, QSize(kW, kH), 1));
        QVERIFY(dsBuf->create());
        QRhiTextureRenderTargetDescription rtDesc(QRhiColorAttachment(colorTex.get()));
        rtDesc.setDepthStencilBuffer(dsBuf.get());
        std::unique_ptr<QRhiTextureRenderTarget> rt(rhi->newTextureRenderTarget(rtDesc));
        std::unique_ptr<QRhiRenderPassDescriptor> rp(rt->newCompatibleRenderPassDescriptor());
        rt->setRenderPassDescriptor(rp.get());
        QVERIFY(rt->create());
        QQuickRenderTarget qrt = QQuickRenderTarget::fromRhiRenderTarget(rt.get());
        if (rhi->isYUpInFramebuffer()) {
            qrt.setMirrorVertically(true);
        }
        quickWindow.setRenderTarget(qrt);

        auto renderFrameWithReadback = [&](QImage* outImg = nullptr) {
            renderControl.polishItems();
            renderControl.beginFrame();
            renderControl.sync();
            renderControl.render();
            QRhiReadbackResult rb;
            if (outImg) {
                QRhiResourceUpdateBatch* batch = rhi->nextResourceUpdateBatch();
                batch->readBackTexture(QRhiReadbackDescription(colorTex.get()), &rb);
                renderControl.commandBuffer()->resourceUpdate(batch);
            }
            renderControl.endFrame();
            if (outImg && !rb.data.isEmpty()) {
                *outImg = QImage(reinterpret_cast<const uchar*>(rb.data.constData()),
                                 rb.pixelSize.width(), rb.pixelSize.height(),
                                 rb.pixelSize.width() * 4, QImage::Format_RGBA8888_Premultiplied).copy();
            }
        };

        // 3a. Pixel-level verification of qrc:/fohmedia/shaders/cross_dissolve.frag.qsb
        //     Verify exact smooth premultiplied linear blend (0% dip to black/background, zero blockiness)
        {
            QQmlEngine shaderEngine;
            QQmlComponent shaderComp(&shaderEngine);
            shaderComp.setData(
                "import QtQuick\n"
                "Item {\n"
                "    width: 320; height: 180\n"
                "    Rectangle { id: rectOut; anchors.fill: parent; color: \"#ff0000\" }\n"
                "    Rectangle { id: rectIn;  anchors.fill: parent; color: \"#0000ff\" }\n"
                "    ShaderEffectSource { id: srcOut; anchors.fill: parent; sourceItem: rectOut; hideSource: true; visible: false }\n"
                "    ShaderEffectSource { id: srcIn;  anchors.fill: parent; sourceItem: rectIn;  hideSource: true; visible: false }\n"
                "    ShaderEffect {\n"
                "        id: fx\n"
                "        objectName: \"fx\"\n"
                "        anchors.fill: parent\n"
                "        property variant sourceOut: srcOut\n"
                "        property variant sourceIn: srcIn\n"
                "        property real progress: 0.5\n"
                "        fragmentShader: \"qrc:/fohmedia/shaders/cross_dissolve.frag.qsb\"\n"
                "    }\n"
                "}\n",
                QUrl());
            QVERIFY2(!shaderComp.isError(), qPrintable(shaderComp.errorString()));
            std::unique_ptr<QQuickItem> shaderRoot(qobject_cast<QQuickItem*>(shaderComp.create()));
            QVERIFY(shaderRoot != nullptr);
            shaderRoot->setParentItem(quickWindow.contentItem());

            QImage midpointImg;
            renderFrameWithReadback(&midpointImg);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
            renderFrameWithReadback(&midpointImg);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
            QObject* fx = shaderRoot->findChild<QObject*>("fx");
            QVERIFY(fx != nullptr);
            QVERIFY2(fx->property("status").toInt() == 0, // ShaderEffect.Compiled == 0
                     qPrintable(QString("Shader status=%1 log=%2").arg(fx->property("status").toInt()).arg(fx->property("log").toString())));
            QVERIFY(!midpointImg.isNull());

            // Check multiple pixels across the frame: all must be smooth uniform (128, 0, 128, 255)
            // with 100% alpha (0% dip to black/background) and zero blocky variation.
            const QList<QPoint> samplePts = { {10, 10}, {80, 45}, {160, 90}, {240, 135}, {310, 170} };
            for (const QPoint& pt : samplePts) {
                const QColor px = midpointImg.pixelColor(pt);
                QVERIFY2(qAbs(px.red() - 128) <= 2, qPrintable(QString("Unexpected R=%1 at (%2,%3)").arg(px.red()).arg(pt.x()).arg(pt.y())));
                QVERIFY2(px.green() <= 1, qPrintable(QString("Unexpected G=%1").arg(px.green())));
                QVERIFY2(qAbs(px.blue() - 128) <= 2, qPrintable(QString("Unexpected B=%1").arg(px.blue())));
                QCOMPARE(px.alpha(), 255);
            }
        }

        // 3b. Full LiveOutputWindow.qml GPU transition pipeline test
        {
            QQmlEngine qmlEngine;
            qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider);
            AppContext appCtx(&qmlEngine);
            qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
            qmlRegisterType(QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"),
                            "fohmedia", 0, 5, "SlidePreview");
            qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
            qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

            const QUrl liveUrl = QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LiveOutputWindow.qml");
            QQmlComponent comp(&qmlEngine, liveUrl);
            QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));

            std::unique_ptr<QQuickItem> rootItem(qobject_cast<QQuickItem*>(comp.create(qmlEngine.rootContext())));
            QVERIFY(rootItem != nullptr);
            rootItem->setParentItem(quickWindow.contentItem());
            rootItem->setWidth(kW);
            rootItem->setHeight(kH);
            rootItem->setProperty("isStage", false);
            rootItem->setProperty("transitionType", QStringLiteral("Dissolve"));
            rootItem->setProperty("transitionDurationMs", 120);

            QQuickItem* layerA = rootItem->findChild<QQuickItem*>("slideLayerA");
            QQuickItem* layerB = rootItem->findChild<QQuickItem*>("slideLayerB");
            QQuickItem* dissolveFx = rootItem->findChild<QQuickItem*>("dissolveEffect");
            QObject* dissolveShaderAnim = rootItem->findChild<QObject*>("dissolveShaderAnim");
            QObject* fadeAnim = rootItem->findChild<QObject*>("fadeAnim");
            QObject* slideXAnim = rootItem->findChild<QObject*>("slideXAnim");
            QVERIFY(layerA && layerB && dissolveFx && dissolveShaderAnim && fadeAnim && slideXAnim);

            auto pumpUntilDone = [&](auto predicate, int maxMs = 2000) {
                QElapsedTimer timer;
                timer.start();
                while (!predicate() && timer.elapsed() < maxMs) {
                    renderFrameWithReadback();
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
                    QTest::qWait(16);
                }
                renderFrameWithReadback();
                QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
            };

            // Initial slide 0
            rootItem->setProperty("layoutName", QStringLiteral("Default"));
            rootItem->setProperty("slideText", QStringLiteral("Slide One"));
            rootItem->setProperty("currentSlideIndex", 0);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            renderFrameWithReadback();
            QCOMPARE(layerA->property("slideText").toString(), QString("Slide One"));
            QVERIFY(layerA->isVisible());
            QVERIFY(!layerB->isVisible());
            QCOMPARE(rootItem->property("dissolving").toBool(), false);

            // Cross-Dissolve to Slide 1 -> single-pass GPU ShaderEffect + UniformAnimator
            rootItem->setProperty("slideText", QStringLiteral("Slide Two"));
            rootItem->setProperty("currentSlideIndex", 1);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            QCOMPARE(rootItem->property("dissolving").toBool(), true);
            QCOMPARE(rootItem->property("useShaderDissolve").toBool(), true);
            QCOMPARE(layerA->property("slideText").toString(), QString("Slide One"));
            QCOMPARE(layerB->property("slideText").toString(), QString("Slide Two"));
            QVERIFY(layerA->isVisible());
            QVERIFY(layerB->isVisible());
            QVERIFY(dissolveFx->isVisible());

            // Verify dissolveEffect actively renders blended pixels on the GPU while both
            // source layers have hideSource == true (no shader error, non-empty GPU output).
            int maxMidDissolveNonBlack = 0;
            QElapsedTimer dissolveTimer;
            dissolveTimer.start();
            while (rootItem->property("dissolving").toBool() && dissolveTimer.elapsed() < 2000) {
                QImage frameImg;
                renderFrameWithReadback(&frameImg);
                QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
                if (!frameImg.isNull()) {
                    int nonBlack = 0;
                    for (int y = 0; y < frameImg.height(); y += 2) {
                        for (int x = 0; x < frameImg.width(); x += 2) {
                            const QColor c = frameImg.pixelColor(x, y);
                            if (c.red() > 10 || c.green() > 10 || c.blue() > 10) nonBlack++;
                        }
                    }
                    if (nonBlack > maxMidDissolveNonBlack) {
                        maxMidDissolveNonBlack = nonBlack;
                    }
                }
                QTest::qWait(16);
            }
            QVERIFY2(dissolveFx->property("status").toInt() != 2,
                     qPrintable(QString("LiveOutputWindow shader error: %1").arg(dissolveFx->property("log").toString())));
            QVERIFY2(maxMidDissolveNonBlack > 0, "Expected GPU ShaderEffect to render visible cross-dissolved pixels");

            QCOMPARE(rootItem->property("dissolving").toBool(), false);
            QCOMPARE(rootItem->property("displayedSlideText").toString(), QString("Slide Two"));
            QVERIFY(layerB->isVisible());
            QCOMPARE(layerB->opacity(), 1.0);
            QVERIFY(!layerA->isVisible());
            QCOMPARE(layerA->property("slideText").toString(), QString(""));

            // Rapid mid-dissolve interruption: Slide 2 -> immediately Slide 3
            rootItem->setProperty("slideText", QStringLiteral("Slide Three"));
            rootItem->setProperty("currentSlideIndex", 2);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            renderFrameWithReadback();
            QCOMPARE(rootItem->property("dissolving").toBool(), true);

            rootItem->setProperty("slideText", QStringLiteral("Slide Four"));
            rootItem->setProperty("currentSlideIndex", 3);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            pumpUntilDone([&]() { return !rootItem->property("dissolving").toBool(); });
            QCOMPARE(rootItem->property("dissolving").toBool(), false);
            QCOMPARE(rootItem->property("displayedSlideText").toString(), QString("Slide Four"));

            // Stage display must bypass Dissolve completely (instant cut)
            rootItem->setProperty("isStage", true);
            rootItem->setProperty("slideText", QStringLiteral("Stage Instant"));
            rootItem->setProperty("currentSlideIndex", 4);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            QCOMPARE(rootItem->property("dissolving").toBool(), false);
            QCOMPARE(rootItem->property("displayedSlideText").toString(), QString("Stage Instant"));

            // Fade via render-thread OpacityAnimator
            rootItem->setProperty("isStage", false);
            rootItem->setProperty("transitionType", QStringLiteral("Fade"));
            rootItem->setProperty("slideText", QStringLiteral("After Fade"));
            rootItem->setProperty("currentSlideIndex", 5);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            QCOMPARE(fadeAnim->property("running").toBool(), true);
            pumpUntilDone([&]() { return !fadeAnim->property("running").toBool(); });
            QCOMPARE(fadeAnim->property("running").toBool(), false);
            QCOMPARE(rootItem->property("displayedSlideText").toString(), QString("After Fade"));

            // Slide Left via render-thread XAnimator
            rootItem->setProperty("transitionType", QStringLiteral("Slide Left"));
            rootItem->setProperty("slideText", QStringLiteral("After Slide"));
            rootItem->setProperty("currentSlideIndex", 6);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            QCOMPARE(slideXAnim->property("running").toBool(), true);
            pumpUntilDone([&]() { return !slideXAnim->property("running").toBool(); });
            QCOMPARE(slideXAnim->property("running").toBool(), false);
            QCOMPARE(rootItem->property("displayedSlideText").toString(), QString("After Slide"));
        }
    }

    void testSlideLayoutImageAndZOrderRoundTrip() {
        // 1. Full round-trip with Slide Image box, Z-order, locking, and optional Main Text
        SlideLayout src;
        src.name = "StageWithImage";
        src.backgroundImage = "stage_bg.png";
        src.hasMainText = false;
        src.mainTextZOrder = 4;
        src.mainTextLocked = true;
        src.hasSlideImage = true;
        src.slideImageBounds = QRect(120, 80, 800, 450);
        src.slideImageFitMode = "fill";
        src.slideImageCornerRadius = 18;
        src.slideImageBorderWidth = 4;
        src.slideImageBorderColor = QColor("#ff22c55e");
        src.slideImageZOrder = 2;
        src.slideImageLocked = true;

        SlideLayoutTimer timer;
        timer.timerId = "clock1";
        timer.bounds = QRect(1400, 40, 460, 120);
        timer.zOrder = 9;
        timer.locked = true;
        src.timers.append(timer);

        const QJsonObject json = src.toJson();
        const SlideLayout loaded = SlideLayout::fromJson(json);

        QCOMPARE(loaded.hasMainText, false);
        QCOMPARE(loaded.mainTextZOrder, 4);
        QCOMPARE(loaded.mainTextLocked, true);
        QCOMPARE(loaded.hasSlideImage, true);
        QCOMPARE(loaded.slideImageBounds, QRect(120, 80, 800, 450));
        QCOMPARE(loaded.slideImageFitMode, QString("fill"));
        QCOMPARE(loaded.slideImageCornerRadius, 18);
        QCOMPARE(loaded.slideImageBorderWidth, 4);
        QCOMPARE(loaded.slideImageBorderColor, QColor("#ff22c55e"));
        QCOMPARE(loaded.slideImageZOrder, 2);
        QCOMPARE(loaded.slideImageLocked, true);
        QCOMPARE(loaded.timers.size(), 1);
        QCOMPARE(loaded.timers[0].zOrder, 9);
        QCOMPARE(loaded.timers[0].locked, true);

        // 2. Legacy .fohl JSON backwards compatibility (no new keys)
        QJsonObject legacy;
        legacy["name"] = "Legacy";
        legacy["targetScreen"] = "Audience";
        legacy["width"] = 1920;
        legacy["height"] = 1080;
        const SlideLayout legacyLoaded = SlideLayout::fromJson(legacy);
        QCOMPARE(legacyLoaded.hasMainText, true);
        QCOMPARE(legacyLoaded.hasSlideImage, false);
        QCOMPARE(legacyLoaded.slideImageFitMode, QString("fit"));
    }

    void testStageProtocolSlideImageAndMediaChunks() {
        SlideLayout layout;
        layout.name = "StageImgTest";
        layout.backgroundImage = "fixed_bg.jpg";
        layout.hasMainText = false;
        layout.hasSlideImage = true;
        layout.slideImageBounds = QRect(50, 60, 640, 360);
        layout.slideImageFitMode = "fill";
        layout.slideImageCornerRadius = 12;
        layout.slideImageBorderWidth = 3;
        layout.slideImageBorderColor = QColor(Qt::white);
        layout.slideImageZOrder = 5;

        const StageProtocol::LayoutPayload payload = StageProtocol::buildLayoutPayload(layout, "StageImgTest", false);
        QVERIFY(payload.isValid());
        QCOMPARE(payload.hasSlideImageWidget, true);
        QCOMPARE(payload.backgroundImage, QString("fixed_bg.jpg"));

        const QJsonObject obj = QJsonDocument::fromJson(payload.compactJsonUtf8).object();
        QCOMPARE(obj["canvas"].toObject()["backgroundImage"].toString(), QString("fixed_bg.jpg"));

        const QJsonArray widgets = obj["widgets"].toArray();
        bool foundSlideImg = false;
        bool foundMainText = false;
        for (const QJsonValue& v : widgets) {
            const QJsonObject w = v.toObject();
            if (w["kind"].toString() == "slideImage") {
                foundSlideImg = true;
                QCOMPARE(w["x"].toInt(), 50);
                QCOMPARE(w["y"].toInt(), 60);
                QCOMPARE(w["w"].toInt(), 640);
                QCOMPARE(w["h"].toInt(), 360);
                QCOMPARE(w["z"].toInt(), 5);
                QCOMPARE(w["fitMode"].toString(), QString("fill"));
                QCOMPARE(w["cornerRadius"].toInt(), 12);
                QCOMPARE(w["borderWidth"].toInt(), 3);
            } else if (w["kind"].toString() == "mainText") {
                foundMainText = true;
            }
        }
        QVERIFY(foundSlideImg);
        QVERIFY(!foundMainText);

        // Verify buildMediaChunkPayloads encodes and chunks an image cleanly
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString imgPath = tempDir.filePath("sample.png");
        QImage img(160, 90, QImage::Format_RGB32);
        img.fill(QColor(30, 144, 255));
        QVERIFY(img.save(imgPath, "PNG"));

        const QList<QByteArray> chunks = StageProtocol::buildMediaChunkPayloads("sample.png", imgPath, 1280);
        QVERIFY(!chunks.isEmpty());
        QByteArray reassembledB64;
        QString firstMime;
        for (int i = 0; i < chunks.size(); ++i) {
            const QJsonObject c = QJsonDocument::fromJson(chunks[i]).object();
            QCOMPARE(c["type"].toString(), QString("media_chunk"));
            QCOMPARE(c["mediaId"].toString(), QString("sample.png"));
            QCOMPARE(c["chunkIndex"].toInt(), i);
            QCOMPARE(c["totalChunks"].toInt(), static_cast<int>(chunks.size()));
            if (i == 0) firstMime = c["mimeType"].toString();
            reassembledB64.append(c["data"].toString().toLatin1());
        }
        const QByteArray rawPayload = QByteArray::fromBase64(reassembledB64);
        QVERIFY(rawPayload.size() > 256);
        if (firstMime == QLatin1String("video/mp4")) {
            QVERIFY(rawPayload.mid(4, 4) == QByteArrayLiteral("ftyp"));
        } else {
            QImage decoded;
            QVERIFY(decoded.loadFromData(rawPayload));
            QCOMPARE(decoded.size(), QSize(160, 90));
        }
    }

    void testLayoutEditorViewModelUndoZOrderAndImageBox() {
        LayoutEditorViewModel vm;
        const QString testName = QStringLiteral("__TestImageLayout_%1").arg(QDateTime::currentMSecsSinceEpoch());
        vm.createNewLayout(testName, 1920, 1080, QStringLiteral("confidence"));
        QVERIFY(vm.hasActiveLayout());
        QCOMPARE(vm.canvasWidth(), 1920);
        QCOMPARE(vm.canvasHeight(), 1080);
        QCOMPARE(vm.hasNextText(), true);

        // Add Slide Image box & verify properties + undo/redo
        QCOMPARE(vm.hasSlideImage(), false);
        vm.setHasSlideImage(true);
        QCOMPARE(vm.hasSlideImage(), true);
        QCOMPARE(vm.canUndo(), true);

        vm.setSelectedElementId("slideImage");
        vm.setSlideImageBounds(QRect(100, 100, 640, 360));
        vm.setSlideImageFitMode("fill");
        vm.setSlideImageCornerRadius(16);
        QCOMPARE(vm.slideImageBounds(), QRect(100, 100, 640, 360));
        QCOMPARE(vm.slideImageFitMode(), QString("fill"));
        QCOMPARE(vm.slideImageCornerRadius(), 16);

        // Nudge & Lock enforcement
        vm.nudgeSelected(10, 20);
        QCOMPARE(vm.slideImageBounds(), QRect(110, 120, 640, 360));
        vm.setElementLocked("slideImage", true);
        vm.nudgeSelected(50, 50);
        QCOMPARE(vm.slideImageBounds(), QRect(110, 120, 640, 360)); // Locked: unchanged
        vm.setElementLocked("slideImage", false);

        // Z-order bringToFront puts slideImage at top of layers list
        vm.bringToFront("slideImage");
        const QVariantList layers = vm.layers();
        QVERIFY(!layers.isEmpty());
        QCOMPARE(layers.first().toMap()["id"].toString(), QString("slideImage"));

        // Undo & Redo
        vm.undo();
        QCOMPARE(vm.canRedo(), true);
        vm.redo();
        QCOMPARE(vm.layers().first().toMap()["id"].toString(), QString("slideImage"));

        // Clean up temporary layout file
        vm.removeActiveLayout();
    }

    void testLyricsEditorPreservesImageDeckOnSave() {
        // Create a temporary image deck with 2 image slides on disk
        const QString deckTitle = QStringLiteral("__TestImageDeck_%1").arg(QDateTime::currentMSecsSinceEpoch());
        SlideDeck tempDeck(deckTitle);
        SlideData s1;
        s1.lines = {""};
        s1.foregroundImage = "testdir/img1.jpg";
        s1.layouts["Audience"] = "ImageDefault";
        s1.layouts["Stage"] = "StageDefault";

        SlideData s2;
        s2.lines = {""};
        s2.foregroundImage = "testdir/img2.jpg";
        s2.layouts["Audience"] = "ImageDefault";
        s2.layouts["Stage"] = "StageDefault";

        tempDeck.addComponent("Images", {s1, s2});
        tempDeck.setComponentOrder({"Images"});
        Arrangement* arr = tempDeck.appendArrangement("Master");
        arr->appendComponent("Images");
        tempDeck.setDefaultArrangement("Master");
        tempDeck.setActiveArrangement("Master");

        ShowSerializer::saveDeckToFile(&tempDeck);
        const QString savedFileName = tempDeck.sourceFile();
        QVERIFY(!savedFileName.isEmpty());

        LyricsEditorViewModel lyricsVm;
        lyricsVm.loadFromLibrary(savedFileName);
        lyricsVm.saveDeck(true);

        // Reload from disk and verify both image slides are preserved and saved .fohd is display-free
        const QString fullPath = QDir(Library::slidedecksDir()).filePath(savedFileName);
        QFile rawFohd(fullPath);
        QVERIFY(rawFohd.open(QIODevice::ReadOnly | QIODevice::Text));
        const QByteArray rawFohdBytes = rawFohd.readAll();
        rawFohd.close();
        QVERIFY(!rawFohdBytes.contains("\"layouts\""));

        std::unique_ptr<SlideDeck> reloaded(ShowSerializer::loadFohdFile(fullPath, static_cast<QObject*>(nullptr)));
        QVERIFY(reloaded != nullptr);
        const auto slides = reloaded->components().value("Images");
        QCOMPARE(slides.size(), 2);
        QCOMPARE(slides[0].foregroundImage, QString("testdir/img1.jpg"));
        QCOMPARE(slides[1].foregroundImage, QString("testdir/img2.jpg"));
        QCOMPARE(Show::defaultDisplayLayoutsForDeck(reloaded.get()).value(QStringLiteral("Audience")),
                 QStringLiteral("ImageDefault"));

        QFile::remove(fullPath);
    }

    void testSlideDecksImageCrudAndOverlayText() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString img1Path = tempDir.filePath("one.png");
        const QString img2Path = tempDir.filePath("two.png");
        QImage img(64, 36, QImage::Format_RGB32);
        img.fill(Qt::darkGreen);
        QVERIFY(img.save(img1Path, "PNG"));
        img.fill(Qt::darkBlue);
        QVERIFY(img.save(img2Path, "PNG"));

        LyricsEditorViewModel vm;
        const QString deckName = QStringLiteral("__TestImgCrud_%1").arg(QDateTime::currentMSecsSinceEpoch());
        vm.newImageDeck(deckName);
        QCOMPARE(vm.isCurrentDeckImageDeck(), true);
        QCOMPARE(vm.imageSlides().size(), 0);

        // Add two image slides
        vm.addImageSlidesFromUrls({QUrl::fromLocalFile(img1Path), QUrl::fromLocalFile(img2Path)});
        QCOMPARE(vm.imageSlides().size(), 2);

        // Set overlay text on slide 0
        vm.setImageSlideText(0, QStringLiteral("Welcome Home"));
        QCOMPARE(vm.imageSlides().at(0).toMap()["text"].toString(), QString("Welcome Home"));

        // Reorder slide 0 -> 1
        vm.moveImageSlide(0, 1);
        QCOMPARE(vm.imageSlides().at(1).toMap()["text"].toString(), QString("Welcome Home"));
        QCOMPARE(vm.imageSlides().at(0).toMap()["text"].toString(), QString(""));

        // Remove slide 0
        vm.removeImageSlide(0);
        QCOMPARE(vm.imageSlides().size(), 1);
        QCOMPARE(vm.imageSlides().at(0).toMap()["text"].toString(), QString("Welcome Home"));

        // Save, verify library flags it as image deck, then clean up
        vm.saveDeck(false);
        const QString savedFile = vm.currentDeck()->sourceFile();
        QVERIFY(!savedFile.isEmpty());
        bool foundAsImageDeck = false;
        for (const QVariant& item : vm.libraryFiles()) {
            const QVariantMap m = item.toMap();
            if (m["title"].toString() == deckName) {
                foundAsImageDeck = m["isImageDeck"].toBool();
            }
        }
        QVERIFY(foundAsImageDeck);

        vm.removeLibraryItem(QDir(Library::slidedecksDir()).filePath(savedFile));
    }

    void testLayoutEditorViewModelHardeningAndZOrderConsistency() {
        LayoutEditorViewModel vm;
        const QString rawName = QStringLiteral("../Evil:Name_%1").arg(QDateTime::currentMSecsSinceEpoch());
        vm.createNewLayout(rawName, 1920, 1080, QStringLiteral("confidence"));
        QVERIFY(vm.hasActiveLayout());
        const auto cleanup = qScopeGuard([&]() {
            if (vm.hasActiveLayout()) {
                vm.removeActiveLayout();
            }
        });

        // Filename must be sanitized with no traversal characters
        QVERIFY(!vm.layoutName().contains('/'));
        QVERIFY(!vm.layoutName().contains(".."));
        QVERIFY(!vm.layoutName().contains(':'));

        // setCanvasSize pushes a single undo step (1 undo restores 1920x1080)
        QCOMPARE(vm.canvasWidth(), 1920);
        QCOMPARE(vm.canvasHeight(), 1080);
        vm.setCanvasSize(3840, 2160);
        QCOMPARE(vm.canvasWidth(), 3840);
        QCOMPARE(vm.canvasHeight(), 2160);
        vm.undo();
        QCOMPARE(vm.canvasWidth(), 1920);
        QCOMPARE(vm.canvasHeight(), 1080);
        QCOMPARE(vm.canRedo(), true);

        // No-op boundary z-order actions must NOT wipe the redo stack
        const QString topId = vm.layers().first().toMap()["id"].toString();
        const QString bottomId = vm.layers().last().toMap()["id"].toString();
        vm.moveLayerUp(topId);
        vm.bringToFront(topId);
        vm.moveLayerDown(bottomId);
        vm.sendToBack(bottomId);
        QCOMPARE(vm.canRedo(), true);

        // Undo clears dangling selectedElementId when undoing an added element
        vm.setHasSlideImage(true);
        vm.setSelectedElementId(QStringLiteral("slideImage"));
        QCOMPARE(vm.selectedElementId(), QString("slideImage"));
        vm.undo();
        QCOMPARE(vm.hasSlideImage(), false);
        QCOMPARE(vm.selectedElementId(), QString());

        // Locked elements cannot be deleted via removeElement
        vm.setElementLocked(QStringLiteral("mainText"), true);
        vm.removeElement(QStringLiteral("mainText"));
        QCOMPARE(vm.hasMainText(), true);
        vm.setElementLocked(QStringLiteral("mainText"), false);

        // Safe rename preserves layout and updates name
        const QString renamed = QStringLiteral("__TestRenamed_%1").arg(QDateTime::currentMSecsSinceEpoch());
        vm.renameActiveLayout(renamed);
        QVERIFY(vm.hasActiveLayout());
        QCOMPARE(vm.layoutName(), renamed);
    }

    void testLyricsEditorSparseOverlayTextAndEmptyImageDeckReload() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString img1 = tempDir.filePath(QStringLiteral("a.png"));
        const QString img2 = tempDir.filePath(QStringLiteral("b.png"));
        const QString img3 = tempDir.filePath(QStringLiteral("c.png"));
        QImage pix(64, 36, QImage::Format_RGB32);
        pix.fill(Qt::red);   QVERIFY(pix.save(img1, "PNG"));
        pix.fill(Qt::green); QVERIFY(pix.save(img2, "PNG"));
        pix.fill(Qt::blue);  QVERIFY(pix.save(img3, "PNG"));

        const QString deckName = QStringLiteral("__TestSparseImg_%1").arg(QDateTime::currentMSecsSinceEpoch());
        LyricsEditorViewModel vm;
        vm.newImageDeck(deckName);

        // 1. Save empty image deck & reload: Audience must retain ImageDefault
        vm.saveDeck(false);
        const QString savedFile = vm.currentDeck()->sourceFile();
        QVERIFY(!savedFile.isEmpty());
        const auto cleanup = qScopeGuard([&]() {
            vm.removeLibraryItem(QDir(Library::slidedecksDir()).filePath(savedFile));
        });

        vm.loadFromLibrary(savedFile);
        QCOMPARE(vm.isCurrentDeckImageDeck(), true);
        QCOMPARE(Show::defaultDisplayLayoutsForDeck(vm.currentDeck()).value(QStringLiteral("Audience")),
                 QStringLiteral("ImageDefault"));

        // 2. Add 3 slides, set sparse overlay text only on slide 1, verify granular model update (no reset)
        auto* slidesModel = qobject_cast<QAbstractItemModel*>(vm.imageSlidesModel());
        QVERIFY(slidesModel != nullptr);
        vm.addImageSlidesFromUrls({QUrl::fromLocalFile(img1), QUrl::fromLocalFile(img2), QUrl::fromLocalFile(img3)});
        QCOMPARE(vm.imageSlideCount(), 3);
        QCOMPARE(slidesModel->rowCount(), 3);

        int resets = 0;
        int dataChanges = 0;
        QObject::connect(slidesModel, &QAbstractItemModel::modelReset, [&]() { ++resets; });
        QObject::connect(slidesModel, &QAbstractItemModel::dataChanged, [&]() { ++dataChanges; });

        vm.setImageSlideText(1, QStringLiteral("Middle Only"));
        QCOMPARE(resets, 0);
        QVERIFY(dataChanges >= 1);

        // 3. saveDeck(true) must NOT shift/duplicate overlay text or inject a bogus "Default" arrangement
        vm.saveDeck(true);
        const QString fullPath = QDir(Library::slidedecksDir()).filePath(savedFile);
        std::unique_ptr<SlideDeck> reloaded(ShowSerializer::loadFohdFile(fullPath, static_cast<QObject*>(nullptr)));
        QVERIFY(reloaded != nullptr);
        QCOMPARE(reloaded->arrangementCount(), 1);
        QCOMPARE(reloaded->arrangementAt(0)->name(), QString("Master"));

        const auto slides = reloaded->components().value(QStringLiteral("Images"));
        QCOMPARE(slides.size(), 3);
        QCOMPARE(slides[0].lines.join('\n'), QString(""));
        QCOMPARE(slides[1].lines.join('\n'), QString("Middle Only"));
        QCOMPARE(slides[2].lines.join('\n'), QString(""));

        // 4. Verify removeLibraryItem cleans up the copied media directory on disk
        QString safeDeckName = deckName;
        safeDeckName.replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9 -]")), QString());
        const QDir deckMediaDir(QDir(Library::mediaDir()).filePath(safeDeckName.trimmed()));
        QVERIFY(deckMediaDir.exists());
        vm.removeLibraryItem(fullPath);
        QVERIFY(!deckMediaDir.exists());
    }

    void testStageProtocolOpaquePngAndWebStageMediaHardening() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        // 1. Opaque ARGB32 PNG encodes to H.264 MP4 for Chromecast 4K hardware <video> plane; translucent PNG stays PNG
        const QString opaquePath = tempDir.filePath(QStringLiteral("opaque.png"));
        QImage opaqueImg(160, 90, QImage::Format_ARGB32);
        opaqueImg.fill(QColor(40, 120, 200, 255));
        QVERIFY(opaqueImg.save(opaquePath, "PNG"));

        const QList<QByteArray> opaqueChunks = StageProtocol::buildMediaChunkPayloads(QStringLiteral("opaque.png"), opaquePath, 1280);
        QVERIFY(!opaqueChunks.isEmpty());
        const QString opaqueMime = QJsonDocument::fromJson(opaqueChunks.first()).object()["mimeType"].toString();
        QVERIFY(opaqueMime == QLatin1String("video/mp4") || opaqueMime == QLatin1String("image/jpeg"));

        const QString alphaPath = tempDir.filePath(QStringLiteral("alpha.png"));
        QImage alphaImg(128, 72, QImage::Format_ARGB32);
        alphaImg.fill(QColor(40, 120, 200, 128));
        QVERIFY(alphaImg.save(alphaPath, "PNG"));

        const QList<QByteArray> alphaChunks = StageProtocol::buildMediaChunkPayloads(QStringLiteral("alpha.png"), alphaPath, 1280);
        QVERIFY(!alphaChunks.isEmpty());
        QCOMPARE(QJsonDocument::fromJson(alphaChunks.first()).object()["mimeType"].toString(), QString("image/png"));

        // 2. WebStageServer /media/ hardening & streaming (Wait...png, ETag 304, traversal 403, dir.png 404)
        Library::ensureDirectories();
        const QString mediaBase = Library::mediaDir();
        const QString dotsFile = QDir(mediaBase).filePath(QStringLiteral("Wait...test.png"));
        const QString fakeDir = QDir(mediaBase).filePath(QStringLiteral("FakeDir.png"));
        QVERIFY(opaqueImg.save(dotsFile, "PNG"));
        QDir().mkpath(fakeDir);
        const auto cleanup = qScopeGuard([&]() {
            QFile::remove(dotsFile);
            QDir(fakeDir).removeRecursively();
        });

        WebStageServer server;
        QVERIFY(server.start(0));
        const quint16 port = static_cast<quint16>(server.port());

        auto httpGet = [&](const QByteArray& rawReq) -> QByteArray {
            QTcpSocket sock;
            sock.connectToHost(QHostAddress::LocalHost, port);
            if (!sock.waitForConnected(2000)) return {};
            sock.write(rawReq);
            sock.flush();
            QByteArray resp;
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < 2000) {
                QCoreApplication::processEvents();
                if (sock.waitForReadyRead(20)) {
                    resp.append(sock.readAll());
                }
                if (sock.state() == QAbstractSocket::UnconnectedState) {
                    resp.append(sock.readAll());
                    break;
                }
            }
            return resp;
        };

        // Filename with "..." must succeed (200 OK) with nosniff + no-cache + ETag
        const QByteArray r1 = httpGet("GET /media/Wait...test.png HTTP/1.1\r\nHost: localhost\r\n\r\n");
        QVERIFY(r1.startsWith("HTTP/1.1 200 OK\r\n"));
        QVERIFY(r1.contains("Cache-Control: no-cache\r\n"));
        QVERIFY(r1.contains("X-Content-Type-Options: nosniff\r\n"));
        const qsizetype etagIdx = r1.indexOf("ETag: ");
        QVERIFY(etagIdx > 0);
        const qsizetype etagEnd = r1.indexOf("\r\n", etagIdx);
        const QByteArray etagVal = r1.mid(etagIdx + 6, etagEnd - (etagIdx + 6));
        const qsizetype bodyStart = r1.indexOf("\r\n\r\n");
        QVERIFY(bodyStart > 0);
        QCOMPARE(r1.mid(bodyStart + 4).size(), QFileInfo(dotsFile).size());

        // Matching ETag returns 304 Not Modified
        const QByteArray r304 = httpGet("GET /media/Wait...test.png HTTP/1.1\r\nHost: localhost\r\nIf-None-Match: " + etagVal + "\r\n\r\n");
        QVERIFY(r304.startsWith("HTTP/1.1 304 Not Modified\r\n"));

        // Path traversal segment returns 403
        const QByteArray r403 = httpGet("GET /media/../settings.json HTTP/1.1\r\nHost: localhost\r\n\r\n");
        QVERIFY(r403.startsWith("HTTP/1.1 403 Forbidden\r\n"));

        // Directory named *.png must return 404 (never hang)
        const QByteArray rDir = httpGet("GET /media/FakeDir.png HTTP/1.1\r\nHost: localhost\r\n\r\n");
        QVERIFY(rDir.startsWith("HTTP/1.1 404 Not Found\r\n"));

        // 3. MediaImageProvider scaled decode & fill/ expanding mode
        MediaImageProvider provider;
        QImage wideImg(600, 200, QImage::Format_RGB32);
        wideImg.fill(Qt::darkCyan);
        const QString widePath = tempDir.filePath(QStringLiteral("wide.png"));
        QVERIFY(wideImg.save(widePath, "PNG"));

        const QString encodedPath = QString::fromLatin1(QUrl::toPercentEncoding(widePath));
        QSize origSize;
        const QImage fitThumb = provider.requestImage(encodedPath, &origSize, QSize(120, 120));
        QCOMPARE(origSize, QSize(600, 200));
        QCOMPARE(fitThumb.size(), QSize(120, 40));

        const QImage fillThumb = provider.requestImage(QStringLiteral("fill/") + encodedPath, &origSize, QSize(120, 120));
        QCOMPARE(fillThumb.size(), QSize(360, 120));
    }

    void testBatch1LiveOutputAndSlidePreviewOptimizations() {
        // 1. DisplayEngine::minimapTypes() only emits deckChanged() on deck structure changes, NOT slide steps
        {
            DisplayOptions opts;
            opts.audienceDelayMs = 0;
            DisplayEngine engine(opts);
            QSignalSpy deckSpy(&engine, &DisplayEngine::deckChanged);
            QSignalSpy slideSpy(&engine, &DisplayEngine::currentSlideChanged);

            QList<SlideData> slides;
            SlideData s1; s1.componentName = QStringLiteral("Verse 1"); s1.lines = {QStringLiteral("Line 1")};
            SlideData s2; s2.componentName = QStringLiteral("Chorus");  s2.lines = {QStringLiteral("Line 2")};
            SlideData s3; s3.componentName = QStringLiteral("Bridge");  s3.lines = {QStringLiteral("Line 3")};
            slides << s1 << s2 << s3;

            engine.setSlidesContent(slides);
            QCOMPARE(deckSpy.count(), 1);
            QCOMPARE(engine.minimapTypes(), QStringList({QStringLiteral("Verse 1"), QStringLiteral("Chorus"), QStringLiteral("Bridge")}));

            engine.advanceSlides(1);
            engine.advanceSlides(1);
            engine.retreatSlides(1);
            engine.jumpToSlide(0);
            QCOMPARE(deckSpy.count(), 1); // Zero rebuilds on navigation
            QVERIFY(slideSpy.count() >= 5);
        }

        // 2. ScreenModel monitorEnabled toggle must NOT trigger SlideDeckViewModel dataChanged/slidesUpdated storm
        {
            ScreenModel screens;
            ScreenConfig aud; aud.name = QStringLiteral("Audience"); aud.monitorEnabled = true;
            ScreenConfig stg; stg.name = QStringLiteral("Stage");    stg.monitorEnabled = true;
            screens.setScreens({aud, stg});

            SlideDeck deck(QStringLiteral("Test Song"));
            deck.addComponent(QStringLiteral("Verse 1"), {QStringList{QStringLiteral("Hello")}});
            SlideDeckViewModel deckVm(&deck);
            deckVm.setScreenModel(&screens);

            QSignalSpy dataSpy(&deckVm, &QAbstractItemModel::dataChanged);
            QSignalSpy updatedSpy(&deckVm, &SlideDeckViewModel::slidesUpdated);

            // Toggle monitorEnabled -> zero slide refreshes
            QVERIFY(screens.setData(screens.index(0), false, ScreenModel::MonitorEnabledRole));
            QCOMPARE(dataSpy.count(), 0);
            QCOMPARE(updatedSpy.count(), 0);

            // Toggle width/height/fullscreen -> zero slide refreshes
            QVERIFY(screens.setData(screens.index(0), 1280, ScreenModel::WidthRole));
            QCOMPARE(dataSpy.count(), 0);
            QCOMPARE(updatedSpy.count(), 0);

            // Toggle disabled -> exactly ONE CardLayoutRole dataChanged and ZERO slidesUpdated
            QVERIFY(screens.setData(screens.index(0), true, ScreenModel::DisabledRole));
            QCOMPARE(dataSpy.count(), 1);
            QCOMPARE(updatedSpy.count(), 0);
            const QList<int> roles = dataSpy.at(0).at(2).value<QList<int>>();
            QCOMPARE(roles, QList<int>({SlideDeckViewModel::CardLayoutRole}));
        }

        // 3. WebStageServer::stop() is a no-op when already stopped (no spurious serverStateChanged)
        {
            WebStageServer server;
            QSignalSpy stateSpy(&server, &WebStageServer::serverStateChanged);
            server.stop();
            server.stop();
            QCOMPARE(stateSpy.count(), 0);
        }

        // 4. AppContext activeDeck globalBackgroundMediaChanged does not accumulate duplicate connections
        {
            QQmlEngine qmlEngine;
            AppContext appCtx(&qmlEngine);
            appCtx.showModel()->newShow(QStringLiteral("ConnTest"));
            Show* show = appCtx.showModel()->activeShow();
            QVERIFY(show != nullptr);
            SlideDeck* d1 = show->appendDeck(QStringLiteral("Song A"));
            SlideDeck* d2 = show->appendDeck(QStringLiteral("Song B"));
            d1->addComponent(QStringLiteral("Verse 1"), {QStringList{QStringLiteral("A")}});
            d2->addComponent(QStringLiteral("Verse 1"), {QStringList{QStringLiteral("B")}});

            // Bounce back and forth multiple times
            for (int i = 0; i < 5; ++i) {
                appCtx.showModel()->setActiveIndex(0);
                appCtx.showModel()->setActiveIndex(1);
            }
            appCtx.showModel()->setActiveIndex(0);

            QSignalSpy bgSpy(appCtx.displayEngine(), &DisplayEngine::globalBackgroundMediaChanged);
            // Mutating the inactive deck must NOT leak through to DisplayEngine
            d2->setGlobalBackgroundMedia(QStringLiteral("inactive.mp4"));
            QCOMPARE(bgSpy.count(), 0);

            // Mutating the active deck must update DisplayEngine exactly once
            d1->setGlobalBackgroundMedia(QStringLiteral("active.mp4"));
            QCOMPARE(bgSpy.count(), 1);
            QCOMPARE(appCtx.displayEngine()->globalBackgroundMedia(), QStringLiteral("active.mp4"));
        }

        // 5. Real GPU RHI verification of qrc:/fohmedia/shaders/rounded_clip.frag.qsb
        {
            const int kW = 128;
            const int kH = 128;
            QQuickRenderControl renderControl;
            QQuickWindow quickWindow(&renderControl);
            quickWindow.setColor(QColor(0, 0, 0, 0));
            quickWindow.setGeometry(0, 0, kW, kH);

            if (!renderControl.initialize()) {
                QSKIP("Headless QQuickRenderControl RHI backend unavailable in this environment");
            }
            QRhi* rhi = quickWindow.rhi();
            QVERIFY(rhi != nullptr);

            std::unique_ptr<QRhiTexture> colorTex(
                rhi->newTexture(QRhiTexture::RGBA8, QSize(kW, kH), 1,
                                QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
            QVERIFY(colorTex && colorTex->create());
            std::unique_ptr<QRhiRenderBuffer> depthStencil(
                rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, QSize(kW, kH), 1));
            QVERIFY(depthStencil && depthStencil->create());
            QRhiTextureRenderTargetDescription rtDesc(QRhiColorAttachment(colorTex.get()));
            rtDesc.setDepthStencilBuffer(depthStencil.get());
            std::unique_ptr<QRhiTextureRenderTarget> renderTarget(rhi->newTextureRenderTarget(rtDesc));
            QVERIFY(renderTarget != nullptr);
            std::unique_ptr<QRhiRenderPassDescriptor> rpDesc(renderTarget->newCompatibleRenderPassDescriptor());
            QVERIFY(rpDesc != nullptr);
            renderTarget->setRenderPassDescriptor(rpDesc.get());
            QVERIFY(renderTarget->create());
            quickWindow.setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(renderTarget.get()));

            QQmlEngine qmlEngine;
            QQmlComponent comp(&qmlEngine);
            comp.setData(
                "import QtQuick\n"
                "Item {\n"
                "    width: 128; height: 128\n"
                "    Rectangle { id: src; anchors.fill: parent; color: '#ff22cc44'; visible: false; layer.enabled: true }\n"
                "    ShaderEffect {\n"
                "        id: fx; objectName: 'roundedFx'; anchors.fill: parent\n"
                "        property variant source: src\n"
                "        property vector2d itemSize: Qt.vector2d(128, 128)\n"
                "        property real cornerRadius: 36\n"
                "        fragmentShader: 'qrc:/fohmedia/shaders/rounded_clip.frag.qsb'\n"
                "    }\n"
                "}\n",
                QUrl(QStringLiteral("qrc:/rounded_clip_test.qml")));
            QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
            std::unique_ptr<QQuickItem> rootItem(qobject_cast<QQuickItem*>(comp.create()));
            QVERIFY(rootItem != nullptr);
            rootItem->setParentItem(quickWindow.contentItem());

            QQuickItem* fx = rootItem->findChild<QQuickItem*>(QStringLiteral("roundedFx"));
            QVERIFY(fx != nullptr);

            renderControl.polishItems();
            renderControl.beginFrame();
            renderControl.sync();
            renderControl.render();
            QRhiReadbackResult rbResult;
            QRhiResourceUpdateBatch* batch = rhi->nextResourceUpdateBatch();
            batch->readBackTexture(QRhiReadbackDescription(colorTex.get()), &rbResult);
            renderControl.commandBuffer()->resourceUpdate(batch);
            renderControl.endFrame();
            rhi->finish();

            QVERIFY2(fx->property("status").toInt() != 2,
                     qPrintable(QStringLiteral("rounded_clip shader error: %1").arg(fx->property("log").toString())));
            QVERIFY(!rbResult.data.isEmpty());
            const QImage img(reinterpret_cast<const uchar*>(rbResult.data.constData()),
                             rbResult.pixelSize.width(), rbResult.pixelSize.height(),
                             QImage::Format_RGBA8888_Premultiplied);
            const QColor center = img.pixelColor(64, 64);
            const QColor corner = img.pixelColor(2, 2);
            QVERIFY2(center.alpha() > 240 && center.green() > 180,
                     qPrintable(QStringLiteral("Expected opaque green center, got %1").arg(center.name(QColor::HexArgb))));
            QVERIFY2(corner.alpha() < 15,
                     qPrintable(QStringLiteral("Expected transparent clipped corner, got %1").arg(corner.name(QColor::HexArgb))));
        }
    }

    void testBatch2MediaAndImagePipelineOptimizations() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        // 1. MediaImageProvider ForceAsynchronousImageLoading & invalidatePath()
        {
            MediaImageProvider provider;
            QVERIFY(provider.flags().testFlag(QQmlImageProviderBase::ForceAsynchronousImageLoading));

            const QString imgPath = tempDir.filePath(QStringLiteral("inv_test.png"));
            QImage redImg(320, 180, QImage::Format_RGB32);
            redImg.fill(Qt::red);
            QVERIFY(redImg.save(imgPath, "PNG"));

            const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(imgPath));
            QSize origSize;
            const QImage thumb1 = provider.requestImage(encoded, &origSize, QSize(160, 90));
            QCOMPARE(origSize, QSize(320, 180));
            QCOMPARE(thumb1.pixelColor(10, 10), QColor(Qt::red));

            // Overwrite with blue and invalidate -> must re-read blue, not stale red
            QImage blueImg(320, 180, QImage::Format_RGB32);
            blueImg.fill(Qt::blue);
            QVERIFY(blueImg.save(imgPath, "PNG"));

            provider.invalidatePath(imgPath);
            const QImage thumb2 = provider.requestImage(encoded, &origSize, QSize(160, 90));
            QCOMPARE(thumb2.pixelColor(10, 10), QColor(Qt::blue));
        }

        // 2. MediaViewModel header-only getImageDimensions(), no-op refresh(), and async importFiles()
        {
            Library::ensureDirectories();
            const QString srcPath = tempDir.filePath(QStringLiteral("batch2_async_import.png"));
            QImage sample(640, 360, QImage::Format_RGB32);
            sample.fill(Qt::green);
            QVERIFY(sample.save(srcPath, "PNG"));

            MediaViewModel imgVm(QStringLiteral("images"));
            QCOMPARE(imgVm.getImageDimensions(srcPath), QSize(640, 360));

            // No-op refresh must emit 0 modelReset signals
            QSignalSpy resetSpy(&imgVm, &QAbstractItemModel::modelReset);
            imgVm.refresh();
            imgVm.refresh();
            QCOMPARE(resetSpy.count(), 0);

            // Async importFiles copies on worker thread and refreshes model
            const int beforeCount = imgVm.rowCount();
            imgVm.importFiles({QUrl::fromLocalFile(srcPath)});
            QTRY_VERIFY_WITH_TIMEOUT(!imgVm.isImporting() && imgVm.rowCount() >= beforeCount + 1, 5000);

            // Find imported row and delete incrementally (0 modelReset, 1 rowsRemoved)
            int importedRow = -1;
            for (int r = 0; r < imgVm.rowCount(); ++r) {
                const QString name = imgVm.data(imgVm.index(r), MediaViewModel::FileNameRole).toString();
                if (name.startsWith(QStringLiteral("batch2_async_import"))) {
                    importedRow = r;
                    break;
                }
            }
            QVERIFY(importedRow >= 0);

            QSignalSpy removeSpy(&imgVm, &QAbstractItemModel::rowsRemoved);
            const int resetsBeforeDelete = resetSpy.count();
            imgVm.deleteFile(importedRow);
            QCOMPARE(removeSpy.count(), 1);
            QCOMPARE(resetSpy.count(), resetsBeforeDelete);
        }

        // 3. Verify MediaView & MediaPickerDialog do not eagerly instantiate per-delegate MediaPlayers
        {
            QFile mvFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/MediaView.qml");
            QVERIFY(mvFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString mvContent = QString::fromUtf8(mvFile.readAll());
            QVERIFY(mvContent.contains("model: mediaViewRoot.activeTab === 1 ? filteredVideoModel : null"));
            QVERIFY(mvContent.contains("AppContext.videoMediaModel.requestThumbnail("));
            QVERIFY(mvContent.contains("sourceSize: Qt.size(960, 540)"));

            QFile mpFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/MediaPickerDialog.qml");
            QVERIFY(mpFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString mpContent = QString::fromUtf8(mpFile.readAll());
            QVERIFY(mpContent.contains("model: mediaPicker.visible ? mediaPicker.mediaModel : null"));
            QVERIFY(mpContent.contains("AppContext.videoMediaModel.requestThumbnail("));
        }
    }

    void testBatch3SettingsDisplaysAndTimersOptimizations() {
        // 1. SettingsManager: batch resetComponentColors() emits lyricsColorChanged ONCE
        {
            const QString settingsPath = QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
                                             .absoluteFilePath(QStringLiteral("settings.json"));
            QByteArray origBytes;
            bool hadOrig = false;
            {
                QFile f(settingsPath);
                if (f.open(QIODevice::ReadOnly)) {
                    origBytes = f.readAll();
                    hadOrig = true;
                }
            }
            const auto restoreSettings = qScopeGuard([&]() {
                if (hadOrig) {
                    QFile f(settingsPath);
                    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                        f.write(origBytes);
                    }
                } else {
                    QFile::remove(settingsPath);
                }
            });

            SettingsManager sm;
            sm.setIntroComponentColor(QColor("#111111"));
            sm.setVerseComponentColor(QColor("#222222"));
            sm.setChorusComponentColor(QColor("#333333"));

            QSignalSpy colorSpy(&sm, &SettingsManager::lyricsColorChanged);
            sm.resetComponentColors();
            QCOMPARE(colorSpy.count(), 1);
            QCOMPARE(sm.introComponentColor(), QColor("#BDB76B"));
            QCOMPARE(sm.verseComponentColor(), QColor("#0072C6"));
            QCOMPARE(sm.chorusComponentColor(), QColor("#D8005A"));

            // Second call is a complete no-op (0 signals)
            sm.resetComponentColors();
            QCOMPARE(colorSpy.count(), 1);
        }

        // 2. ChromecastManager: no-op updateDeviceStatus() does not bump statusRevision
        {
            ChromecastManager cm;
            QSignalSpy statusSpy(&cm, &ChromecastManager::deviceStatusesChanged);
            cm.updateDeviceStatus(QStringLiteral("192.168.1.50"), 8009, 5, QStringLiteral("Ready"), 12.2, QString());
            QCOMPARE(cm.statusRevision(), 1);
            QCOMPARE(statusSpy.count(), 1);

            // Identical update (same state, label, error, rounded RTT) must be suppressed
            cm.updateDeviceStatus(QStringLiteral("192.168.1.50"), 8009, 5, QStringLiteral("Ready"), 12.4, QString());
            QCOMPARE(cm.statusRevision(), 1);
            QCOMPARE(statusSpy.count(), 1);

            // Real change bumps statusRevision
            cm.updateDeviceStatus(QStringLiteral("192.168.1.50"), 8009, 6, QStringLiteral("Error"), -1.0, QStringLiteral("Timeout"));
            QCOMPARE(cm.statusRevision(), 2);
            QCOMPARE(statusSpy.count(), 2);
        }

        // 3. ScreenModel: atomic batch updates emit 1 dataChanged + 1 screensChanged
        {
            ScreenModel sm;
            sm.addScreen(QStringLiteral("Lobby"));

            QSignalSpy dataSpy(&sm, &QAbstractItemModel::dataChanged);
            QSignalSpy screensSpy(&sm, &ScreenModel::screensChanged);

            sm.setScreenSize(0, 3840, 2160);
            QCOMPARE(dataSpy.count(), 1);
            QCOMPARE(screensSpy.count(), 1);

            sm.setScreenOutputState(0, true, false); // disabled=true forces presentationDisabled=true in 1 batch
            QCOMPARE(dataSpy.count(), 2);
            QCOMPARE(screensSpy.count(), 2);
            const QVariantMap snap = sm.screenAt(0);
            QCOMPARE(snap.value(QStringLiteral("width")).toInt(), 3840);
            QCOMPARE(snap.value(QStringLiteral("height")).toInt(), 2160);
            QCOMPARE(snap.value(QStringLiteral("disabled")).toBool(), true);
            QCOMPARE(snap.value(QStringLiteral("presentationDisabled")).toBool(), true);

            // Switching to Virtual OBS clears isFullscreen atomically
            sm.setScreenFullscreen(0, true);
            dataSpy.clear();
            screensSpy.clear();
            sm.setScreenMode(0, ScreenConfig::VirtualObsDisplay);
            QCOMPARE(dataSpy.count(), 1);
            QCOMPARE(screensSpy.count(), 1);
            QCOMPARE(sm.screenAt(0).value(QStringLiteral("isFullscreen")).toBool(), false);
        }

        // 4. TimerManager: m_tickTimer runs ONLY when a timer is Running or is a Clock
        {
            TimerManager tm;
            QVERIFY(!tm.isTickTimerActive());

            tm.addTimer(QStringLiteral("Countdown"), TimerManager::CountdownDuration, 60000, QDateTime());
            QVERIFY(!tm.isTickTimerActive());

            const QString id = tm.data(tm.index(0), TimerManager::IdRole).toString();
            tm.startTimer(id);
            QVERIFY(tm.isTickTimerActive());

            tm.stopTimer(id);
            QVERIFY(!tm.isTickTimerActive());

            // Adding a Clock activates tick timer; removing it stops tick timer
            tm.addTimer(QStringLiteral("Wall Clock"), TimerManager::Clock, 0, QDateTime());
            QVERIFY(tm.isTickTimerActive());
            const QString clockId = tm.data(tm.index(1), TimerManager::IdRole).toString();
            tm.removeTimer(clockId);
            QVERIFY(!tm.isTickTimerActive());
        }

        // 5. Verify QML lazy-loading and structural hygiene across SettingsView, DisplaysView, TimerControlCard
        {
            QFile svFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SettingsView.qml");
            QVERIFY(svFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString svContent = QString::fromUtf8(svFile.readAll());
            QVERIFY(svContent.contains("id: sectionLoader"));
            QVERIFY(svContent.contains("id: compColorDialogLoader"));
            QVERIFY(svContent.contains("AppContext.settingsManager.resetComponentColors()"));

            QFile dvFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/DisplaysView.qml");
            QVERIFY(dvFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString dvContent = QString::fromUtf8(dvFile.readAll());
            QVERIFY(dvContent.contains("AppContext.chromecastManager.stopDiscovery()"));
            QVERIFY(dvContent.contains("textRole: \"displayLabel\""));
            QVERIFY(dvContent.contains("AppContext.screenModel.screenAt(root.selectedIndex)"));
            QVERIFY(!dvContent.contains("One inspector page per model item"));

            QFile tcFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/TimerControlCard.qml");
            QVERIFY(tcFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString tcContent = QString::fromUtf8(tcFile.readAll());
            QVERIFY(tcContent.contains("id: editStateLoader"));
            QVERIFY(tcContent.contains("signal deleteRequested("));
            QVERIFY(!tcContent.contains("id: deleteDialog"));
        }
    }

    void testBatch4EditorsAndTabSwitchOptimizations() {
        // 1. AppContext::allFontFamilies() caches a non-empty font list
        {
            AppContext ctx(nullptr);
            const QStringList fonts1 = ctx.allFontFamilies();
            const QStringList fonts2 = ctx.allFontFamilies();
            QVERIFY(!fonts1.isEmpty());
            QCOMPARE(fonts1, fonts2);
        }

        // 2. LayoutEditorViewModel: hasActiveLayoutChanged & selectedFontFamilyChanged stay silent on bounds/style edits
        {
            LayoutEditorViewModel vm;
            vm.createNewLayout(QStringLiteral("Batch4TestLayout"), 1920, 1080, QStringLiteral("standard"));
            QVERIFY(vm.hasActiveLayout());

            QSignalSpy hasActiveSpy(&vm, &LayoutEditorViewModel::hasActiveLayoutChanged);
            QSignalSpy fontFamilySpy(&vm, &LayoutEditorViewModel::selectedFontFamilyChanged);
            QSignalSpy styleSpy(&vm, &LayoutEditorViewModel::selectedStyleChanged);

            vm.setSelectedElementId(QStringLiteral("mainText"));
            fontFamilySpy.clear();
            styleSpy.clear();
            hasActiveSpy.clear();

            // Pixel drag / font-size / bold edits must NOT emit hasActiveLayoutChanged or selectedFontFamilyChanged
            vm.setTextBounds(QRect(120, 140, 1600, 700));
            vm.setSelectedFontSize(72);
            vm.setSelectedIsBold(true);
            QCOMPARE(hasActiveSpy.count(), 0);
            QCOMPARE(fontFamilySpy.count(), 0);
            QVERIFY(styleSpy.count() >= 2);

            // Actual font family change MUST emit selectedFontFamilyChanged
            vm.setSelectedFontFamily(QStringLiteral("Monospace"));
            QCOMPARE(fontFamilySpy.count(), 1);
            QCOMPARE(hasActiveSpy.count(), 0);

            // Cleanup created test layout
            vm.removeActiveLayout();
        }

        // 3. LyricsEditorViewModel: native C++ filteredLibraryModel
        {
            LyricsEditorViewModel lvm;
            lvm.newDeck();
            lvm.setCurrentTitle(QStringLiteral("Batch4AmazingGrace"));
            lvm.setRawLyricsText(QStringLiteral("[Verse 1]\nAmazing grace how sweet the sound\n\n[Chorus]\nI once was lost\n"));
            lvm.saveDeck(true);
            lvm.newImageDeck(QStringLiteral("Batch4ImageSlides"));
            lvm.saveDeck(false);
            lvm.refreshLibrary();

            auto* filtered = qobject_cast<QAbstractItemModel*>(lvm.filteredLibraryModel());
            QVERIFY(filtered != nullptr);
            const int totalCount = filtered->rowCount();
            QVERIFY(totalCount >= 2);

            lvm.setLibrarySearchQuery(QStringLiteral("Batch4Amazing"));
            QCOMPARE(lvm.librarySearchQuery(), QStringLiteral("Batch4Amazing"));
            QCOMPARE(filtered->rowCount(), 1);
            QVERIFY(lvm.filteredLibraryFilenameAt(0).contains(QStringLiteral("Batch4AmazingGrace")));

            lvm.setLibraryTypeFilter(QStringLiteral("images"));
            QCOMPARE(filtered->rowCount(), 0);

            lvm.setLibrarySearchQuery(QStringLiteral("Batch4Image"));
            QCOMPARE(filtered->rowCount(), 1);
            QVERIFY(lvm.filteredLibraryFilenameAt(0).contains(QStringLiteral("Batch4ImageSlides")));

            lvm.setLibrarySearchQuery(QString());
            lvm.setLibraryTypeFilter(QStringLiteral("all"));
            QCOMPARE(filtered->rowCount(), totalCount);
        }

        // 4. SlideDeckViewModel: O(N) toSlideDataList() grouping + debounced setSlideText() flush
        {
            SlideDeck deck;
            deck.setName(QStringLiteral("Batch4Song"));
            SlideData v1; v1.lines = { QStringLiteral("Line A") };
            SlideData v2; v2.lines = { QStringLiteral("Line B") };
            SlideData c1; c1.lines = { QStringLiteral("Chorus 1") };
            deck.addComponent(QStringLiteral("Verse 1"), { v1, v2 });
            deck.addComponent(QStringLiteral("Chorus"), { c1 });
            Arrangement* arr = deck.appendArrangement(QStringLiteral("Default"));
            QVERIFY(arr != nullptr);
            arr->setSequence({ QStringLiteral("Verse 1"), QStringLiteral("Chorus"), QStringLiteral("Chorus") });
            deck.setActiveArrangement(QStringLiteral("Default"));

            SlideDeckViewModel sdvm;
            sdvm.setDeck(&deck);
            QCOMPARE(sdvm.rowCount(), 4);

            const QList<SlideData> previewList = sdvm.toSlideDataList();
            QCOMPARE(previewList.size(), 4);
            QCOMPARE(previewList[0].groupSlideCount, 2);
            QCOMPARE(previewList[0].groupSlideIndex, 0);
            QCOMPARE(previewList[1].groupSlideCount, 2);
            QCOMPARE(previewList[1].groupSlideIndex, 1);
            QCOMPARE(previewList[2].groupSlideCount, 1);
            QCOMPARE(previewList[3].groupSlideCount, 1);

            // Debounced setSlideText: rapid edits coalesce slidesUpdated() until flush / saveAllEdits()
            QSignalSpy updatedSpy(&sdvm, &SlideDeckViewModel::slidesUpdated);
            QSignalSpy dataSpy(&sdvm, &QAbstractItemModel::dataChanged);
            sdvm.setSlideText(0, QStringLiteral("Edited A1"));
            sdvm.setSlideText(0, QStringLiteral("Edited A2"));
            sdvm.setSlideText(0, QStringLiteral("Edited A2")); // no-op must not emit dataChanged
            QCOMPARE(updatedSpy.count(), 0); // debounced
            QCOMPARE(dataSpy.count(), 2);    // only 2 actual changes (slide 0 has no predecessor)
            sdvm.saveAllEdits();
            QCOMPARE(updatedSpy.count(), 1);
            QCOMPARE(deck.components().value(QStringLiteral("Verse 1")).first().lines.join('\n'), QStringLiteral("Edited A2"));
        }

        // 5. ShowViewModel: targeted single-row active notification & cached getShowsWithDecks()
        {
            ShowViewModel svm(nullptr);
            svm.newShow(QStringLiteral("Batch4Show"));
            SlideDeck* d1 = new SlideDeck();
            d1->setName(QStringLiteral("DeckOne"));
            SlideDeck* d2 = new SlideDeck();
            d2->setName(QStringLiteral("DeckTwo"));
            SlideDeck* d3 = new SlideDeck();
            d3->setName(QStringLiteral("DeckThree"));
            Show* show = svm.activeShow();
            QVERIFY(show != nullptr);
            show->addDeck(d1);
            show->addDeck(d2);
            show->addDeck(d3);

            QSignalSpy showDataSpy(show, &QAbstractItemModel::dataChanged);
            svm.setActiveIndex(1);
            // Switching active from 0 -> 1 emits targeted single-row dataChanged (topLeft == bottomRight)
            QVERIFY(showDataSpy.count() >= 1);
            for (const QList<QVariant>& args : showDataSpy) {
                QModelIndex topLeft = args[0].toModelIndex();
                QModelIndex bottomRight = args[1].toModelIndex();
                QCOMPARE(topLeft.row(), bottomRight.row());
            }

            const QVariantList cached1 = svm.getShowsWithDecks();
            const QVariantList cached2 = svm.getShowsWithDecks();
            QCOMPARE(cached1.size(), cached2.size());
        }

        // 6. VirtualDisplayOutput: demand-driven single-shot timer stops at rest
        {
            QQmlEngine engine;
            VirtualDisplayOutput vdo(&engine, QStringLiteral("Batch4Virtual"), 320, 180, false);
            QVERIFY(!vdo.isFrameTimerActive());
        }

        // 7. QML structural hygiene checks for Batch 4
        {
            QFile btnFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/FohIconButton.qml");
            QVERIFY(btnFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString btnContent = QString::fromUtf8(btnFile.readAll());
            QVERIFY(btnContent.contains("ToolTip.visible:"));
            QVERIFY(!btnContent.contains("FohToolTip"));
            QVERIFY(!btnContent.contains("ToolTip.text: (control.hovered"));

            QFile mainFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/Main.qml");
            QVERIFY(mainFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString mainContent = QString::fromUtf8(mainFile.readAll());
            QVERIFY(mainContent.contains("palette.toolTipBase: \"#1e1e1e\""));
            QVERIFY(mainContent.contains("sharedToolTipBackground"));
            QVERIFY(!mainContent.contains("MessageDialog"));
            QVERIFY(mainContent.contains("confirmStopPresentationDialog.visible || quitDialog.visible"));

            QFile leFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LayoutEditorView.qml");
            QVERIFY(leFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString leContent = QString::fromUtf8(leFile.readAll());
            QVERIFY(leContent.contains("AppContext.allFontFamilies"));
            QVERIFY(leContent.contains("AppContext.layoutEditorModel.refreshLayouts()"));
            QVERIFY(!leContent.contains("Qt.fontFamilies()"));

            QFile lyrFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LyricsEditorView.qml");
            QVERIFY(lyrFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString lyrContent = QString::fromUtf8(lyrFile.readAll());
            QVERIFY(lyrContent.contains("AppContext.lyricsModel.filteredLibraryModel"));
            QVERIFY(lyrContent.contains("id: rawLyricsSyncTimer"));
            QVERIFY(lyrContent.contains("id: clearSearchBtn"));
            QVERIFY(lyrContent.contains("iconName: \"close\""));
            QVERIFY(lyrContent.contains("defaultArrCombo.syncIndex()"));
            QVERIFY(lyrContent.contains("activeArrCombo.syncIndex()"));
            QVERIFY(!lyrContent.contains("defaultArrCombo.find("));
            QVERIFY(!lyrContent.contains("activeArrCombo.find("));
            QVERIFY(lyrContent.contains("readonly property bool capturesNavigationKeys: libraryList.activeFocus"));
            QVERIFY(lyrContent.contains("function moveSelectionUp()"));
            QVERIFY(lyrContent.contains("function activateSelection()"));
            QVERIFY(lyrContent.contains("libraryList.forceActiveFocus()"));

            QFile svFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/ServicesView.qml");
            QVERIFY(svFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString svContent = QString::fromUtf8(svFile.readAll());
            QVERIFY(svContent.contains("id: arrangementEditorLoader"));
            QVERIFY(svContent.contains("id: newServiceDialogLoader"));
            QVERIFY(svContent.contains("id: loadServiceDialogLoader"));
            QVERIFY(svContent.contains("id: loadLyricsDialogLoader"));
        }
    }

    void testPerDisplayClearForegroundBackgroundAndLock() {
        DisplayOptions opts;
        opts.audienceDelayMs = 0;
        DisplayEngine engine(opts);

        ScreenModel screenModel;
        ScreenConfig aud;
        aud.name = QStringLiteral("Audience");
        aud.hardwareDisplayIndex = ScreenConfig::WebDisplay;
        ScreenConfig stg;
        stg.name = QStringLiteral("Stage");
        stg.hardwareDisplayIndex = ScreenConfig::WebDisplay;
        screenModel.setScreens({aud, stg});
        engine.setScreenModel(&screenModel);

        SlideData s1;
        s1.lines = {QStringLiteral("First Slide")};
        s1.componentName = QStringLiteral("Verse 1");
        s1.foregroundImage = QStringLiteral("fg1.png");

        SlideData s2;
        s2.lines = {QStringLiteral("Second Slide")};
        s2.componentName = QStringLiteral("Chorus");
        s2.foregroundImage = QStringLiteral("fg2.png");

        engine.setGlobalBackgroundMedia(QStringLiteral("motion_bg.mp4"), false);
        engine.setSlidesContent({s1, s2});
        QCOMPARE(engine.currentSlideNumber(), 1);

        // 1. Toggle Clear Foreground & Clear Background independently per display
        QVERIFY(engine.toggleScreenClearForeground(QStringLiteral("Audience")));
        QVERIFY(engine.isScreenForegroundCleared(QStringLiteral("Audience")));
        QVERIFY(!engine.isScreenForegroundCleared(QStringLiteral("Stage")));
        QVERIFY(!engine.isScreenBackgroundCleared(QStringLiteral("Audience")));

        QVERIFY(engine.toggleScreenClearBackground(QStringLiteral("Audience")));
        QVERIFY(engine.isScreenBackgroundCleared(QStringLiteral("Audience")));

        // Effective preview reflects cleared flags
        QVariantMap audPrev = engine.screenEffectivePreviewState(QStringLiteral("Audience"));
        QCOMPARE(audPrev["clearForeground"].toBool(), true);
        QCOMPARE(audPrev["clearBackground"].toBool(), true);
        QCOMPARE(audPrev["locked"].toBool(), false);

        // 2. Advancing to next slide auto-redisplays BOTH Clear Foreground and Clear Background on unlocked screens
        engine.advanceSlides(1);
        QCOMPARE(engine.currentSlideNumber(), 2);
        QVERIFY(!engine.isScreenForegroundCleared(QStringLiteral("Audience")));
        QVERIFY(!engine.isScreenBackgroundCleared(QStringLiteral("Audience")));

        // 3. Clear Foreground on Audience, then Lock Audience -> frozen on Slide 2 with clearForeground=true
        QVERIFY(engine.setScreenClearForeground(QStringLiteral("Audience"), true));
        engine.setScreenLocked(QStringLiteral("Audience"), true);
        QVERIFY(engine.isScreenLocked(QStringLiteral("Audience")));
        QVERIFY(engine.isScreenForegroundCleared(QStringLiteral("Audience")));

        // While locked, Clear Foreground and Clear Background calls must be blocked
        QVERIFY(!engine.setScreenClearForeground(QStringLiteral("Audience"), false));
        QVERIFY(!engine.setScreenClearBackground(QStringLiteral("Audience"), true));
        QVERIFY(engine.isScreenForegroundCleared(QStringLiteral("Audience")));
        QVERIFY(!engine.isScreenBackgroundCleared(QStringLiteral("Audience")));

        // Navigate back to Slide 1 and change background -> Audience stays frozen on Slide 2 + old background!
        engine.setGlobalBackgroundMedia(QStringLiteral("new_bg.mp4"), false);
        engine.jumpToSlide(0);
        QCOMPARE(engine.currentSlideNumber(), 1);

        QVariantMap frozenPrev = engine.screenEffectivePreviewState(QStringLiteral("Audience"));
        QCOMPARE(frozenPrev["locked"].toBool(), true);
        QCOMPARE(frozenPrev["slideText"].toString(), QStringLiteral("Second Slide"));
        QCOMPARE(frozenPrev["foregroundMedia"].toString(), QStringLiteral("fg2.png"));
        QCOMPARE(frozenPrev["globalBackgroundMedia"].toString(), QStringLiteral("motion_bg.mp4"));
        QCOMPARE(frozenPrev["clearForeground"].toBool(), true);

        // Stage was NOT locked, so Stage shows Slide 1 (and Stage never inherits deck globalBackgroundMedia);
        // any non-Stage unlocked screen (e.g. "Lobby") receives the live new_bg.mp4 background.
        QVariantMap stagePrev = engine.screenEffectivePreviewState(QStringLiteral("Stage"));
        QCOMPARE(stagePrev["locked"].toBool(), false);
        QCOMPARE(stagePrev["slideText"].toString(), QStringLiteral("First Slide"));
        QCOMPARE(stagePrev["globalBackgroundMedia"].toString(), QString());
        QVariantMap lobbyPrev = engine.screenEffectivePreviewState(QStringLiteral("Lobby"));
        QCOMPARE(lobbyPrev["slideText"].toString(), QStringLiteral("First Slide"));
        QCOMPARE(lobbyPrev["globalBackgroundMedia"].toString(), QStringLiteral("new_bg.mp4"));

        // 4. Unlocking Audience resets pre-lock clear flags and immediately catches up to Slide 1 + new_bg.mp4
        engine.setScreenLocked(QStringLiteral("Audience"), false);
        QVERIFY(!engine.isScreenLocked(QStringLiteral("Audience")));
        QVERIFY(!engine.isScreenForegroundCleared(QStringLiteral("Audience")));
        QVariantMap unlockedPrev = engine.screenEffectivePreviewState(QStringLiteral("Audience"));
        QCOMPARE(unlockedPrev["slideText"].toString(), QStringLiteral("First Slide"));
        QCOMPARE(unlockedPrev["globalBackgroundMedia"].toString(), QStringLiteral("new_bg.mp4"));
        QCOMPARE(unlockedPrev["clearForeground"].toBool(), false);

        // 5. Verify UI controls & receiver support clearForeground / clearBackground / lock
        QFile svFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/ServicesView.qml");
        QVERIFY(svFile.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString svContent = QString::fromUtf8(svFile.readAll());
        QVERIFY(svContent.contains("toggleScreenClearForeground"));
        QVERIFY(svContent.contains("toggleScreenClearBackground"));
        QVERIFY(svContent.contains("toggleScreenLocked"));
        QVERIFY(svContent.contains("iconName: \"clear-foreground\""));
        QVERIFY(svContent.contains("iconName: \"clear-background\""));

        QFile rxFile(QString(QT_TESTCASE_SOURCEDIR) + "/chromecast-receiver/receiver.js");
        QVERIFY(rxFile.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString rxContent = QString::fromUtf8(rxFile.readAll());
        QVERIFY(rxContent.contains("stateMsg.clearForeground"));
        QVERIFY(rxContent.contains("stateMsg.clearBackground"));
    }

    void testControlServerHttpWebSocketAuthAndCommands() {
        DisplayOptions opts;
        opts.audienceDelayMs = 0;
        DisplayEngine engine(opts);
        ScreenModel screenModel;
        ScreenConfig aud;
        aud.name = QStringLiteral("Audience");
        aud.hardwareDisplayIndex = ScreenConfig::WebDisplay;
        ScreenConfig stg;
        stg.name = QStringLiteral("Stage");
        stg.hardwareDisplayIndex = ScreenConfig::WebDisplay;
        screenModel.setScreens({aud, stg});
        engine.setScreenModel(&screenModel);

        ShowViewModel showModel(nullptr);
        showModel.newShow(QStringLiteral("CompanionTestShow"));
        Show* show = showModel.activeShow();
        QVERIFY(show != nullptr);

        SlideDeck* deck1 = new SlideDeck(QStringLiteral("Opening Song"));
        SlideData d1v1; d1v1.lines = {QStringLiteral("Amazing Grace")}; d1v1.componentName = QStringLiteral("Verse 1");
        SlideData d1c1; d1c1.lines = {QStringLiteral("How sweet the sound")}; d1c1.componentName = QStringLiteral("Chorus");
        deck1->addComponent(QStringLiteral("Verse 1"), {d1v1});
        deck1->addComponent(QStringLiteral("Chorus"), {d1c1});
        Arrangement* arr1 = deck1->appendArrangement(QStringLiteral("Default"));
        arr1->setSequence({QStringLiteral("Verse 1"), QStringLiteral("Chorus")});
        deck1->setActiveArrangement(QStringLiteral("Default"));

        SlideDeck* deck2 = new SlideDeck(QStringLiteral("Closing Song"));
        SlideData d2s1; d2s1.lines = {QStringLiteral("Final Slide")}; d2s1.componentName = QStringLiteral("Outro");
        deck2->addComponent(QStringLiteral("Outro"), {d2s1});
        Arrangement* arr2 = deck2->appendArrangement(QStringLiteral("Default"));
        arr2->setSequence({QStringLiteral("Outro")});
        deck2->setActiveArrangement(QStringLiteral("Default"));

        show->addDeck(deck1);
        show->addDeck(deck2);

        SlideDeckViewModel deckModel;
        QObject::connect(&showModel, &ShowViewModel::activeDeckChanged, &deckModel, &SlideDeckViewModel::setDeck);
        QObject::connect(&deckModel, &SlideDeckViewModel::slidesRebuilt, [&]() {
            engine.setSlidesContent(deckModel.toSlideDataList());
        });
        showModel.setActiveIndex(0);
        deckModel.setDeck(showModel.activeDeck());
        QCOMPARE(engine.totalSlideCount(), 2);

        TimerManager timerManager;
        timerManager.addTimer(QStringLiteral("Countdown"), TimerManager::CountdownDuration, 5 * 60 * 1000, QDateTime());

        SettingsManager settings;
        ControlServer server;
        server.setDisplayEngine(&engine);
        server.setShowViewModel(&showModel);
        server.setSlideDeckViewModel(&deckModel);
        server.setTimerManager(&timerManager);
        server.setScreenModel(&screenModel);
        server.setSettingsManager(&settings);

        const QString secretToken = QStringLiteral("test-pin-9482");
        QVERIFY(server.start(0, false, secretToken));
        QVERIFY(server.isListening());
        const quint16 port = static_cast<quint16>(server.port());
        QVERIFY(port > 0);

        auto httpRoundTrip = [&](const QByteArray& rawReq) -> QByteArray {
            QTcpSocket sock;
            sock.connectToHost(QHostAddress::LocalHost, port);
            if (!sock.waitForConnected(2000)) return {};
            sock.write(rawReq);
            sock.flush();
            QByteArray resp;
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < 2000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                if (sock.bytesAvailable() > 0) resp.append(sock.readAll());
                if (sock.state() == QAbstractSocket::UnconnectedState && sock.bytesAvailable() == 0) break;
                QTest::qWait(5);
            }
            resp.append(sock.readAll());
            return resp;
        };

        // 1. HTTP without token -> 401 Unauthorized
        const QByteArray unauthResp = httpRoundTrip(
            "GET /api/v1/status HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
        QVERIFY(unauthResp.startsWith("HTTP/1.1 401 "));

        // 2. HTTP with valid Bearer token -> 200 OK with full state
        const QByteArray statusResp = httpRoundTrip(
            "GET /api/v1/status HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + secretToken.toUtf8() + "\r\nConnection: close\r\n\r\n");
        QVERIFY(statusResp.startsWith("HTTP/1.1 200 "));
        const QByteArray statusBody = statusResp.mid(statusResp.indexOf("\r\n\r\n") + 4);
        const QJsonObject statusObj = QJsonDocument::fromJson(statusBody).object();
        QCOMPARE(statusObj["ok"].toBool(), true);
        QCOMPARE(statusObj["data"].toObject()["show"].toObject()["deckName"].toString(), QStringLiteral("Opening Song"));
        QCOMPARE(statusObj["data"].toObject()["slide"].toObject()["slideIndex"].toInt(), 1);

        // 3. HTTP POST command: slide.jumpSection -> Chorus (slide 2)
        const QByteArray cmdBody = QByteArrayLiteral("{\"cmd\":\"slide.jumpSection\",\"params\":{\"section\":\"Chorus\"}}");
        const QByteArray cmdResp = httpRoundTrip(
            "POST /api/v1/command HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + secretToken.toUtf8() +
            "\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(cmdBody.size()) +
            "\r\nConnection: close\r\n\r\n" + cmdBody);
        QVERIFY(cmdResp.startsWith("HTTP/1.1 200 "));
        QCOMPARE(engine.currentSlideNumber(), 2);

        // 4. WebSocket connection with interactive auth + masked JSON commands + push events
        auto makeMaskedClientFrame = [](const QByteArray& payload) -> QByteArray {
            QByteArray frame;
            frame.append(static_cast<char>(0x81)); // FIN + Text
            if (payload.size() <= 125) {
                frame.append(static_cast<char>(0x80 | payload.size()));
            } else {
                frame.append(static_cast<char>(0x80 | 126));
                char lenBytes[2];
                qToBigEndian<quint16>(static_cast<quint16>(payload.size()), reinterpret_cast<uchar*>(lenBytes));
                frame.append(lenBytes, 2);
            }
            const uchar mask[4] = {0x37, 0xFA, 0x21, 0x3D};
            frame.append(reinterpret_cast<const char*>(mask), 4);
            for (qsizetype i = 0; i < payload.size(); ++i) {
                frame.append(static_cast<char>(static_cast<uchar>(payload[i]) ^ mask[i & 3]));
            }
            return frame;
        };

        auto decodeServerFrames = [](QByteArray& buf) -> QList<QJsonObject> {
            QList<QJsonObject> out;
            while (buf.size() >= 2) {
                const auto* d = reinterpret_cast<const uchar*>(buf.constData());
                const quint8 opcode = d[0] & 0x0F;
                quint64 len = d[1] & 0x7F;
                qsizetype hdr = 2;
                if (len == 126) {
                    if (buf.size() < 4) break;
                    len = qFromBigEndian<quint16>(d + 2);
                    hdr = 4;
                } else if (len == 127) {
                    if (buf.size() < 10) break;
                    len = qFromBigEndian<quint64>(d + 2);
                    hdr = 10;
                }
                if (buf.size() < hdr + static_cast<qsizetype>(len)) break;
                const QByteArray payload = buf.mid(hdr, static_cast<qsizetype>(len));
                buf.remove(0, hdr + static_cast<qsizetype>(len));
                if (opcode == 0x01) {
                    out.append(QJsonDocument::fromJson(payload).object());
                }
            }
            return out;
        };

        QTcpSocket ws;
        ws.connectToHost(QHostAddress::LocalHost, port);
        QVERIFY(ws.waitForConnected(2000));
        ws.write("GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
        ws.flush();

        QByteArray wsBuf;
        auto pumpWs = [&](int ms = 100) {
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < ms) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                if (ws.bytesAvailable() > 0) wsBuf.append(ws.readAll());
                QTest::qWait(5);
            }
            wsBuf.append(ws.readAll());
        };
        pumpWs(120);
        const qsizetype hdrEnd = wsBuf.indexOf("\r\n\r\n");
        QVERIFY(hdrEnd > 0);
        QVERIFY(wsBuf.left(hdrEnd).contains("101 Switching Protocols"));
        wsBuf.remove(0, hdrEnd + 4);

        auto msgs = decodeServerFrames(wsBuf);
        QVERIFY(!msgs.isEmpty());
        QCOMPARE(msgs.first()["type"].toString(), QStringLiteral("auth_required"));

        // Authenticate via WS auth message
        ws.write(makeMaskedClientFrame(QJsonDocument(QJsonObject{
            {"type", "auth"}, {"token", secretToken}
        }).toJson(QJsonDocument::Compact)));
        ws.flush();
        pumpWs(120);
        msgs = decodeServerFrames(wsBuf);
        QVERIFY(msgs.size() >= 2);
        QCOMPARE(msgs[0]["type"].toString(), QStringLiteral("auth_result"));
        QCOMPARE(msgs[0]["ok"].toBool(), true);
        QCOMPARE(msgs[1]["event"].toString(), QStringLiteral("state.full"));
        QCOMPARE(server.connectedClientCount(), 1);

        // Send Tier 1/2/3 commands over WS: cross-deck slide.next -> Closing Song slide 1
        ws.write(makeMaskedClientFrame(QByteArrayLiteral("{\"id\":\"1\",\"cmd\":\"slide.next\",\"params\":{\"crossDeck\":true}}")));
        ws.write(makeMaskedClientFrame(QByteArrayLiteral("{\"id\":\"2\",\"cmd\":\"timer.start\",\"params\":{\"name\":\"Countdown\"}}")));
        ws.write(makeMaskedClientFrame(QByteArrayLiteral("{\"id\":\"3\",\"cmd\":\"timer.adjust\",\"params\":{\"index\":1,\"deltaSeconds\":60}}")));
        ws.write(makeMaskedClientFrame(QByteArrayLiteral("{\"id\":\"4\",\"cmd\":\"display.toggleClearForeground\",\"params\":{\"screen\":\"Audience\"}}")));
        ws.write(makeMaskedClientFrame(QByteArrayLiteral("{\"id\":\"5\",\"cmd\":\"display.toggleLocked\",\"params\":{\"screen\":\"Audience\"}}")));
        ws.write(makeMaskedClientFrame(QByteArrayLiteral("{\"id\":\"6\",\"cmd\":\"display.toggleClearBackground\",\"params\":{\"screen\":\"Audience\"}}"))); // must fail while locked!
        ws.flush();
        pumpWs(150);

        QCOMPARE(showModel.activeIndex(), 1);
        QCOMPARE(engine.currentSlideNumber(), 1);
        QCOMPARE(timerManager.data(timerManager.index(0, 0), TimerManager::StateRole).toInt(), static_cast<int>(TimerManager::Running));
        QCOMPARE(timerManager.data(timerManager.index(0, 0), TimerManager::DurationMsRole).toLongLong(), 6LL * 60 * 1000);
        QVERIFY(engine.isScreenLocked(QStringLiteral("Audience")));
        QVERIFY(engine.isScreenForegroundCleared(QStringLiteral("Audience")));
        QVERIFY(!engine.isScreenBackgroundCleared(QStringLiteral("Audience")));

        msgs = decodeServerFrames(wsBuf);
        bool sawLockedRejection = false;
        for (const QJsonObject& m : msgs) {
            if (m["type"].toString() == "response" && m["id"].toString() == "6") {
                QCOMPARE(m["ok"].toBool(), false);
                QVERIFY(m["error"].toString().contains("locked", Qt::CaseInsensitive));
                sawLockedRejection = true;
            }
        }
        QVERIFY(sawLockedRejection);

        // 5. Press-twice Stop Presentation safety
        bool ok = false;
        server.executeCommand(QStringLiteral("presentation.start"), {}, &ok);
        QVERIFY(ok);
        QVERIFY(engine.isRunning());

        // First press arms confirmation window (does NOT stop yet!)
        const QJsonObject stop1 = server.executeCommand(QStringLiteral("presentation.stop"), {}, &ok);
        QVERIFY(ok);
        QVERIFY(engine.isRunning());
        QCOMPARE(stop1["data"].toObject()["armed"].toBool(), true);
        QVERIFY(server.isStopArmed());

        // Second press within window stops presentation
        const QJsonObject stop2 = server.executeCommand(QStringLiteral("presentation.stop"), {}, &ok);
        QVERIFY(ok);
        QVERIFY(!engine.isRunning());
        QCOMPARE(stop2["data"].toObject()["stopped"].toBool(), true);
        QVERIFY(!server.isStopArmed());

        // 6. Multi-show navigation (show.next, show.previous -> last deck, show.select, show.load by name with spaces, show.unload)
        const QString savedShowTitle = QStringLiteral("__Companion Test Show %1").arg(QDateTime::currentMSecsSinceEpoch());
        QString savedShowPath;
        {
            Show tempShow(savedShowTitle);
            SlideDeck* td1 = new SlideDeck(QStringLiteral("Segment Intro"));
            SlideData ts1; ts1.lines = {QStringLiteral("Welcome")}; ts1.componentName = QStringLiteral("Intro");
            td1->addComponent(QStringLiteral("Intro"), {ts1});
            Arrangement* ta1 = td1->appendArrangement(QStringLiteral("Default"));
            ta1->setSequence({QStringLiteral("Intro")});
            td1->setActiveArrangement(QStringLiteral("Default"));

            SlideDeck* td2 = new SlideDeck(QStringLiteral("Segment Closing"));
            SlideData ts2; ts2.lines = {QStringLiteral("Thank You")}; ts2.componentName = QStringLiteral("Outro");
            td2->addComponent(QStringLiteral("Outro"), {ts2});
            Arrangement* ta2 = td2->appendArrangement(QStringLiteral("Default"));
            ta2->setSequence({QStringLiteral("Outro")});
            td2->setActiveArrangement(QStringLiteral("Default"));

            tempShow.addDeck(td1);
            tempShow.addDeck(td2);
            QString safeFile = savedShowTitle;
            safeFile.replace(' ', '_');
            savedShowPath = QDir(Library::showsDir()).absoluteFilePath(safeFile + QStringLiteral(".fohs"));
            tempShow.setSourceFile(savedShowPath);
            ShowSerializer::saveShowToFile(&tempShow);
        }
        auto cleanupSavedShow = qScopeGuard([&]() {
            if (!savedShowPath.isEmpty()) QFile::remove(savedShowPath);
        });

        // Load show by name with spaces
        const QJsonObject loadResp = server.executeCommand(
            QStringLiteral("show.load"),
            QJsonObject{{QStringLiteral("name"), savedShowTitle}, {QStringLiteral("activate"), true}},
            &ok);
        QVERIFY(ok);
        QCOMPARE(loadResp["data"].toObject()["showCount"].toInt(), 2);
        QCOMPARE(loadResp["data"].toObject()["showName"].toString(), savedShowTitle);
        QCOMPARE(loadResp["data"].toObject()["deckName"].toString(), QStringLiteral("Segment Intro"));

        // Loading the same show again must not duplicate it
        const QJsonObject loadDupResp = server.executeCommand(
            QStringLiteral("show.load"),
            QJsonObject{{QStringLiteral("name"), savedShowTitle}, {QStringLiteral("activate"), true}},
            &ok);
        QVERIFY(ok);
        QCOMPARE(loadDupResp["data"].toObject()["showCount"].toInt(), 2);

        // show.previous -> jumps to LAST slide deck of previous show ("Closing Song" in CompanionTestShow)
        const QJsonObject prevShowResp = server.executeCommand(QStringLiteral("show.previous"), {}, &ok);
        QVERIFY(ok);
        QCOMPARE(prevShowResp["data"].toObject()["showName"].toString(), QStringLiteral("CompanionTestShow"));
        QCOMPARE(prevShowResp["data"].toObject()["deckName"].toString(), QStringLiteral("Closing Song"));

        // show.next -> jumps straight to FIRST slide deck of next show ("Segment Intro" in savedShowTitle)
        const QJsonObject nextShowResp = server.executeCommand(QStringLiteral("show.next"), {}, &ok);
        QVERIFY(ok);
        QCOMPARE(nextShowResp["data"].toObject()["showName"].toString(), savedShowTitle);
        QCOMPARE(nextShowResp["data"].toObject()["deckName"].toString(), QStringLiteral("Segment Intro"));

        // show.unload by explicit name with spaces
        const QJsonObject unloadNamedResp = server.executeCommand(
            QStringLiteral("show.unload"),
            QJsonObject{{QStringLiteral("name"), savedShowTitle}},
            &ok);
        QVERIFY(ok);
        QCOMPARE(unloadNamedResp["data"].toObject()["showCount"].toInt(), 1);
        QCOMPARE(unloadNamedResp["data"].toObject()["showName"].toString(), QStringLiteral("CompanionTestShow"));

        // show.unload with empty name -> unloads current active show
        const QJsonObject unloadCurResp = server.executeCommand(QStringLiteral("show.unload"), {}, &ok);
        QVERIFY(ok);
        QCOMPARE(unloadCurResp["data"].toObject()["showCount"].toInt(), 0);

        // 7. timer.setTargetTime (hh:mm:ss AM/PM and 24-hour formats)
        const QJsonObject setTimeResp = server.executeCommand(
            QStringLiteral("timer.setTargetTime"),
            QJsonObject{
                {QStringLiteral("index"), 1},
                {QStringLiteral("time"), QStringLiteral("05:00:00 PM")},
                {QStringLiteral("autoStart"), false}
            },
            &ok);
        QVERIFY(ok);
        QCOMPARE(timerManager.data(timerManager.index(0, 0), TimerManager::TypeRole).toInt(),
                 static_cast<int>(TimerManager::CountdownToTime));
        QCOMPARE(timerManager.data(timerManager.index(0, 0), TimerManager::TargetTimeRole).toTime(), QTime(17, 0, 0));
        QCOMPARE(timerManager.data(timerManager.index(0, 0), TimerManager::StateRole).toInt(),
                 static_cast<int>(TimerManager::Stopped));
        Q_UNUSED(setTimeResp);

        // Short AM/PM format + autoStart=true
        server.executeCommand(
            QStringLiteral("timer.setTargetTime"),
            QJsonObject{
                {QStringLiteral("index"), 1},
                {QStringLiteral("time"), QStringLiteral("9:30 AM")},
                {QStringLiteral("autoStart"), true}
            },
            &ok);
        QVERIFY(ok);
        QCOMPARE(timerManager.data(timerManager.index(0, 0), TimerManager::TargetTimeRole).toTime(), QTime(9, 30, 0));
        QCOMPARE(timerManager.data(timerManager.index(0, 0), TimerManager::StateRole).toInt(),
                 static_cast<int>(TimerManager::Running));

        // Invalid time string returns ok=false
        server.executeCommand(
            QStringLiteral("timer.setTargetTime"),
            QJsonObject{{QStringLiteral("index"), 1}, {QStringLiteral("time"), QStringLiteral("not-a-time")}},
            &ok);
        QVERIFY(!ok);

        ws.disconnectFromHost();
        server.stop();
    }

    void testReviewHardeningDisplaySecurityChromecastAndTimers() {
        // ── 1. F1 & F3: LiveOutputWindow per-layer clearForeground outgoing Dissolve preservation & warm video pause/cull ──
        {
            QQmlEngine qmlEngine;
            qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider);
            AppContext appCtx(&qmlEngine);
            qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
            qmlRegisterType(QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"),
                            "fohmedia", 0, 5, "SlidePreview");
            qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
            qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

            const QUrl liveUrl = QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LiveOutputWindow.qml");
            QQmlComponent comp(&qmlEngine, liveUrl);
            QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));

            std::unique_ptr<QQuickItem> rootItem(qobject_cast<QQuickItem*>(comp.create(qmlEngine.rootContext())));
            QVERIFY(rootItem != nullptr);
            rootItem->setWidth(640);
            rootItem->setHeight(360);
            rootItem->setProperty("isStage", false);
            rootItem->setProperty("transitionType", QStringLiteral("Dissolve"));
            rootItem->setProperty("transitionDurationMs", 300);

            QQuickItem* layerA = rootItem->findChild<QQuickItem*>(QStringLiteral("slideLayerA"));
            QQuickItem* layerB = rootItem->findChild<QQuickItem*>(QStringLiteral("slideLayerB"));
            QVERIFY(layerA && layerB);

            rootItem->setProperty("layoutName", QStringLiteral("Default"));
            rootItem->setProperty("slideText", QStringLiteral("Outgoing Dissolve Text"));
            rootItem->setProperty("slideCountText", QStringLiteral("1 / 4"));
            rootItem->setProperty("componentGroupName", QStringLiteral("Verse 1"));
            rootItem->setProperty("currentSlideIndex", 0);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            QCOMPARE(layerA->property("slideText").toString(), QStringLiteral("Outgoing Dissolve Text"));
            QCOMPARE(layerA->property("clearForeground").toBool(), false);
            QCOMPARE(layerA->property("renderText").toBool(), true);

            // Toggle clearForeground -> true during Dissolve: outgoing layerA MUST preserve its text & renderText=true!
            rootItem->setProperty("clearForeground", true);
            QMetaObject::invokeMethod(rootItem.get(), "checkTransition", Qt::DirectConnection);
            QCOMPARE(rootItem->property("dissolving").toBool(), true);
            QCOMPARE(layerA->property("slideText").toString(), QStringLiteral("Outgoing Dissolve Text"));
            QCOMPARE(layerA->property("clearForeground").toBool(), false);
            QCOMPARE(layerA->property("renderText").toBool(), true);
            QCOMPARE(layerB->property("clearForeground").toBool(), true);
            QCOMPARE(layerB->property("slideText").toString(), QString());

            // Verify F3 warm video pause/cull & render-thread OpacityAnimator structure
            QFile liveFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LiveOutputWindow.qml");
            QVERIFY(liveFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString liveSrc = QString::fromUtf8(liveFile.readAll());
            QVERIFY(liveSrc.contains(QStringLiteral("id: bgOpacityAnim")));
            QVERIFY(liveSrc.contains(QStringLiteral("backgroundPlayer.pause()")));
            QVERIFY(liveSrc.contains(QStringLiteral("active: slotRoot.isVideo && slotRoot.mediaPath !== \"\"")));
            QVERIFY(rootItem->findChildren<QObject*>(QStringLiteral("backgroundVideoOutput")).isEmpty());
        }

        // ── 2. F4 & F9: Locked display custom-element isolation across timer pushes + batched setAllScreensClear ──
        {
            ScreenModel screenModel;
            ScreenConfig aud;
            aud.name = QStringLiteral("Audience");
            aud.hardwareDisplayIndex = ScreenConfig::WebDisplay;
            ScreenConfig stg;
            stg.name = QStringLiteral("Stage");
            stg.hardwareDisplayIndex = ScreenConfig::WebDisplay;
            screenModel.setScreens({aud, stg});

            WebStageServer webServer;
            webServer.setEnabledScreenNames({QStringLiteral("Audience"), QStringLiteral("Stage")});
            QVERIFY(webServer.start(0));
            const quint16 webPort = static_cast<quint16>(webServer.port());

            TimerManager timerMgr;
            timerMgr.addTimer(QStringLiteral("Sermon"), TimerManager::CountdownDuration, 120000, QDateTime());

            DisplayOptions opts;
            opts.audienceDelayMs = 0;
            DisplayEngine engine(opts);
            engine.setScreenModel(&screenModel);
            engine.setWebStageServer(&webServer);
            engine.setTimerManager(&timerMgr);

            SlideData s1;
            s1.lines = {QStringLiteral("Verse Lyric")};
            s1.componentName = QStringLiteral("Verse 1");
            s1.groupSlideIndex = 0;
            s1.groupSlideCount = 1;
            SlideData s2;
            s2.lines = {QStringLiteral("Chorus Lyric")};
            s2.componentName = QStringLiteral("Chorus");
            s2.groupSlideIndex = 0;
            s2.groupSlideCount = 1;
            SlideData s3;
            s3.lines = {QStringLiteral("Bridge Lyric")};
            s3.componentName = QStringLiteral("Bridge");
            s3.groupSlideIndex = 0;
            s3.groupSlideCount = 1;
            engine.setSlidesContent({s1, s2, s3});
            engine.start();
            QCOMPARE(engine.activeWebScreenCount(), 2);

            // Connect a Web viewer to Stage
            QTcpSocket stageViewer;
            stageViewer.connectToHost(QHostAddress::LocalHost, webPort);
            QVERIFY(stageViewer.waitForConnected(2000));
            stageViewer.write("GET /ws?screen=Stage HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
            stageViewer.flush();
            QTest::qWait(60);
            stageViewer.readAll();

            // Lock Stage on Slide 1 ("Verse 1", "1 / 3"), then advance engine to Slide 3 ("Bridge", "3 / 3")
            engine.setScreenLocked(QStringLiteral("Stage"), true);
            engine.jumpToSlide(2);

            const QVariantMap lockedStagePrev = engine.screenEffectivePreviewState(QStringLiteral("Stage"));
            QCOMPARE(lockedStagePrev[QStringLiteral("componentName")].toString(), QStringLiteral("Verse 1"));
            QCOMPARE(lockedStagePrev[QStringLiteral("slideCountText")].toString(), QStringLiteral("1 / 3"));
            QCOMPARE(lockedStagePrev[QStringLiteral("minimapActiveIndex")].toInt(), 0);

            // Trigger pushChromecastState() via timer transition -> locked Stage viewer MUST retain frozen custom elements!
            stageViewer.readAll();
            engine.pushChromecastState();
            QByteArray rx;
            QElapsedTimer wt;
            wt.start();
            while (wt.elapsed() < 150 && rx.isEmpty()) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                if (stageViewer.bytesAvailable() > 0) rx.append(stageViewer.readAll());
                QTest::qWait(5);
            }
            QVERIFY(rx.contains("Verse Lyric"));
            QVERIFY(rx.contains("Verse 1"));
            QVERIFY(rx.contains("1 / 3"));
            QVERIFY(!rx.contains("Bridge Lyric"));
            QVERIFY(!rx.contains("3 / 3"));

            // Unlock Stage and verify setAllScreensClear batches into a single screenControlsRevision increment (F9)
            engine.setScreenLocked(QStringLiteral("Stage"), false);
            QSignalSpy revSpy(&engine, &DisplayEngine::screenControlsRevisionChanged);
            const int revBefore = engine.screenControlsRevision();
            engine.setAllScreensClear(true, true);
            QCOMPARE(revSpy.count(), 1);
            QCOMPARE(engine.screenControlsRevision(), revBefore + 1);
            QVERIFY(engine.isScreenForegroundCleared(QStringLiteral("Audience")));
            QVERIFY(engine.isScreenBackgroundCleared(QStringLiteral("Audience")));
            QVERIFY(engine.isScreenForegroundCleared(QStringLiteral("Stage")));
            QVERIFY(engine.isScreenBackgroundCleared(QStringLiteral("Stage")));

            // F8.2: Live display.setOutputState reconciles active outputs while DisplayEngine is running!
            screenModel.setScreenOutputState(1, false, true); // Stage -> monitor_only
            QCOMPARE(engine.activeWebScreenCount(), 1);
            screenModel.setScreenOutputState(1, false, false); // Stage -> live
            QCOMPARE(engine.activeWebScreenCount(), 2);

            stageViewer.disconnectFromHost();
            engine.stop();
            webServer.stop();
        }

        // ── 3. F8.1: TimerManager::adjustTimerDuration on an Expired countdown extends by delta (not full reset) ──
        {
            TimerManager tm;
            tm.addTimer(QStringLiteral("ShortTimer"), TimerManager::CountdownDuration, 60, QDateTime());
            const QString tid = tm.data(tm.index(0, 0), TimerManager::IdRole).toString();
            tm.startTimer(tid);
            QTRY_COMPARE_WITH_TIMEOUT(tm.data(tm.index(0, 0), TimerManager::StateRole).toInt(),
                                      static_cast<int>(TimerManager::Expired), 2500);

            // Adding +60s to an expired 60ms timer must yield 01:00 remaining (not full duration reset!)
            QVERIFY(tm.adjustTimerDuration(tid, 60 * 1000));
            QCOMPARE(tm.data(tm.index(0, 0), TimerManager::StateRole).toInt(),
                     static_cast<int>(TimerManager::Stopped));
            QCOMPARE(tm.getTimerString(tid), QStringLiteral("01:00"));
        }

        // ── 4. F2 & F7: ControlServer CSRF Origin blocking, path confinement, live token eviction & event coalescing ──
        {
            DisplayOptions opts;
            opts.audienceDelayMs = 0;
            DisplayEngine engine(opts);
            ShowViewModel showModel(nullptr);
            showModel.newShow(QStringLiteral("SecReviewShow"));
            Show* sh = showModel.activeShow();
            SlideDeck* d1 = new SlideDeck(QStringLiteral("Song A"));
            SlideData sA; sA.lines = {QStringLiteral("A")}; sA.componentName = QStringLiteral("Verse");
            d1->addComponent(QStringLiteral("Verse"), {sA});
            d1->appendArrangement(QStringLiteral("Default"))->setSequence({QStringLiteral("Verse")});
            d1->setActiveArrangement(QStringLiteral("Default"));
            SlideDeck* d2 = new SlideDeck(QStringLiteral("Song B"));
            SlideData sB; sB.lines = {QStringLiteral("B")}; sB.componentName = QStringLiteral("Chorus");
            d2->addComponent(QStringLiteral("Chorus"), {sB});
            d2->appendArrangement(QStringLiteral("Default"))->setSequence({QStringLiteral("Chorus")});
            d2->setActiveArrangement(QStringLiteral("Default"));
            sh->addDeck(d1);
            sh->addDeck(d2);

            SlideDeckViewModel deckModel;
            QObject::connect(&showModel, &ShowViewModel::activeDeckChanged, &deckModel, &SlideDeckViewModel::setDeck);
            QObject::connect(&deckModel, &SlideDeckViewModel::slidesRebuilt, [&]() {
                engine.setSlidesContent(deckModel.toSlideDataList());
            });
            showModel.setActiveIndex(0);
            deckModel.setDeck(showModel.activeDeck());

            ControlServer server;
            server.setDisplayEngine(&engine);
            server.setShowViewModel(&showModel);
            server.setSlideDeckViewModel(&deckModel);
            // Start with EMPTY auth token (default localhost configuration)
            QVERIFY(server.start(0, false, QString()));
            const quint16 port = static_cast<quint16>(server.port());

            auto rawHttp = [&](const QByteArray& req) -> QByteArray {
                QTcpSocket s;
                s.connectToHost(QHostAddress::LocalHost, port);
                if (!s.waitForConnected(2000)) return {};
                s.write(req);
                s.flush();
                QByteArray out;
                QElapsedTimer t;
                t.start();
                while (t.elapsed() < 1500) {
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                    if (s.bytesAvailable() > 0) out.append(s.readAll());
                    if (s.state() == QAbstractSocket::UnconnectedState && s.bytesAvailable() == 0) break;
                    QTest::qWait(5);
                }
                out.append(s.readAll());
                return out;
            };

            // Cross-origin HTTP request from browser tab without auth token -> 403 Forbidden (no wildcard CORS!)
            const QByteArray csrfHttp = rawHttp(
                "POST /api/v1/command HTTP/1.1\r\nHost: 127.0.0.1\r\nOrigin: https://attacker.example\r\n"
                "Content-Type: application/json\r\nContent-Length: 31\r\nConnection: close\r\n\r\n"
                "{\"cmd\":\"presentation.start\"}   ");
            QVERIFY(csrfHttp.startsWith("HTTP/1.1 403 "));
            QVERIFY(!csrfHttp.contains("Access-Control-Allow-Origin: *"));

            // Cross-origin WebSocket Upgrade from browser tab without auth token -> 403 Forbidden
            const QByteArray csrfWs = rawHttp(
                "GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nOrigin: https://attacker.example\r\n"
                "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n");
            QVERIFY(csrfWs.startsWith("HTTP/1.1 403 "));

            // Arbitrary path outside Library::showsDir() rejected by show.load
            QTemporaryDir outsideDir;
            QVERIFY(outsideDir.isValid());
            const QString outsideShow = outsideDir.filePath(QStringLiteral("outside.fohs"));
            {
                QFile f(outsideShow);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("{\"show_title\":\"Outside\"}");
            }
            bool cmdOk = true;
            server.executeCommand(QStringLiteral("show.load"), QJsonObject{{QStringLiteral("name"), outsideShow}}, &cmdOk);
            QVERIFY(!cmdOk);

            // Connect legitimate native WS client (no Origin header)
            QTcpSocket ws;
            ws.connectToHost(QHostAddress::LocalHost, port);
            QVERIFY(ws.waitForConnected(2000));
            ws.write("GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n");
            ws.flush();
            QTRY_COMPARE_WITH_TIMEOUT(server.connectedClientCount(), 1, 1500);
            QTest::qWait(40);
            ws.readAll();

            // F2: Switching decks coalesces multiple signals into a SINGLE state.show frame
            showModel.setActiveIndex(1);
            QByteArray coalescedBuf;
            QElapsedTimer ct;
            ct.start();
            while (ct.elapsed() < 80) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                if (ws.bytesAvailable() > 0) coalescedBuf.append(ws.readAll());
                QTest::qWait(5);
            }
            QCOMPARE(coalescedBuf.count(QByteArray("\"event\":\"state.show\"")), 1);

            // F7: Enabling an Auth Token live immediately evicts existing open WS clients with 4001!
            server.setAuthToken(QStringLiteral("newly-generated-token"));
            QCOMPARE(server.connectedClientCount(), 0);
            QTRY_COMPARE_WITH_TIMEOUT(ws.state(), QAbstractSocket::UnconnectedState, 1500);

            if (!sh->sourceFile().isEmpty()) {
                QFile::remove(sh->sourceFile());
            }
            server.stop();
        }

        // ── 5. F5, F6, F10: Chromecast synthetic ID upgrade, DHCP swap block, and hardware-UUID auto-follow ──
        {
            auto buildCastMdnsPackets = [](const QString& instanceLabel,
                                           const QString& hostLabel,
                                           const QString& uuid,
                                           const QString& friendlyName,
                                           quint8 ipA, quint8 ipB, quint8 ipC, quint8 ipD,
                                           quint16 port = 8009) -> QList<QByteArray> {
                auto appendLabels = [](QByteArray& pkt, const QStringList& labels) {
                    for (const QString& l : labels) {
                        const QByteArray u = l.toUtf8();
                        pkt.append(static_cast<char>(u.size()));
                        pkt.append(u);
                    }
                    pkt.append('\0');
                };
                auto appendU16 = [](QByteArray& pkt, quint16 v) {
                    char b[2];
                    qToBigEndian<quint16>(v, reinterpret_cast<uchar*>(b));
                    pkt.append(b, 2);
                };
                auto appendU32 = [](QByteArray& pkt, quint32 v) {
                    char b[4];
                    qToBigEndian<quint32>(v, reinterpret_cast<uchar*>(b));
                    pkt.append(b, 4);
                };

                QByteArray pkt1;
                appendU16(pkt1, 0);
                appendU16(pkt1, 0x8400);
                appendU16(pkt1, 0);
                appendU16(pkt1, 3);
                appendU16(pkt1, 0);
                appendU16(pkt1, 0);

                const quint16 svcOff = static_cast<quint16>(pkt1.size());
                appendLabels(pkt1, {QStringLiteral("_googlecast"), QStringLiteral("_tcp"), QStringLiteral("local")});
                appendU16(pkt1, 12);
                appendU16(pkt1, 1);
                appendU32(pkt1, 120);
                QByteArray ptrRdata;
                const QByteArray instUtf8 = instanceLabel.toUtf8();
                ptrRdata.append(static_cast<char>(instUtf8.size()));
                ptrRdata.append(instUtf8);
                appendU16(ptrRdata, static_cast<quint16>(0xC000 | svcOff));
                appendU16(pkt1, static_cast<quint16>(ptrRdata.size()));
                const quint16 instOff = static_cast<quint16>(pkt1.size());
                pkt1.append(ptrRdata);

                appendU16(pkt1, static_cast<quint16>(0xC000 | instOff));
                appendU16(pkt1, 33);
                appendU16(pkt1, 1);
                appendU32(pkt1, 120);
                QByteArray srvRdata;
                appendU16(srvRdata, 0);
                appendU16(srvRdata, 0);
                appendU16(srvRdata, port);
                appendLabels(srvRdata, {hostLabel, QStringLiteral("local")});
                appendU16(pkt1, static_cast<quint16>(srvRdata.size()));
                pkt1.append(srvRdata);

                appendU16(pkt1, static_cast<quint16>(0xC000 | instOff));
                appendU16(pkt1, 16);
                appendU16(pkt1, 1);
                appendU32(pkt1, 120);
                QByteArray txtRdata;
                for (const QByteArray& kv : {QByteArray("id=") + uuid.toUtf8(),
                                             QByteArray("fn=") + friendlyName.toUtf8(),
                                             QByteArray("md=Chromecast")}) {
                    txtRdata.append(static_cast<char>(kv.size()));
                    txtRdata.append(kv);
                }
                appendU16(pkt1, static_cast<quint16>(txtRdata.size()));
                pkt1.append(txtRdata);

                QByteArray pkt2;
                appendU16(pkt2, 0);
                appendU16(pkt2, 0x8400);
                appendU16(pkt2, 0);
                appendU16(pkt2, 1);
                appendU16(pkt2, 0);
                appendU16(pkt2, 0);
                appendLabels(pkt2, {hostLabel, QStringLiteral("local")});
                appendU16(pkt2, 1);
                appendU16(pkt2, 1);
                appendU32(pkt2, 120);
                appendU16(pkt2, 4);
                pkt2.append(static_cast<char>(ipA));
                pkt2.append(static_cast<char>(ipB));
                pkt2.append(static_cast<char>(ipC));
                pkt2.append(static_cast<char>(ipD));
                return {pkt1, pkt2};
            };

            ScreenModel sm;
            ChromecastManager mgr;
            mgr.setScreenModel(&sm);

            // (a) F6: Synthetic fallback ID "127.0.0.1:1" must NOT false-positive mismatch when TXT UUID arrives,
            // and must auto-upgrade ScreenModel's target.id to the real UUID!
            for (const QByteArray& p : buildCastMdnsPackets(
                     QStringLiteral("StageTV"), QStringLiteral("stage-tv"),
                     QStringLiteral("uuid_stage_tv_real_001"), QStringLiteral("Stage TV"),
                     127, 0, 0, 1, 1)) {
                mgr.discoveryModel()->processDatagram(p);
            }

            ScreenConfig ccCfg;
            ccCfg.name = QStringLiteral("Stage");
            ccCfg.hardwareDisplayIndex = ScreenConfig::ChromecastDisplay;
            sm.setScreens({ccCfg});
            QVERIFY(sm.addChromecastTarget(0, QString(), QStringLiteral("Stage TV"), QStringLiteral("127.0.0.1"), 1, false));
            QCOMPARE(sm.screens().first().chromecastTargets.first().id, QStringLiteral("127.0.0.1:1"));

            {
                ChromecastDisplayOutput out(sm.screens().first(), QStringLiteral("ABCD1234"), &mgr);
                QSignalSpy warnSpy(&out, &ChromecastDisplayOutput::warningOccurred);
                QVERIFY(out.start());
                QCOMPARE(warnSpy.count(), 0);
                QCOMPARE(out.clientCount(), 1);
                QCOMPARE(sm.screens().first().chromecastTargets.first().id, QStringLiteral("uuid_stage_tv_real_001"));
                out.stop(false);
            }

            // (b) F5 & F10: DHCP swap! Lobby TV now sits at 127.0.0.1:1 while Stage TV is offline -> MUST block & warn!
            for (const QByteArray& p : buildCastMdnsPackets(
                     QStringLiteral("LobbyTV"), QStringLiteral("lobby-tv"),
                     QStringLiteral("uuid_lobby_tv_other_999"), QStringLiteral("Lobby TV"),
                     127, 0, 0, 1, 1)) {
                mgr.discoveryModel()->processDatagram(p);
            }

            {
                ChromecastDisplayOutput out(sm.screens().first(), QStringLiteral("ABCD1234"), &mgr);
                QSignalSpy warnSpy(&out, &ChromecastDisplayOutput::warningOccurred);
                QVERIFY(out.start());
                QCOMPARE(out.clientCount(), 0);
                QCOMPARE(warnSpy.count(), 1);
                QCOMPARE(mgr.getDeviceStatus(QStringLiteral("127.0.0.1"), 1)[QStringLiteral("label")].toString(),
                         QStringLiteral("Device ID Mismatch"));

                // (c) F10: Stage TV powers on and announces its real UUID at new DHCP IP 127.0.0.2:1 -> auto-follows live!
                for (const QByteArray& p : buildCastMdnsPackets(
                         QStringLiteral("StageTV"), QStringLiteral("stage-tv"),
                         QStringLiteral("uuid_stage_tv_real_001"), QStringLiteral("Stage TV"),
                         127, 0, 0, 2, 1)) {
                    mgr.discoveryModel()->processDatagram(p);
                }
                QCOMPARE(out.clientCount(), 1);
                QCOMPARE(sm.screens().first().chromecastTargets.first().host, QStringLiteral("127.0.0.2"));
                out.stop(false);
            }
            mgr.setPassiveDiscoveryRequired(false);
            mgr.stopDiscovery();
        }
    }

    void testShowScopedDisplayLayoutsBackgroundOnlyAndLayoutPresets() {
        Library::ensureDirectories();

        // ── 1. Show-scoped display_layouts persistence, duplicate-song independence, moveDeck & reloadDeck preservation ──
        {
            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());
            const QString deckBaseName = QStringLiteral("__TestCradle_%1.fohd").arg(QDateTime::currentMSecsSinceEpoch());
            const QString deckFullPath = QDir(Library::slidedecksDir()).filePath(deckBaseName);
            const QString showFullPath = tempDir.filePath(QStringLiteral("ChristmasEve.fohs"));
            const auto cleanup = qScopeGuard([&]() {
                QFile::remove(deckFullPath);
                QFile::remove(showFullPath);
            });

            {
                SlideDeck masterDeck(QStringLiteral("A Cradle in Bethlehem"));
                masterDeck.setSourceFile(deckBaseName);
                SlideData s1; s1.lines = {QStringLiteral("Sing sweet and low a lullaby"), QStringLiteral("Till angels say amen")};
                masterDeck.addComponent(QStringLiteral("Chorus"), {s1});
                masterDeck.setComponentOrder({QStringLiteral("Chorus")});
                masterDeck.appendArrangement(QStringLiteral("Congregational"))->setSequence({QStringLiteral("Chorus")});
                masterDeck.appendArrangement(QStringLiteral("Soloist"))->setSequence({QStringLiteral("Chorus")});
                masterDeck.setDefaultArrangement(QStringLiteral("Congregational"));
                masterDeck.setActiveArrangement(QStringLiteral("Congregational"));
                ShowSerializer::saveDeckToFile(&masterDeck);
            }

            // Saved .fohd file MUST NOT contain any display "layouts" key
            {
                QFile f(deckFullPath);
                QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
                QVERIFY(!f.readAll().contains("\"layouts\""));
            }

            ShowViewModel showVm(nullptr);
            SlideDeckViewModel deckVm;
            QObject::connect(&showVm, &ShowViewModel::activeDeckChanged, &deckVm, [&](SlideDeck* d) {
                deckVm.setDisplayLayouts(showVm.activeDeckDisplayLayouts(), false);
                deckVm.setDeck(d);
            });
            QObject::connect(&showVm, &ShowViewModel::activeScreenLayoutMappingsChanged, &deckVm, [&]() {
                deckVm.setDisplayLayouts(showVm.activeDeckDisplayLayouts(), !deckVm.isDeckSwitching());
            });

            auto* show = new Show(QStringLiteral("Christmas Eve"), &showVm);
            show->setSourceFile(showFullPath);
            ShowSerializer::loadFohdFile(deckFullPath, show, QStringLiteral("Congregational"));
            ShowSerializer::loadFohdFile(deckFullPath, show, QStringLiteral("Soloist"));
            QCOMPARE(show->deckCount(), 2);

            // Slot 0: Congregational (Audience -> Default). Slot 1: Special Song (Audience -> Background Only, Stream -> LowerThird)
            show->setDeckLayoutForScreen(1, QStringLiteral("Audience"), QStringLiteral("Background Only"));
            show->setDeckLayoutForScreen(1, QStringLiteral("Stream"), QStringLiteral("LowerThird"));
            ShowSerializer::saveShowToFile(show);

            // Load the saved .fohs into ShowViewModel and verify independent per-slot display_layouts
            showVm.loadShow(showFullPath);
            Show* loadedShow = showVm.activeShow();
            QVERIFY(loadedShow != nullptr);
            QCOMPARE(loadedShow->deckCount(), 2);
            QCOMPARE(loadedShow->deckLayoutForScreen(0, QStringLiteral("Audience")), QStringLiteral("Default"));
            QCOMPARE(loadedShow->deckLayoutForScreen(1, QStringLiteral("Audience")), QStringLiteral("Background Only"));
            QCOMPARE(loadedShow->deckLayoutForScreen(1, QStringLiteral("Stream")), QStringLiteral("LowerThird"));

            // Slot 0 active: Audience does NOT suppress text
            showVm.setActiveIndex(0);
            QCOMPARE(showVm.activeAudienceLayout(), QStringLiteral("Default"));
            QCOMPARE(showVm.activeAudienceSuppressesText(), false);
            QCOMPARE(deckVm.getCardLayout(0), QStringLiteral("Default"));

            // Slot 1 active: Audience is "Background Only", suppresses text on Audience, YET card layout stays "Default"!
            showVm.setActiveIndex(1);
            QCOMPARE(showVm.activeAudienceLayout(), QStringLiteral("Background Only"));
            QCOMPARE(showVm.activeAudienceSuppressesText(), true);
            QCOMPARE(deckVm.toSlideDataList().first().layouts.value(QStringLiteral("Audience")),
                     QStringLiteral("Background Only"));
            QCOMPARE(deckVm.getCardLayout(0), QStringLiteral("Default"));

            // Reloading the library .fohd after a lyric edit MUST preserve Slot 1's Show-scoped display_layouts!
            {
                std::unique_ptr<SlideDeck> edited(ShowSerializer::loadFohdFile(deckFullPath));
                QVERIFY(edited != nullptr);
                auto comps = edited->components();
                comps[QStringLiteral("Chorus")][0].lines = {QStringLiteral("Updated Lyric For Singers")};
                edited->setComponents(comps);
                ShowSerializer::saveDeckToFile(edited.get());
            }
            showVm.reloadDeck(deckBaseName);
            QCOMPARE(loadedShow->deckLayoutForScreen(0, QStringLiteral("Audience")), QStringLiteral("Default"));
            QCOMPARE(loadedShow->deckLayoutForScreen(1, QStringLiteral("Audience")), QStringLiteral("Background Only"));
            QCOMPARE(loadedShow->deckLayoutForScreen(1, QStringLiteral("Stream")), QStringLiteral("LowerThird"));
            QCOMPARE(deckVm.selectedSlideText(), QStringLiteral("Updated Lyric For Singers"));

            // Reordering slots moves display_layouts in lockstep
            loadedShow->moveDeck(1, 0);
            QCOMPARE(loadedShow->deckLayoutForScreen(0, QStringLiteral("Audience")), QStringLiteral("Background Only"));
            QCOMPARE(loadedShow->deckLayoutForScreen(1, QStringLiteral("Audience")), QStringLiteral("Default"));
        }

        // ── 2. Legacy .fohs + .fohd automatic migration + custom no-text layout ("Default NOFG") card fallback ──
        {
            LayoutEditorViewModel layoutVm;
            const QString noFgName = QStringLiteral("__TestDefaultNOFG_%1").arg(QDateTime::currentMSecsSinceEpoch());
            layoutVm.createNewLayout(noFgName, 3840, 1080, QStringLiteral("blank"));
            QVERIFY(layoutVm.hasActiveLayout());
            QCOMPARE(layoutVm.canvasWidth(), 3840);
            QCOMPARE(layoutVm.canvasHeight(), 1080);
            QCOMPARE(layoutVm.hasMainText(), false);
            const QString createdNoFgName = layoutVm.layoutName();
            const QString noFgFilePath = QDir(Library::layoutsDir()).filePath(createdNoFgName + QStringLiteral(".fohl"));
            const auto layoutCleanup = qScopeGuard([&]() {
                QFile::remove(noFgFilePath);
                Library::invalidateLayoutCache(createdNoFgName);
            });

            // Saved .fohl file MUST NOT contain "targetScreen"
            {
                QFile lf(noFgFilePath);
                QVERIFY(lf.open(QIODevice::ReadOnly | QIODevice::Text));
                QVERIFY(!lf.readAll().contains("\"targetScreen\""));
            }

            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());
            const QString legDeckName = QStringLiteral("__TestLegacyMig_%1.fohd").arg(QDateTime::currentMSecsSinceEpoch());
            const QString legDeckPath = QDir(Library::slidedecksDir()).filePath(legDeckName);
            const QString legShowPath = tempDir.filePath(QStringLiteral("LegacyShow.fohs"));
            const auto migCleanup = qScopeGuard([&]() {
                QFile::remove(legDeckPath);
                QFile::remove(legShowPath);
            });

            // Write legacy .fohd WITH per-slide "layouts" and legacy .fohs WITHOUT "display_layouts"
            {
                QFile df(legDeckPath);
                QVERIFY(df.open(QIODevice::WriteOnly | QIODevice::Text));
                const QByteArray legacyFohd = QStringLiteral(R"({
                    "format_version": 1,
                    "metadata": { "title": "Legacy Special Song" },
                    "component_order": ["Verse 1"],
                    "components": {
                        "Verse 1": [
                            {
                                "lines": ["Legacy Vocal Cue"],
                                "layouts": { "Audience": "%1", "Stage": "StageDefault" }
                            }
                        ]
                    },
                    "arrangements": { "Default": ["Verse 1"] },
                    "default_arrangement": "Default"
                })").arg(createdNoFgName).toUtf8();
                df.write(legacyFohd);
                df.close();

                QFile sf(legShowPath);
                QVERIFY(sf.open(QIODevice::WriteOnly | QIODevice::Text));
                const QByteArray legacyFohs = QStringLiteral(R"({
                    "format_version": 1,
                    "show_title": "Legacy Service",
                    "decks": [ { "deck": "%1", "arrangement": "Default" } ]
                })").arg(legDeckName).toUtf8();
                sf.write(legacyFohs);
                sf.close();
            }

            std::unique_ptr<Show> migratedShow(ShowSerializer::loadFohsFile(legShowPath));
            QVERIFY(migratedShow != nullptr);
            QCOMPARE(migratedShow->deckCount(), 1);
            QCOMPARE(migratedShow->deckLayoutForScreen(0, QStringLiteral("Audience")), createdNoFgName);
            QCOMPARE(migratedShow->deckLayoutForScreen(0, QStringLiteral("Stage")), QStringLiteral("StageDefault"));

            // Operator cue card MUST fall back to "Default" (never blank createdNoFgName and never "StageDefault")!
            SlideDeckViewModel cardVm;
            cardVm.setDisplayLayouts(migratedShow->deckDisplayLayouts(0), false);
            cardVm.setDeck(migratedShow->deckAt(0));
            QCOMPARE(cardVm.rowCount(), 1);
            QCOMPARE(cardVm.getCardLayout(0), QStringLiteral("Default"));
        }

        // ── 3. QML structural verification for Arrangement Editor indicators/popup & display-free editors ──
        {
            QFile svFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/ServicesView.qml");
            QVERIFY(svFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString svSrc = QString::fromUtf8(svFile.readAll());
            QVERIFY(svSrc.contains(QStringLiteral("text: \"ARRANGEMENT EDITOR\"")));
            QVERIFY(svSrc.contains(QStringLiteral("tooltipText: \"Edit Arrangement\"")));
            QVERIFY(svSrc.contains(QStringLiteral("id: displayLayoutsDialogLoader")));
            QVERIFY(svSrc.contains(QStringLiteral("id: displayLayoutsDialog")));
            QVERIFY(svSrc.contains(QStringLiteral("id: openDisplayLayoutsBtn")));
            QVERIFY(svSrc.contains(QStringLiteral("AppContext.showModel.activeScreenLayoutMappings")));
            QVERIFY(svSrc.contains(QStringLiteral("id: svcSlideCardLayoutCombo")));
            QVERIFY(svSrc.contains(QStringLiteral("id: slideCardLayoutPill")));
            QVERIFY(svSrc.contains(QStringLiteral("component DeckLayoutPills : RowLayout")));
            QVERIFY(svSrc.contains(QStringLiteral("id: collapsedLayoutPillsBar")));
            QVERIFY(svSrc.contains(QStringLiteral("id: editorLayoutPillsBar")));
            QVERIFY(svSrc.contains(QStringLiteral("AppContext.showModel.setActiveDeckSlideCardLayout")));

            QFile lyrFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LyricsEditorView.qml");
            QVERIFY(lyrFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString lyrSrc = QString::fromUtf8(lyrFile.readAll());
            QVERIFY(lyrSrc.contains(QStringLiteral("text: \"BACKGROUND MEDIA\"")));
            QVERIFY(!lyrSrc.contains(QStringLiteral("screenLayoutMappings")));
            QVERIFY(!lyrSrc.contains(QStringLiteral("previewScreen")));

            QFile leFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LayoutEditorView.qml");
            QVERIFY(leFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString leSrc = QString::fromUtf8(leFile.readAll());
            QVERIFY(leSrc.contains(QStringLiteral("text: \"PRESET GEOMETRY FROM\"")));
            QVERIFY(leSrc.contains(QStringLiteral("text: \"STARTING TEMPLATE\"")));
            QVERIFY(leSrc.contains(QStringLiteral("Slide Cards (1920 \\u00D7 1080)")));
            QVERIFY(!leSrc.contains(QStringLiteral("targetScreen")));
        }

        // ── 4. Show-scoped Slide Card layout override (per deck slot / arrangement in Show, Audience fallback when unset) ──
        {
            LayoutEditorViewModel layoutVm;
            const QString audCustomReq = QStringLiteral("__TestAudPine_%1").arg(QDateTime::currentMSecsSinceEpoch());
            layoutVm.createNewLayout(audCustomReq, 1920, 1080, QStringLiteral("standard"));
            const QString audCustomName = layoutVm.layoutName();
            const QString audCustomFile = QDir(Library::layoutsDir()).filePath(audCustomName + QStringLiteral(".fohl"));

            const QString opCardReq = QStringLiteral("__TestOperatorCardHD_%1").arg(QDateTime::currentMSecsSinceEpoch());
            layoutVm.createNewLayout(opCardReq, 1920, 1080, QStringLiteral("standard"));
            QCOMPARE(layoutVm.canvasWidth(), 1920);
            QCOMPARE(layoutVm.canvasHeight(), 1080);
            const QString opCardName = layoutVm.layoutName();
            const QString opCardFile = QDir(Library::layoutsDir()).filePath(opCardName + QStringLiteral(".fohl"));

            const auto layoutCleanup = qScopeGuard([&]() {
                QFile::remove(audCustomFile);
                QFile::remove(opCardFile);
                Library::invalidateLayoutCache(audCustomName);
                Library::invalidateLayoutCache(opCardName);
            });

            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());
            const QString deckBaseName = QStringLiteral("__TestSlideCardDeck_%1.fohd").arg(QDateTime::currentMSecsSinceEpoch());
            const QString deckFullPath = QDir(Library::slidedecksDir()).filePath(deckBaseName);
            const QString showFullPath = tempDir.filePath(QStringLiteral("OperatorCardsService.fohs"));
            const auto fileCleanup = qScopeGuard([&]() {
                QFile::remove(deckFullPath);
                QFile::remove(showFullPath);
            });

            {
                SlideDeck masterDeck(QStringLiteral("I Will Find A Way"));
                masterDeck.setSourceFile(deckBaseName);
                SlideData s1; s1.lines = {QStringLiteral("AT THE END OF THIS RUN DOWN"), QStringLiteral("TENEMENT HALL")};
                masterDeck.addComponent(QStringLiteral("Verse 1"), {s1});
                masterDeck.setComponentOrder({QStringLiteral("Verse 1")});
                masterDeck.appendArrangement(QStringLiteral("Default"))->setSequence({QStringLiteral("Verse 1")});
                masterDeck.appendArrangement(QStringLiteral("Reprise"))->setSequence({QStringLiteral("Verse 1")});
                masterDeck.setDefaultArrangement(QStringLiteral("Default"));
                masterDeck.setActiveArrangement(QStringLiteral("Default"));
                ShowSerializer::saveDeckToFile(&masterDeck);
            }

            ShowViewModel showVm(nullptr);
            showVm.notifyAvailableLayoutsChanged();
            QVERIFY(showVm.availableSlideCardLayouts().contains(opCardName));
            QVERIFY(!showVm.availableSlideCardLayouts().contains(QStringLiteral("Disabled")));
            QVERIFY(!showVm.availableSlideCardLayouts().contains(QStringLiteral("Background Only")));

            SlideDeckViewModel deckVm;
            QObject::connect(&showVm, &ShowViewModel::activeDeckChanged, &deckVm, [&](SlideDeck* d) {
                deckVm.setDisplayLayouts(showVm.activeDeckDisplayLayouts(), false);
                deckVm.setSlideCardLayout(showVm.activeSlideCardLayout(), false);
                deckVm.setDeck(d);
            });
            QObject::connect(&showVm, &ShowViewModel::activeScreenLayoutMappingsChanged, &deckVm, [&]() {
                const bool emitUpd = !deckVm.isDeckSwitching();
                deckVm.setDisplayLayouts(showVm.activeDeckDisplayLayouts(), emitUpd);
                deckVm.setSlideCardLayout(showVm.activeSlideCardLayout(), emitUpd);
            });

            {
                auto* origShow = new Show(QStringLiteral("Christmas Service"), &showVm);
                origShow->setSourceFile(showFullPath);
                ShowSerializer::loadFohdFile(deckFullPath, origShow, QStringLiteral("Default"));
                ShowSerializer::loadFohdFile(deckFullPath, origShow, QStringLiteral("Reprise"));
                QCOMPARE(origShow->deckCount(), 2);

                // Both slots use audCustomName on Audience, but ONLY slot 0 sets opCardName for Slide Cards
                origShow->setDeckLayoutForScreen(0, QStringLiteral("Audience"), audCustomName);
                origShow->setDeckSlideCardLayout(0, opCardName);
                origShow->setDeckLayoutForScreen(1, QStringLiteral("Audience"), audCustomName);
                ShowSerializer::saveShowToFile(origShow);
                delete origShow;
            }

            showVm.loadShow(showFullPath);
            Show* loadedShow = showVm.activeShow();
            QVERIFY(loadedShow != nullptr);
            QCOMPARE(loadedShow->deckCount(), 2);
            QCOMPARE(loadedShow->deckSlideCardLayout(0), opCardName);
            QCOMPARE(loadedShow->deckSlideCardLayout(1), QString());

            // Slot 0: Slide cards use opCardName while live Audience output still gets audCustomName
            showVm.setActiveIndex(0);
            QCOMPARE(showVm.activeSlideCardLayout(), opCardName);
            QCOMPARE(deckVm.getCardLayout(0), opCardName);
            QCOMPARE(deckVm.data(deckVm.index(0, 0), SlideDeckViewModel::CardLayoutRole).toString(), opCardName);
            QCOMPARE(deckVm.toSlideDataList().first().layouts.value(QStringLiteral("Audience")), audCustomName);

            // Slot 1: Unset slide card layout -> follows Audience layout (audCustomName)
            showVm.setActiveIndex(1);
            QCOMPARE(showVm.activeSlideCardLayout(), QString());
            QCOMPARE(deckVm.getCardLayout(0), audCustomName);
            QCOMPARE(deckVm.data(deckVm.index(0, 0), SlideDeckViewModel::CardLayoutRole).toString(), audCustomName);

            // Reloading deck & reordering decks preserve slide_card_layout per slot
            showVm.reloadDeck(deckBaseName);
            QCOMPARE(loadedShow->deckSlideCardLayout(0), opCardName);
            QCOMPARE(loadedShow->deckSlideCardLayout(1), QString());

            loadedShow->moveDeck(0, 1);
            QCOMPARE(loadedShow->deckSlideCardLayout(0), QString());
            QCOMPARE(loadedShow->deckSlideCardLayout(1), opCardName);

            // Resetting slide card layout on active slot 1 immediately reverts cards to Audience layout and removes JSON key
            showVm.setActiveIndex(1);
            QCOMPARE(deckVm.getCardLayout(0), opCardName);
            showVm.setActiveDeckSlideCardLayout(QString());
            QCOMPARE(showVm.activeSlideCardLayout(), QString());
            QCOMPARE(deckVm.getCardLayout(0), audCustomName);

            {
                QFile sf(showFullPath);
                QVERIFY(sf.open(QIODevice::ReadOnly | QIODevice::Text));
                QVERIFY(!sf.readAll().contains("\"slide_card_layout\""));
            }

            // Re-assign and verify graceful fallback if the .fohl file is later removed from disk
            showVm.setActiveDeckSlideCardLayout(opCardName);
            QCOMPARE(deckVm.getCardLayout(0), opCardName);
            QFile::remove(opCardFile);
            Library::invalidateLayoutCache(opCardName);
            QCOMPARE(deckVm.getCardLayout(0), audCustomName);
        }

        // ── 5. No show loaded (or empty show with 0 decks): displays come up pure black with NO associated layout ──
        {
            // Give Default.fohl a non-black background color, background image, and timer to prove NONE of it leaks when no show is loaded
            const QString defaultLayoutPath = QDir(Library::layoutsDir()).filePath(QStringLiteral("Default.fohl"));
            const SlideLayout savedDefault = ShowSerializer::loadLayoutFile(defaultLayoutPath);
            {
                SlideLayout noisyDefault = savedDefault;
                noisyDefault.name = QStringLiteral("Default");
                noisyDefault.backgroundColor = QColor(QStringLiteral("#cc1122"));
                noisyDefault.backgroundImage = QStringLiteral("pinecones.jpg");
                SlideLayoutTimer tmr;
                tmr.timerId = QStringLiteral("t1");
                tmr.bounds = QRect(10, 10, 300, 100);
                noisyDefault.timers.append(tmr);
                QVERIFY(ShowSerializer::saveLayoutToFile(noisyDefault, defaultLayoutPath));
                Library::invalidateLayoutCache(QStringLiteral("Default"));
            }
            const auto restoreDefault = qScopeGuard([&]() {
                ShowSerializer::saveLayoutToFile(savedDefault, defaultLayoutPath);
                Library::invalidateLayoutCache(QStringLiteral("Default"));
            });

            ShowViewModel showVm(nullptr);
            SlideDeckViewModel deckVm;
            QObject::connect(&showVm, &ShowViewModel::activeDeckChanged, &deckVm, [&](SlideDeck* d) {
                deckVm.setDisplayLayouts(showVm.activeDeckDisplayLayouts(), false);
                deckVm.setSlideCardLayout(showVm.activeSlideCardLayout(), false);
                deckVm.setDeck(d);
            });
            QObject::connect(&showVm, &ShowViewModel::activeScreenLayoutMappingsChanged, &deckVm, [&]() {
                const bool emitUpd = !deckVm.isDeckSwitching();
                deckVm.setDisplayLayouts(showVm.activeDeckDisplayLayouts(), emitUpd);
                deckVm.setSlideCardLayout(showVm.activeSlideCardLayout(), emitUpd);
            });
            QObject::connect(&deckVm, &SlideDeckViewModel::slidesRebuilt, [&]() {});

            ScreenModel screenModel;
            ScreenConfig audCfg;
            audCfg.name = QStringLiteral("Audience");
            audCfg.hardwareDisplayIndex = ScreenConfig::WebDisplay;
            ScreenConfig stgCfg;
            stgCfg.name = QStringLiteral("Stage");
            stgCfg.hardwareDisplayIndex = ScreenConfig::WebDisplay;
            screenModel.setScreens({audCfg, stgCfg});

            WebStageServer webServer;
            webServer.setEnabledScreenNames({QStringLiteral("Audience"), QStringLiteral("Stage")});
            QVERIFY(webServer.start(0));
            const quint16 webPort = static_cast<quint16>(webServer.port());

            DisplayOptions opts;
            opts.audienceDelayMs = 0;
            DisplayEngine engine(opts);
            engine.setScreenModel(&screenModel);
            engine.setWebStageServer(&webServer);
            engine.setShowViewModel(&showVm);
            QObject::connect(&deckVm, &SlideDeckViewModel::slidesRebuilt, &engine, [&]() {
                engine.setSlidesContent(deckVm.toSlideDataList());
            });
            QObject::connect(&deckVm, &SlideDeckViewModel::slidesUpdated, &engine, [&]() {
                engine.updateSlidesContent(deckVm.toSlideDataList());
            });

            // 5a. Before any show is loaded: NO layout associations exist anywhere
            QCOMPARE(showVm.hasShow(), false);
            QVERIFY(showVm.activeDeckDisplayLayouts().isEmpty());
            QCOMPARE(showVm.activeAudienceLayout(), QString());
            QCOMPARE(engine.currentLayoutName(), QString());
            QCOMPARE(engine.currentStageLayoutName(), QString());
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Audience"))[QStringLiteral("layoutName")].toString(), QString());
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Stage"))[QStringLiteral("layoutName")].toString(), QString());

            // Start presentation with NO show loaded -> displays come up, sending black disabled layout with 0 widgets & no background image
            engine.start();
            QVERIFY(engine.isRunning());
            QCOMPARE(engine.activeWebScreenCount(), 2);

            QTcpSocket audViewer;
            audViewer.connectToHost(QHostAddress::LocalHost, webPort);
            QVERIFY(audViewer.waitForConnected(2000));
            audViewer.write("GET /ws?screen=Audience HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
            audViewer.flush();

            QByteArray rx;
            QElapsedTimer wt;
            wt.start();
            while (wt.elapsed() < 500 && !rx.contains("\"type\":\"layout\"")) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                if (audViewer.bytesAvailable() > 0) rx.append(audViewer.readAll());
                QTest::qWait(5);
            }
            QVERIFY(rx.contains("\"type\":\"layout\""));
            QVERIFY(rx.contains("\"disabled\":true"));
            QVERIFY(rx.contains("\"backgroundColor\":\"rgba(0, 0, 0, 1)\""));
            QVERIFY(rx.contains("\"backgroundImage\":\"\""));
            QVERIFY(!rx.contains("pinecones.jpg"));
            QVERIFY(rx.contains("\"widgets\":[]"));

            // 5b. Loading/creating an empty show with 0 decks STILL has no layout associated
            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());
            const QString emptyShowPath = tempDir.filePath(QStringLiteral("EmptyService.fohs"));
            {
                Show emptyShow(QStringLiteral("Empty Service"));
                emptyShow.setSourceFile(emptyShowPath);
                ShowSerializer::saveShowToFile(&emptyShow);
            }
            showVm.loadShow(emptyShowPath);
            QCOMPARE(showVm.hasShow(), true);
            QVERIFY(showVm.activeDeck() == nullptr);
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Audience"))[QStringLiteral("layoutName")].toString(), QString());
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Stage"))[QStringLiteral("layoutName")].toString(), QString());

            // 5c. Adding a deck associates layouts; unloading the show immediately returns all displays to black with no layout
            showVm.addBlankDeck(QStringLiteral("TestAnnouncements"));
            QVERIFY(showVm.activeDeck() != nullptr);
            const QString createdDeckFile = QDir(Library::slidedecksDir()).filePath(showVm.activeDeck()->sourceFile());
            const auto deckCleanup = qScopeGuard([&]() { QFile::remove(createdDeckFile); });
            QVERIFY(!engine.screenEffectivePreviewState(QStringLiteral("Audience"))[QStringLiteral("layoutName")].toString().isEmpty());
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Stage"))[QStringLiteral("layoutName")].toString(), QStringLiteral("StageDefault"));

            audViewer.readAll();
            showVm.unloadShow(QStringLiteral("Empty Service"));
            QCOMPARE(showVm.hasShow(), false);
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Audience"))[QStringLiteral("layoutName")].toString(), QString());
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Stage"))[QStringLiteral("layoutName")].toString(), QString());

            rx.clear();
            wt.restart();
            while (wt.elapsed() < 500 && !rx.contains("\"disabled\":true")) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                if (audViewer.bytesAvailable() > 0) rx.append(audViewer.readAll());
                QTest::qWait(5);
            }
            QVERIFY(rx.contains("\"disabled\":true"));
            QVERIFY(rx.contains("\"widgets\":[]"));

            audViewer.disconnectFromHost();
            engine.stop();
            webServer.stop();
        }

        // ── 6. "Background Only" is a real, visible, operator-editable .fohl layout file (no hidden override) ──
        {
            const QString bgOnlyPath = QDir(Library::layoutsDir()).filePath(QStringLiteral("Background Only.fohl"));
            QVERIFY2(QFile::exists(bgOnlyPath), "Background Only.fohl must exist on disk as a real layout file");
            const SlideLayout origBgOnly = ShowSerializer::loadLayoutFile(bgOnlyPath);
            const auto restoreBgOnly = qScopeGuard([&]() {
                ShowSerializer::saveLayoutToFile(origBgOnly, bgOnlyPath);
                Library::invalidateLayoutCache(QStringLiteral("Background Only"));
            });

            LayoutEditorViewModel layoutVm;
            int bgOnlyIdx = -1;
            for (int i = 0; i < layoutVm.rowCount(); ++i) {
                if (layoutVm.data(layoutVm.index(i, 0), LayoutEditorViewModel::NameRole).toString() ==
                    QStringLiteral("Background Only")) {
                    bgOnlyIdx = i;
                    break;
                }
            }
            QVERIFY2(bgOnlyIdx >= 0, "Background Only must be listed in LayoutEditorViewModel");

            // Select and manipulate Background Only like any other layout (resize canvas & add Main Text)
            layoutVm.setActiveLayoutIndex(bgOnlyIdx);
            QCOMPARE(layoutVm.layoutName(), QStringLiteral("Background Only"));
            QCOMPARE(layoutVm.hasMainText(), false);

            layoutVm.setCanvasSize(1920, 640);
            layoutVm.saveActiveLayout();
            QVariantMap propsAfterResize = Library::getLayoutProperties(QStringLiteral("Background Only"));
            QCOMPARE(propsAfterResize.value(QStringLiteral("width")).toInt(), 1920);
            QCOMPARE(propsAfterResize.value(QStringLiteral("height")).toInt(), 640);

            ShowViewModel showVm(nullptr);
            QVERIFY(!showVm.availableSlideCardLayouts().contains(QStringLiteral("Background Only")));

            layoutVm.setHasMainText(true);
            layoutVm.saveActiveLayout();
            showVm.notifyAvailableLayoutsChanged();
            QVERIFY2(showVm.availableSlideCardLayouts().contains(QStringLiteral("Background Only")),
                     "Adding Main Text to Background Only must make it available as a Slide Card layout");

            // Deleting Background Only removes it cleanly and ensureDirectories() does not resurrect it behind operator's back
            layoutVm.removeActiveLayout();
            QVERIFY(!QFile::exists(bgOnlyPath));
            Library::ensureDirectories();
            QVERIFY2(!QFile::exists(bgOnlyPath),
                     "ensureDirectories() must respect operator deletion once defaults were already seeded");
        }

        // ── 6. Performance & GPU Culling Guarantees: zero redundant DisplayEngine signals on deck switch / card-layout edits & 100% blank scene-graph culling ──
        {
            QQmlEngine qmlEngine;
            qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider);
            AppContext appCtx(&qmlEngine);

            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());
            const QString s1Name = QStringLiteral("__TestPerfSong1_%1.fohd").arg(QDateTime::currentMSecsSinceEpoch());
            const QString s2Name = QStringLiteral("__TestPerfSong2_%1.fohd").arg(QDateTime::currentMSecsSinceEpoch());
            const auto perfCleanup = qScopeGuard([&]() {
                QFile::remove(QDir(Library::slidedecksDir()).filePath(s1Name));
                QFile::remove(QDir(Library::slidedecksDir()).filePath(s2Name));
            });
            Show* perfShow = new Show(QStringLiteral("Perf Audit Service"), appCtx.showModel());
            perfShow->setSourceFile(tempDir.filePath(QStringLiteral("PerfAudit.fohs")));
            SlideDeck* d1 = perfShow->appendDeck(QStringLiteral("Perf Song 1"));
            d1->setSourceFile(s1Name);
            d1->addComponent(QStringLiteral("Verse 1"), {QStringList{QStringLiteral("S1 L1")}, QStringList{QStringLiteral("S1 L2")}});
            d1->appendArrangement(QStringLiteral("Default"))->setSequence({QStringLiteral("Verse 1")});
            d1->setActiveArrangement(QStringLiteral("Default"));

            SlideDeck* d2 = perfShow->appendDeck(QStringLiteral("Perf Song 2"));
            d2->setSourceFile(s2Name);
            d2->addComponent(QStringLiteral("Chorus"), {QStringList{QStringLiteral("S2 L1")}, QStringList{QStringLiteral("S2 L2")}});
            d2->appendArrangement(QStringLiteral("Default"))->setSequence({QStringLiteral("Chorus")});
            d2->setActiveArrangement(QStringLiteral("Default"));
            ShowSerializer::saveShowToFile(perfShow);
            delete perfShow;

            appCtx.showModel()->loadShow(tempDir.filePath(QStringLiteral("PerfAudit.fohs")));
            appCtx.showModel()->setActiveIndex(0);

            // 6a. Switching decks emits DisplayEngine::currentSlideChanged EXACTLY ONCE (no 3x signal storm)
            QSignalSpy engineSlideSpy(appCtx.displayEngine(), &DisplayEngine::currentSlideChanged);
            QSignalSpy slidesUpdatedSpy(appCtx.slideDeckModel(), &SlideDeckViewModel::slidesUpdated);
            appCtx.showModel()->setActiveIndex(1);
            QCOMPARE(engineSlideSpy.count(), 1);
            QCOMPARE(slidesUpdatedSpy.count(), 0); // setDisplayLayouts during deck switch does NOT emit redundant slidesUpdated

            // 6b. Changing operator Slide Card layout emits ZERO DisplayEngine signals and ZERO slidesUpdated
            engineSlideSpy.clear();
            slidesUpdatedSpy.clear();
            QSignalSpy cardRoleSpy(appCtx.slideDeckModel(), &QAbstractItemModel::dataChanged);
            appCtx.showModel()->setActiveDeckSlideCardLayout(QStringLiteral("StageDefault"));
            QCOMPARE(engineSlideSpy.count(), 0);
            QCOMPARE(slidesUpdatedSpy.count(), 0);
            QCOMPARE(cardRoleSpy.count(), 1);
            QCOMPARE(cardRoleSpy.at(0).at(2).value<QList<int>>(), QList<int>({SlideDeckViewModel::CardLayoutRole}));

            // 6c. LiveOutputWindow.qml culls all 3 stage layers (Background, Foreground, Timers -> 0 GPU overdraw) when blank/no-show or Disabled
            qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
            qmlRegisterType(QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"),
                            "fohmedia", 0, 5, "SlidePreview");
            qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
            qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

            QQmlComponent comp(&qmlEngine, QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LiveOutputWindow.qml"));
            QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
            std::unique_ptr<QQuickItem> liveRoot(qobject_cast<QQuickItem*>(comp.create(qmlEngine.rootContext())));
            QVERIFY(liveRoot != nullptr);
            liveRoot->setWidth(1920);
            liveRoot->setHeight(1080);

            QQuickItem* bgLayer = liveRoot->findChild<QQuickItem*>(QStringLiteral("backgroundLayer"));
            QQuickItem* bgSlotA = liveRoot->findChild<QQuickItem*>(QStringLiteral("bgSlotA"));
            QQuickItem* bgSlotB = liveRoot->findChild<QQuickItem*>(QStringLiteral("bgSlotB"));
            QQuickItem* stationaryTmr = liveRoot->findChild<QQuickItem*>(QStringLiteral("stationaryTimers"));
            QQuickItem* layerA = liveRoot->findChild<QQuickItem*>(QStringLiteral("slideLayerA"));
            QQuickItem* layerB = liveRoot->findChild<QQuickItem*>(QStringLiteral("slideLayerB"));
            QVERIFY(bgLayer && bgSlotA && bgSlotB && stationaryTmr && layerA && layerB);

            // Initial no-show state (layoutName == ""): root is solid #000000 and all 3 stage layers are culled!
            QMetaObject::invokeMethod(liveRoot.get(), "checkTransition", Qt::DirectConnection);
            QCOMPARE(liveRoot->property("color").value<QColor>(), QColor(QStringLiteral("#000000")));
            QVERIFY(!bgLayer->isVisible());
            QVERIFY(!stationaryTmr->isVisible());
            QVERIFY(!layerA->isVisible());
            QVERIFY(!layerB->isVisible());

            // Transition to active layout ("Default", 0 timers) -> bgLayer (bgSlotA only!) + layerA active, bgSlotB & stationaryTimers culled!
            liveRoot->setProperty("layoutName", QStringLiteral("Default"));
            liveRoot->setProperty("slideText", QStringLiteral("Hello GPU"));
            liveRoot->setProperty("currentSlideIndex", 0);
            QMetaObject::invokeMethod(liveRoot.get(), "checkTransition", Qt::DirectConnection);
            QVERIFY(bgLayer->isVisible());
            QVERIFY(bgSlotA->isVisible());
            QVERIFY(!bgSlotB->isVisible());
            QVERIFY(layerA->isVisible());
            QVERIFY(!layerB->isVisible());
            QVERIFY(!stationaryTmr->isVisible());

            // Unload show (layoutName -> "") -> immediately culls all 3 layers again and resets inactive layout bindings
            liveRoot->setProperty("layoutName", QString());
            liveRoot->setProperty("slideText", QString());
            QMetaObject::invokeMethod(liveRoot.get(), "checkTransition", Qt::DirectConnection);
            QVERIFY(!bgLayer->isVisible());
            QVERIFY(!stationaryTmr->isVisible());
            QVERIFY(!layerA->isVisible());
            QVERIFY(!layerB->isVisible());
            QCOMPARE(layerA->property("layoutName").toString(), QString());
            QCOMPARE(layerB->property("layoutName").toString(), QString());
        }
    }

    void testChromecast4kImageQualitySettingsPassthroughAndReceiverScaling() {
        // 1. Simplified SettingsManager Cast Media Resolution defaults, clamping, signals, and persistence
        {
            SettingsManager baseline;
            QCOMPARE(baseline.chromecastMaxImageDim(), 3840);

            baseline.loadSettings();
            const int prevDim = baseline.chromecastMaxImageDim();
            const auto restoreGuard = qScopeGuard([&]() {
                SettingsManager restore;
                restore.loadSettings();
                restore.setChromecastMaxImageDim(prevDim);
                restore.flushPendingSave();
            });

            SettingsManager sm;
            sm.loadSettings();
            QSignalSpy dimSpy(&sm, &SettingsManager::chromecastMaxImageDimChanged);

            sm.setChromecastMaxImageDim(300);  // Clamps to 640
            QCOMPARE(sm.chromecastMaxImageDim(), 640);
            sm.setChromecastMaxImageDim(9999); // Clamps to 3840
            QCOMPARE(sm.chromecastMaxImageDim(), 3840);
            sm.setChromecastMaxImageDim(2560);
            QCOMPARE(sm.chromecastMaxImageDim(), 2560);
            QVERIFY(dimSpy.count() >= 2);
            sm.flushPendingSave();

            SettingsManager reloaded;
            reloaded.loadSettings();
            QCOMPARE(reloaded.chromecastMaxImageDim(), 2560);
        }

        auto reassembleChunks = [](const QList<QByteArray>& chunks, QString* outMime = nullptr) -> QByteArray {
            QByteArray b64;
            for (int i = 0; i < chunks.size(); ++i) {
                const QJsonObject obj = QJsonDocument::fromJson(chunks.at(i)).object();
                if (i == 0 && outMime) {
                    *outMime = obj.value(QStringLiteral("mimeType")).toString();
                }
                b64.append(obj.value(QStringLiteral("data")).toString().toLatin1());
            }
            return QByteArray::fromBase64(b64);
        };

        auto decodeFirstMp4FrameSize = [](const QString& mp4Path) -> QSize {
            QEventLoop loop;
            QMediaPlayer player;
            QVideoSink sink;
            player.setAudioOutput(nullptr);
            player.setVideoSink(&sink);
            QSize frameSize;
            QObject::connect(&sink, &QVideoSink::videoFrameChanged, &loop, [&](const QVideoFrame& frame) {
                if (frame.isValid() && frame.size().isValid()) {
                    frameSize = frame.size();
                    loop.quit();
                }
            });
            QObject::connect(&player, &QMediaPlayer::errorOccurred, &loop,
                             [&](QMediaPlayer::Error, const QString&) { loop.quit(); });
            QTimer timeout;
            timeout.setSingleShot(true);
            QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
            timeout.start(5000);
            player.setSource(QUrl::fromLocalFile(mp4Path));
            player.play();
            if (!frameSize.isValid()) {
                loop.exec();
            }
            player.stop();
            return frameSize;
        };

        // 2. Option B: 4K Still Image -> 4K H.264 MP4 (<video> plane), disk cache hit, 720p downscale, & Video Slide transcoding
        {
            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());

            QImage img4k(3840, 2160, QImage::Format_RGB32);
            img4k.fill(QColor(165, 24, 36)); // Deep Christmas crimson
            const QString jpg4kPath = tempDir.filePath(QStringLiteral("christmas_4k.jpg"));
            QVERIFY(img4k.save(jpg4kPath, "JPEG", 94));

            // 2a. 4K (3840) opaque image encodes to native 3840x2160 H.264 MP4
            QString mime4k;
            const QList<QByteArray> chunks4k = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("christmas_4k.jpg"), jpg4kPath, 3840);
            QVERIFY(!chunks4k.isEmpty());
            const QByteArray mp4Bytes4k = reassembleChunks(chunks4k, &mime4k);
            QCOMPARE(mime4k, QStringLiteral("video/mp4"));
            QCOMPARE(mp4Bytes4k.mid(4, 4), QByteArrayLiteral("ftyp"));

            const QString verify4kMp4Path = tempDir.filePath(QStringLiteral("verify_4k.mp4"));
            {
                QFile out(verify4kMp4Path);
                QVERIFY(out.open(QIODevice::WriteOnly));
                out.write(mp4Bytes4k);
            }
            QCOMPARE(decodeFirstMp4FrameSize(verify4kMp4Path), QSize(3840, 2160));

            auto extractAvcLevelIdc = [](const QByteArray& mp4Data) -> int {
                const qsizetype idx = mp4Data.indexOf(QByteArrayLiteral("avcC"));
                if (idx < 4 || idx + 8 > mp4Data.size()) return -1;
                // Box header: [4-byte size][4-byte 'avcC'][1-byte version=1][profile][compat][level_idc]
                return static_cast<unsigned char>(mp4Data.at(idx + 7));
            };
            const int level4k = extractAvcLevelIdc(mp4Bytes4k);
            QVERIFY2(level4k > 0 && level4k <= 52,
                     qPrintable(QStringLiteral("Expected H.264 level <= 5.2, got %1").arg(level4k)));

            // 2a-3x2. Regression test for 5632x3755 (3:2 DSLR stock photo, e.g. Christmas.fohl background):
            //         Previously scaled into 3840x3840 -> 3840x2560 (H.264 Level 6.0!), rejected by 4K Google TV MediaCodec.
            //         Both background (cover16x9=true) and foreground (cover16x9=false) encode onto a uniform 3840x2160
            //         H.264 Level <= 5.1 canvas (preventing mid-stream MediaCodec resolution changes), while foreground
            //         embeds exact 3238x2160 active content bounds in the trailing `FOHRECT1` ISO-BMFF `free` box.
            auto extractFohContentRect = [](const QByteArray& mp4Data, QSize* outFrameSize = nullptr) -> QRect {
                const qsizetype magicIdx = mp4Data.lastIndexOf(QByteArrayLiteral("FOHRECT1"));
                if (magicIdx < 8 || magicIdx + 24 > mp4Data.size()) return {};
                if (mp4Data.mid(magicIdx - 4, 4) != QByteArrayLiteral("free")) return {};
                auto rd16 = [&](qsizetype off) -> int {
                    return (static_cast<int>(static_cast<unsigned char>(mp4Data.at(off))) << 8) |
                           static_cast<int>(static_cast<unsigned char>(mp4Data.at(off + 1)));
                };
                const int fw = rd16(magicIdx + 8);
                const int fh = rd16(magicIdx + 10);
                const int cx = rd16(magicIdx + 12);
                const int cy = rd16(magicIdx + 14);
                const int cw = rd16(magicIdx + 16);
                const int ch = rd16(magicIdx + 18);
                if (outFrameSize) *outFrameSize = QSize(fw, fh);
                return QRect(cx, cy, cw, ch);
            };
            auto extractFmp4InitBytes = [](const QByteArray& mp4Data) -> QByteArray {
                qsizetype pos = 0;
                while (pos + 8 <= mp4Data.size()) {
                    const quint32 sz =
                        (static_cast<quint32>(static_cast<unsigned char>(mp4Data.at(pos))) << 24) |
                        (static_cast<quint32>(static_cast<unsigned char>(mp4Data.at(pos + 1))) << 16) |
                        (static_cast<quint32>(static_cast<unsigned char>(mp4Data.at(pos + 2))) << 8) |
                        static_cast<quint32>(static_cast<unsigned char>(mp4Data.at(pos + 3)));
                    if (sz < 8 || pos + static_cast<qsizetype>(sz) > mp4Data.size()) break;
                    if (mp4Data.mid(pos + 4, 4) == QByteArrayLiteral("moof")) {
                        return mp4Data.left(pos);
                    }
                    pos += static_cast<qsizetype>(sz);
                }
                return {};
            };

            QImage img3x2(5632, 3755, QImage::Format_RGB32);
            img3x2.fill(QColor(88, 52, 28)); // Dark wood table tone
            const QString jpg3x2Path = tempDir.filePath(QStringLiteral("dark_wood_christmas_5632x3755.jpg"));
            QVERIFY(img3x2.save(jpg3x2Path, "JPEG", 92));

            QString mime3x2Bg;
            const QList<QByteArray> chunks3x2Bg = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("dark_wood_christmas_5632x3755.jpg"), jpg3x2Path, 3840, /*cover16x9=*/true);
            QVERIFY(!chunks3x2Bg.isEmpty());
            const QByteArray mp4Bytes3x2Bg = reassembleChunks(chunks3x2Bg, &mime3x2Bg);
            QCOMPARE(mime3x2Bg, QStringLiteral("video/mp4"));
            const int level3x2Bg = extractAvcLevelIdc(mp4Bytes3x2Bg);
            QVERIFY2(level3x2Bg > 0 && level3x2Bg <= 51,
                     qPrintable(QStringLiteral("3:2 background MP4 must stay <= H.264 Level 5.1 (51), got %1").arg(level3x2Bg)));
            const QString verify3x2BgPath = tempDir.filePath(QStringLiteral("verify_3x2_bg.mp4"));
            {
                QFile out(verify3x2BgPath);
                QVERIFY(out.open(QIODevice::WriteOnly));
                out.write(mp4Bytes3x2Bg);
            }
            QCOMPARE(decodeFirstMp4FrameSize(verify3x2BgPath), QSize(3840, 2160));
            QCOMPARE(extractFohContentRect(mp4Bytes3x2Bg), QRect(0, 0, 3840, 2160));

            QString mime3x2Fg;
            const QList<QByteArray> chunks3x2Fg = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("dark_wood_christmas_5632x3755.jpg"), jpg3x2Path, 3840, /*cover16x9=*/false);
            QVERIFY(!chunks3x2Fg.isEmpty());
            const QByteArray mp4Bytes3x2Fg = reassembleChunks(chunks3x2Fg, &mime3x2Fg);
            QCOMPARE(mime3x2Fg, QStringLiteral("video/mp4"));
            const int level3x2Fg = extractAvcLevelIdc(mp4Bytes3x2Fg);
            QVERIFY2(level3x2Fg > 0 && level3x2Fg <= 51,
                     qPrintable(QStringLiteral("3:2 foreground MP4 must stay <= H.264 Level 5.1 (51), got %1").arg(level3x2Fg)));
            const QString verify3x2FgPath = tempDir.filePath(QStringLiteral("verify_3x2_fg.mp4"));
            {
                QFile out(verify3x2FgPath);
                QVERIFY(out.open(QIODevice::WriteOnly));
                out.write(mp4Bytes3x2Fg);
            }
            QCOMPARE(decodeFirstMp4FrameSize(verify3x2FgPath), QSize(3840, 2160));
            QSize fgMetaFrame;
            QCOMPARE(extractFohContentRect(mp4Bytes3x2Fg, &fgMetaFrame), QRect(300, 0, 3238, 2160));
            QCOMPARE(fgMetaFrame, QSize(3840, 2160));

            // 2a-mixed-deck. Regression test for mixed-resolution / mixed-aspect back-and-forth flicker
            // (e.g. Slide 1 = 3727x2383 DSLR landscape -> Slide 2 = 848x848 square portrait -> back to Slide 1):
            // Both slides MUST produce bit-for-bit identical `ftyp + moov` MSE initialization segments at 3840x2160
            // so `2 -> 1` appends pure `moof + mdat` without triggering Android MediaCodec upsize re-allocation.
            QImage imgLandscape(3727, 2383, QImage::Format_RGB32);
            imgLandscape.fill(QColor(58, 92, 44));
            const QString landscapePath = tempDir.filePath(QStringLiteral("slide1_viaduct_3727x2383.jpg"));
            QVERIFY(imgLandscape.save(landscapePath, "JPEG", 92));

            QImage imgSquare(848, 848, QImage::Format_RGB32);
            imgSquare.fill(QColor(214, 112, 48));
            const QString squarePath = tempDir.filePath(QStringLiteral("slide2_profile_848x848.jpg"));
            QVERIFY(imgSquare.save(squarePath, "JPEG", 92));

            QString mimeSlide1, mimeSlide2;
            const QByteArray mp4Slide1 = reassembleChunks(
                StageProtocol::buildMediaChunkPayloads(QStringLiteral("slide1.jpg"), landscapePath, 3840, false),
                &mimeSlide1);
            const QByteArray mp4Slide2 = reassembleChunks(
                StageProtocol::buildMediaChunkPayloads(QStringLiteral("slide2.jpg"), squarePath, 3840, false),
                &mimeSlide2);
            QCOMPARE(mimeSlide1, QStringLiteral("video/mp4"));
            QCOMPARE(mimeSlide2, QStringLiteral("video/mp4"));
            QCOMPARE(extractFohContentRect(mp4Slide1), QRect(230, 0, 3378, 2160));
            QCOMPARE(extractFohContentRect(mp4Slide2), QRect(840, 0, 2160, 2160));

            const QByteArray initSlide1 = extractFmp4InitBytes(mp4Slide1);
            const QByteArray initSlide2 = extractFmp4InitBytes(mp4Slide2);
            if (!initSlide1.isEmpty() && !initSlide2.isEmpty()) {
                QCOMPARE(initSlide1, initSlide2);
            }

            // 2a-prewarm. Verify prewarmCastMediaCacheAsync warms disk cache on background worker pool
            QImage prewarmImg(1920, 1280, QImage::Format_RGB32);
            prewarmImg.fill(QColor(42, 74, 118));
            const QString prewarmJpgPath = tempDir.filePath(QStringLiteral("prewarm_3x2.jpg"));
            QVERIFY(prewarmImg.save(prewarmJpgPath, "JPEG", 90));
            StageProtocol::prewarmCastMediaCacheAsync(prewarmJpgPath, 3840, false);
            QElapsedTimer prewarmWait;
            prewarmWait.start();
            while (prewarmWait.elapsed() < 4000) {
                QThread::msleep(50);
                QElapsedTimer fastLookup;
                fastLookup.start();
                const auto warmChunks = StageProtocol::buildMediaChunkPayloads(
                    QStringLiteral("prewarm_3x2.jpg"), prewarmJpgPath, 3840, false);
                if (!warmChunks.isEmpty() && fastLookup.elapsed() < 40) {
                    break; // Hit pre-warmed disk cache in <40 ms without synchronous encoding
                }
            }
            QElapsedTimer verifyHitTimer;
            verifyHitTimer.start();
            const auto prewarmedChunks = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("prewarm_3x2.jpg"), prewarmJpgPath, 3840, false);
            QVERIFY(!prewarmedChunks.isEmpty());
            QVERIFY2(verifyHitTimer.elapsed() < 80,
                     qPrintable(QStringLiteral("Expected fast disk-cache hit after prewarm, took %1 ms").arg(verifyHitTimer.elapsed())));

            // Repeat lookup hits persistent disk cache identically without re-encoding
            QString mimeCached;
            const QList<QByteArray> cachedChunks4k = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("christmas_4k.jpg"), jpg4kPath, 3840);
            QCOMPARE(reassembleChunks(cachedChunks4k, &mimeCached), mp4Bytes4k);
            QCOMPARE(mimeCached, QStringLiteral("video/mp4"));

            // 2a-worker. Verify QThreadPool background worker thread encoding (matches ChromecastDisplayOutput::ensureMediaEnqueued)
            const QString workerPngPath = tempDir.filePath(QStringLiteral("worker_christmas_bg.png"));
            QImage workerImg(1920, 1080, QImage::Format_RGB32);
            workerImg.fill(QColor(18, 92, 48)); // Pine green
            QVERIFY(workerImg.save(workerPngPath, "PNG"));

            QList<QByteArray> workerChunks;
            bool workerDone = false;
            QThreadPool::globalInstance()->start([&]() {
                workerChunks = StageProtocol::buildMediaChunkPayloads(
                    QStringLiteral("worker_christmas_bg.png"), workerPngPath, 3840);
                workerDone = true;
            });
            QTRY_VERIFY_WITH_TIMEOUT(workerDone, 8000);
            QVERIFY(!workerChunks.isEmpty());
            QString workerMime;
            const QByteArray workerMp4 = reassembleChunks(workerChunks, &workerMime);
            QCOMPARE(workerMime, QStringLiteral("video/mp4"));
            QCOMPARE(workerMp4.mid(4, 4), QByteArrayLiteral("ftyp"));

            // 2b. 720p (1280) resolution setting downscales 4K image to 1280x720 H.264 MP4
            QString mime720;
            const QList<QByteArray> chunks720 = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("christmas_4k.jpg"), jpg4kPath, 1280);
            QVERIFY(!chunks720.isEmpty());
            const QByteArray mp4Bytes720 = reassembleChunks(chunks720, &mime720);
            QCOMPARE(mime720, QStringLiteral("video/mp4"));
            const QString verify720Mp4Path = tempDir.filePath(QStringLiteral("verify_720.mp4"));
            {
                QFile out(verify720Mp4Path);
                QVERIFY(out.open(QIODevice::WriteOnly));
                out.write(mp4Bytes720);
            }
            QCOMPARE(decodeFirstMp4FrameSize(verify720Mp4Path), QSize(1280, 720));

            // 2c. Video asset passthrough at 4K (0ms byte-for-byte) AND transcoding/downscaling at 1280
            QVERIFY(StageProtocol::isVideoFilePath(verify4kMp4Path));
            QString mimeVidDirect;
            const QList<QByteArray> vidDirectChunks = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("verify_4k.mp4"), verify4kMp4Path, 3840);
            QCOMPARE(reassembleChunks(vidDirectChunks, &mimeVidDirect), mp4Bytes4k);
            QCOMPARE(mimeVidDirect, QStringLiteral("video/mp4"));

            QString mimeVidScaled;
            const QList<QByteArray> vidScaledChunks = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("verify_4k.mp4"), verify4kMp4Path, 1280);
            QVERIFY(!vidScaledChunks.isEmpty());
            const QByteArray vidScaledBytes = reassembleChunks(vidScaledChunks, &mimeVidScaled);
            QCOMPARE(mimeVidScaled, QStringLiteral("video/mp4"));
            const QString verifyTranscodedVidPath = tempDir.filePath(QStringLiteral("verify_transcoded_720.mp4"));
            {
                QFile out(verifyTranscodedVidPath);
                QVERIFY(out.open(QIODevice::WriteOnly));
                out.write(vidScaledBytes);
            }
            QCOMPARE(decodeFirstMp4FrameSize(verifyTranscodedVidPath), QSize(1280, 720));

            // 2c-letterbox. Non-16:9 1920x640 letterbox MP4 (+ AAC audio + BT.601 smpte170m, matching O Holy Night output.mp4)
            // MUST normalize at 4K Cast setting onto an exact 1920x1080 (16:9) silent BT.709 canvas with FOHRECT1 (0, 220, 1920, 640)!
            if (!QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
                const QString letterboxSrcPath = tempDir.filePath(QStringLiteral("letterbox_1920x640.mp4"));
                QProcess genLb;
                genLb.start(QStandardPaths::findExecutable(QStringLiteral("ffmpeg")), {
                    QStringLiteral("-nostdin"),
                    QStringLiteral("-v"), QStringLiteral("error"),
                    QStringLiteral("-y"),
                    QStringLiteral("-f"), QStringLiteral("lavfi"),
                    QStringLiteral("-i"), QStringLiteral("color=c=0x2255aa:s=1920x640:d=0.4:r=24"),
                    QStringLiteral("-f"), QStringLiteral("lavfi"),
                    QStringLiteral("-i"), QStringLiteral("anullsrc=r=48000:cl=stereo"),
                    QStringLiteral("-shortest"),
                    QStringLiteral("-c:v"), QStringLiteral("libx264"),
                    QStringLiteral("-preset"), QStringLiteral("ultrafast"),
                    QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                    QStringLiteral("-colorspace"), QStringLiteral("smpte170m"),
                    QStringLiteral("-c:a"), QStringLiteral("aac"),
                    letterboxSrcPath
                });
                if (genLb.waitForFinished(15000) && genLb.exitCode() == 0 && QFileInfo(letterboxSrcPath).size() > 256) {
                    QString lbMime;
                    const QList<QByteArray> lbChunks = StageProtocol::buildMediaChunkPayloads(
                        QStringLiteral("letterbox_1920x640.mp4"), letterboxSrcPath, 3840);
                    QVERIFY(!lbChunks.isEmpty());
                    const QByteArray lbCastMp4 = reassembleChunks(lbChunks, &lbMime);
                    QCOMPARE(lbMime, QStringLiteral("video/mp4"));
                    // Audio track stripped (-an) and trailing 32-byte FOHRECT1 box records (fw=1920, fh=1080, cx=0, cy=220, cw=1920, ch=640)
                    QVERIFY(!lbCastMp4.contains("mp4a"));
                    const qsizetype rectTagPos = lbCastMp4.lastIndexOf(QByteArrayLiteral("FOHRECT1"));
                    QVERIFY2(rectTagPos >= 8 && rectTagPos + 24 <= lbCastMp4.size(), "Expected FOHRECT1 active-content box on normalized Cast video");
                    const auto* rp = reinterpret_cast<const uchar*>(lbCastMp4.constData() + rectTagPos + 8);
                    const auto rd16 = [](const uchar* p) -> int { return (static_cast<int>(p[0]) << 8) | static_cast<int>(p[1]); };
                    QCOMPARE(rd16(rp + 0), 1920);
                    QCOMPARE(rd16(rp + 2), 1080);
                    QCOMPARE(rd16(rp + 4), 0);
                    QCOMPARE(rd16(rp + 6), 220);
                    QCOMPARE(rd16(rp + 8), 1920);
                    QCOMPARE(rd16(rp + 10), 640);

                    const QString lbOutPath = tempDir.filePath(QStringLiteral("verify_lb_cast_1080p.mp4"));
                    {
                        QFile out(lbOutPath);
                        QVERIFY(out.open(QIODevice::WriteOnly));
                        out.write(lbCastMp4);
                    }
                    QCOMPARE(decodeFirstMp4FrameSize(lbOutPath), QSize(1920, 1080));
                }
            }

            // 2d. Foreground Video import on Media Slides (LyricsEditorViewModel) + Deck Background Video override
            LyricsEditorViewModel lyricsVm;
            const QString mediaDeckTitle = QStringLiteral("__TestMediaDeck_%1").arg(QDateTime::currentMSecsSinceEpoch());
            lyricsVm.newImageDeck(mediaDeckTitle);
            const QString deckSourceFile = lyricsVm.currentSourceFile();
            const auto cleanupDeck = qScopeGuard([&]() {
                if (!deckSourceFile.isEmpty()) {
                    lyricsVm.removeLibraryItem(QDir(Library::slidedecksDir()).filePath(deckSourceFile));
                }
            });
            lyricsVm.addImageSlideFromMedia(verify720Mp4Path);
            lyricsVm.addImageSlideFromMedia(jpg4kPath);
            QCOMPARE(lyricsVm.imageSlideCount(), 2);
            const QVariantList mediaSlides = lyricsVm.imageSlides();
            QCOMPARE(mediaSlides.size(), 2);
            QCOMPARE(mediaSlides.at(0).toMap().value(QStringLiteral("isVideo")).toBool(), true);
            QCOMPARE(mediaSlides.at(1).toMap().value(QStringLiteral("isVideo")).toBool(), false);

            SlideLayout baseLayout;
            baseLayout.backgroundImage = QStringLiteral("static_layout_bg.jpg");
            const auto overriddenPayload = StageProtocol::buildLayoutPayload(
                baseLayout, QStringLiteral("Default"), false, QStringLiteral("motion_loop.mp4"));
            QCOMPARE(overriddenPayload.backgroundImage, QStringLiteral("motion_loop.mp4"));
            QCOMPARE(QJsonDocument::fromJson(overriddenPayload.compactJsonUtf8).object()["canvas"].toObject()["backgroundImage"].toString(),
                     QStringLiteral("motion_loop.mp4"));

            // 2e. WebStageServer HTTP 206 Partial Content Range streaming for video files
            Library::ensureDirectories();
            const QString webVidFile = QDir(Library::mediaDir()).filePath(QStringLiteral("__range_test_vid.mp4"));
            const auto cleanupWebVid = qScopeGuard([&]() { QFile::remove(webVidFile); });
            {
                QFile f(webVidFile);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write(mp4Bytes720);
            }
            WebStageServer wsServer;
            QVERIFY(wsServer.start(0));
            QTcpSocket sock;
            sock.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(wsServer.port()));
            QVERIFY(sock.waitForConnected(2000));
            sock.write("GET /media/__range_test_vid.mp4 HTTP/1.1\r\nHost: localhost\r\nRange: bytes=4-7\r\n\r\n");
            sock.flush();
            QByteArray rangeResp;
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 2000) {
                QCoreApplication::processEvents();
                if (sock.waitForReadyRead(20)) rangeResp.append(sock.readAll());
                if (sock.state() == QAbstractSocket::UnconnectedState) {
                    rangeResp.append(sock.readAll());
                    break;
                }
            }
            QVERIFY(rangeResp.startsWith("HTTP/1.1 206 Partial Content"));
            QVERIFY(rangeResp.contains("Content-Type: video/mp4"));
            QVERIFY(rangeResp.endsWith(QByteArrayLiteral("ftyp")));
        }

        // 3. Live SettingsManager -> DisplayEngine -> ChromecastDisplayOutput propagation
        {
            SettingsManager sm;
            ChromecastManager ccMgr;
            ccMgr.setSettingsManager(&sm);

            ScreenModel screenModel;
            screenModel.addScreen(QStringLiteral("Stage 4K"));
            screenModel.updateScreen(0, QStringLiteral("Stage 4K"), ScreenConfig::ChromecastDisplay, 3840, 2160, false, true, false, false);

            DisplayOptions opts;
            opts.audienceDelayMs = 0;
            DisplayEngine engine(opts);
            engine.setScreenModel(&screenModel);
            engine.setChromecastManager(&ccMgr);
            engine.setSettingsManager(&sm);

            engine.start();
            ChromecastDisplayOutput* ccOut = engine.chromecastOutputForScreen(QStringLiteral("Stage 4K"));
            QVERIFY(ccOut != nullptr);
            QCOMPARE(ccOut->maxMediaDim(), 3840);

            sm.setChromecastMaxImageDim(1920);
            QCOMPARE(ccOut->maxMediaDim(), 1920);
            engine.stop();
        }

        // 4. Verify simplified SettingsView.qml UI & 4K <video>-plane receiver implementation
        {
            QFile svFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SettingsView.qml");
            QVERIFY(svFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString svContent = QString::fromUtf8(svFile.readAll());
            QVERIFY(svContent.contains("Cast Media Resolution"));
            QVERIFY(svContent.contains("AppContext.settingsManager.chromecastMaxImageDim"));
            QVERIFY(svContent.contains("4K UHD (3840px)"));
            QVERIFY(!svContent.contains("chromecastImageQuality"));
            QVERIFY(!svContent.contains("chromecastLosslessImages"));

            QFile rxFile(QString(QT_TESTCASE_SOURCEDIR) + "/chromecast-receiver/receiver.js");
            QVERIFY(rxFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString rxContent = QString::fromUtf8(rxFile.readAll());
            QVERIFY(rxContent.contains("--stage-scale"));
            QVERIFY(rxContent.contains("this.canvasEl.style.transform = \"none\""));
            QVERIFY(rxContent.contains("layout-bg-video"));
            QVERIFY(rxContent.contains("stage-underlay-lock"));
            QVERIFY(rxContent.contains("stage-widgets-layer"));
            QVERIFY(rxContent.contains("_ensureCanvasLayers"));
            QVERIFY(rxContent.contains("_yieldKeepAwakeVideoNow"));
            QVERIFY(rxContent.contains("_syncKeepAwakeVideoYield"));
            QVERIFY(rxContent.contains("decodeBase64ChunksToBlob"));
            QVERIFY(rxContent.contains("total > 4096"));

            QFile cssFile(QString(QT_TESTCASE_SOURCEDIR) + "/chromecast-receiver/styles.css");
            QVERIFY(cssFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString cssContent = QString::fromUtf8(cssFile.readAll());
            QVERIFY(cssContent.contains(".stage-underlay-lock"));
            QVERIFY(cssContent.contains(".stage-bg-layer"));
            QVERIFY(cssContent.contains(".stage-bg-slot"));
            QVERIFY(cssContent.contains(".stage-widgets-layer"));
            QVERIFY(cssContent.contains(".stage-timers-layer"));

            QFile htmlFile(QString(QT_TESTCASE_SOURCEDIR) + "/chromecast-receiver/index.html");
            QVERIFY(htmlFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString htmlContent = QString::fromUtf8(htmlFile.readAll());
            QVERIFY(htmlContent.contains("styles.css?v=18"));
            QVERIFY(htmlContent.contains("receiver.js?v=18"));
            QVERIFY(rxContent.contains("_bridgeLiveVideoToStillMse"));
            QVERIFY(rxContent.contains("FOHPREV1"));
            QVERIFY(rxContent.contains("stage-bg-layer"));
            QVERIFY(rxContent.contains("stage-bg-slot"));
            QVERIFY(rxContent.contains("stage-timers-layer"));
            QVERIFY(rxContent.contains("_beginPendingScenePreload"));
            QVERIFY(rxContent.contains("_commitPendingScene"));
            QVERIFY(rxContent.contains("executePrimedVideoStart"));
            QVERIFY(rxContent.contains("isCastMseMp4"));
            QVERIFY(!rxContent.contains("sb.mode = \"sequence\""));
            QVERIFY(rxContent.contains("_coldStartPreRolling"));
            QVERIFY(rxContent.contains("_syncTimerLoopState"));
            QVERIFY(rxContent.contains("clockFormattersByTz"));
            QVERIFY(rxContent.contains("_armVideoFirstFrame"));
            QVERIFY(rxContent.contains("requestVideoFrameCallback"));
            QVERIFY(rxContent.contains("videoEls: [videoA, videoB]"));
            QVERIFY(rxContent.contains("parseFmp4Segments"));
            QVERIFY(rxContent.contains("remuxStandardMp4ToFmp4"));
            QVERIFY(rxContent.contains("parseMseLoopVideoAsset"));
            QVERIFY(rxContent.contains("_pushLoopingVideoToMseChannel"));
            QVERIFY(rxContent.contains("_handleIncomingLayoutMessage"));
            QVERIFY(rxContent.contains("_commitSlideMseGeometry"));
            QVERIFY(rxContent.contains("_pushStillToMseChannel"));

            // Verify zero-UTF16 direct Base64 framing preserves exact Unicode & escaped characters in mediaId
            QTemporaryDir escDir;
            QVERIFY(escDir.isValid());
            const QString unicodeMediaId = QStringLiteral("Folder\\\"Quote/Screen Recording 11.51.35\u202FPM.mp4");
            const QString tmpMp4Path = escDir.filePath(QStringLiteral("unicode_test.mp4"));
            {
                QFile f(tmpMp4Path);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write(QByteArrayLiteral("\x00\x00\x00\x18""ftypmp42\x00\x00\x00\x00mp42isom"));
            }
            const QList<QByteArray> escChunks = StageProtocol::buildMediaChunkPayloads(unicodeMediaId, tmpMp4Path, 3840, false);
            QCOMPARE(escChunks.size(), 1);
            QJsonParseError parseErr;
            const QJsonDocument parsedDoc = QJsonDocument::fromJson(escChunks.first(), &parseErr);
            QCOMPARE(parseErr.error, QJsonParseError::NoError);
            QCOMPARE(parsedDoc.object().value(QStringLiteral("mediaId")).toString(), unicodeMediaId);
            QCOMPARE(parsedDoc.object().value(QStringLiteral("mimeType")).toString(), QStringLiteral("video/mp4"));

            // Verify Native-only prewarm gate disables background Cast pre-warming when 0 Cast screens exist
            const bool prevPrewarm = StageProtocol::isCastPrewarmEnabled();
            StageProtocol::setCastPrewarmEnabled(false);
            QCOMPARE(StageProtocol::isCastPrewarmEnabled(), false);
            StageProtocol::setCastPrewarmEnabled(prevPrewarm);
        }

        // 5. Deck switch (no video bg -> video bg) and Slide 0 (blank [Intro]) -> Slide 1 (text) transition:
        //    must emit zero intermediate empty-background layouts and zero redundant layout messages on slide advance.
        {
            Library::ensureDirectories();

            Show testShow;
            testShow.setName(QStringLiteral("Christmas Service"));

            SlideDeck* plainDeck = testShow.appendDeck(QStringLiteral("Plain Welcome"));
            {
                QMap<QString, QList<SlideData>> comps;
                SlideData s0;
                s0.lines = {QStringLiteral("Welcome")};
                comps.insert(QStringLiteral("Verse 1"), {s0});
                plainDeck->setComponents(comps);
                plainDeck->setComponentOrder({QStringLiteral("Verse 1")});
                Arrangement* arr = plainDeck->appendArrangement(QStringLiteral("Default"));
                arr->setSequence({QStringLiteral("Verse 1")});
                plainDeck->setActiveArrangement(QStringLiteral("Default"));
            }

            SlideDeck* videoDeck = testShow.appendDeck(QStringLiteral("Christmas Worship"));
            videoDeck->setGlobalBackgroundMedia(QStringLiteral("christmas_motion_loop.mp4"));
            {
                QMap<QString, QList<SlideData>> comps;
                SlideData introSlide;
                introSlide.lines = {QString()}; // Slide 0: blank [Intro] with no text
                SlideData verseSlide;
                verseSlide.lines = {QStringLiteral("Joy to the world")}; // Slide 1: has text
                comps.insert(QStringLiteral("Intro"), {introSlide});
                comps.insert(QStringLiteral("Verse 1"), {verseSlide});
                videoDeck->setComponents(comps);
                videoDeck->setComponentOrder({QStringLiteral("Intro"), QStringLiteral("Verse 1")});
                Arrangement* arr = videoDeck->appendArrangement(QStringLiteral("Default"));
                arr->setSequence({QStringLiteral("Intro"), QStringLiteral("Verse 1")});
                videoDeck->setActiveArrangement(QStringLiteral("Default"));
            }

            testShow.setDeckLayoutForScreen(0, QStringLiteral("Audience"), QStringLiteral("Default"));
            testShow.setDeckLayoutForScreen(1, QStringLiteral("Audience"), QStringLiteral("Default"));

            ShowViewModel showVm(&testShow);
            SlideDeckViewModel deckVm(showVm.activeDeck());

            ScreenModel screenModel;
            ScreenConfig audCfg;
            audCfg.name = QStringLiteral("Audience");
            audCfg.hardwareDisplayIndex = ScreenConfig::WebDisplay;
            screenModel.setScreens({audCfg});

            WebStageServer webServer;
            webServer.setEnabledScreenNames({QStringLiteral("Audience")});
            QVERIFY(webServer.start(0));
            const quint16 webPort = static_cast<quint16>(webServer.port());

            DisplayOptions opts;
            opts.audienceDelayMs = 273;
            DisplayEngine engine(opts);
            engine.setScreenModel(&screenModel);
            engine.setWebStageServer(&webServer);

            // Mirror AppContext signal wiring order
            QMetaObject::Connection bgConn;
            QObject::connect(&showVm, &ShowViewModel::activeDeckChanged, &deckVm, [&](SlideDeck* deck) {
                if (bgConn) {
                    QObject::disconnect(bgConn);
                    bgConn = QMetaObject::Connection();
                }
                if (deck) {
                    bgConn = QObject::connect(deck, &SlideDeck::globalBackgroundMediaChanged, &engine, [&]() {
                        if (showVm.activeDeck()) {
                            engine.setGlobalBackgroundMedia(showVm.activeDeck()->globalBackgroundMedia());
                        }
                    });
                }
                const bool sameDeck = (deckVm.deck() == deck);
                engine.setGlobalBackgroundMedia(deck ? deck->globalBackgroundMedia() : QString(), false);
                deckVm.setDisplayLayouts(showVm.activeDeckDisplayLayouts(), false);
                deckVm.setSlideCardLayout(showVm.activeSlideCardLayout(), false);
                deckVm.setDeck(deck);
                if (sameDeck) {
                    engine.setSlidesContent(deckVm.toSlideDataList());
                }
            });
            QObject::connect(&showVm, &ShowViewModel::activeScreenLayoutMappingsChanged, &deckVm, [&]() {
                const bool emitUpd = !deckVm.isDeckSwitching();
                deckVm.setDisplayLayouts(showVm.activeDeckDisplayLayouts(), emitUpd);
                deckVm.setSlideCardLayout(showVm.activeSlideCardLayout(), emitUpd);
            });
            QObject::connect(&deckVm, &SlideDeckViewModel::slidesRebuilt, &engine, [&]() {
                engine.setGlobalBackgroundMedia(showVm.activeDeck() ? showVm.activeDeck()->globalBackgroundMedia() : QString(), false);
                if (deckVm.isDeckSwitching()) {
                    engine.setSlidesContent(deckVm.toSlideDataList());
                } else {
                    engine.updateSlidesContent(deckVm.toSlideDataList());
                }
            });
            engine.setShowViewModel(&showVm);

            showVm.setActiveIndex(0);
            engine.start();
            QVERIFY(engine.isRunning());

            QTcpSocket wsSock;
            wsSock.connectToHost(QHostAddress::LocalHost, webPort);
            QVERIFY(wsSock.waitForConnected(2000));
            wsSock.write("GET /ws?screen=Audience HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
            wsSock.flush();

            QByteArray rxBuf;
            auto drainWsTextPayloads = [&]() -> QList<QJsonObject> {
                QElapsedTimer waitTimer;
                waitTimer.start();
                while (waitTimer.elapsed() < 80) {
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                    if (wsSock.bytesAvailable() > 0) {
                        rxBuf.append(wsSock.readAll());
                    }
                }
                if (const qsizetype hdrEnd = rxBuf.indexOf("\r\n\r\n"); hdrEnd >= 0 && rxBuf.startsWith("HTTP/1.1 101")) {
                    rxBuf.remove(0, hdrEnd + 4);
                }
                QList<QJsonObject> msgs;
                while (rxBuf.size() >= 2) {
                    const quint8 b0 = static_cast<quint8>(rxBuf.at(0));
                    const quint8 b1 = static_cast<quint8>(rxBuf.at(1));
                    const quint8 opcode = b0 & 0x0F;
                    quint64 len = b1 & 0x7F;
                    qsizetype pos = 2;
                    if (len == 126) {
                        if (rxBuf.size() < 4) break;
                        len = (static_cast<quint64>(static_cast<quint8>(rxBuf.at(2))) << 8) |
                              static_cast<quint64>(static_cast<quint8>(rxBuf.at(3)));
                        pos = 4;
                    } else if (len == 127) {
                        if (rxBuf.size() < 10) break;
                        len = 0;
                        for (int k = 0; k < 8; ++k) {
                            len = (len << 8) | static_cast<quint64>(static_cast<quint8>(rxBuf.at(2 + k)));
                        }
                        pos = 10;
                    }
                    if (static_cast<quint64>(rxBuf.size()) < static_cast<quint64>(pos) + len) break;
                    const QByteArray payload = rxBuf.mid(pos, static_cast<qsizetype>(len));
                    rxBuf.remove(0, pos + static_cast<qsizetype>(len));
                    if (opcode == 0x01) {
                        const QJsonDocument doc = QJsonDocument::fromJson(payload);
                        if (doc.isObject()) msgs.append(doc.object());
                    }
                }
                return msgs;
            };

            // Drain initial Plain Welcome layout + state
            const QList<QJsonObject> initMsgs = drainWsTextPayloads();
            QVERIFY(!initMsgs.isEmpty());

            // 5a. Switch from non-video deck (index 0) to video-background deck (index 1, Slide 0 has no text)
            showVm.setActiveIndex(1);
            const QList<QJsonObject> switchMsgs = drainWsTextPayloads();
            int switchLayoutCount = 0;
            QString switchBgMedia;
            QString switchSlideText = QStringLiteral("__unset__");
            for (const QJsonObject& m : switchMsgs) {
                const QString t = m.value(QStringLiteral("type")).toString();
                if (t == QLatin1String("layout")) {
                    ++switchLayoutCount;
                    switchBgMedia = m.value(QStringLiteral("canvas")).toObject().value(QStringLiteral("backgroundImage")).toString();
                } else if (t == QLatin1String("state")) {
                    switchSlideText = m.value(QStringLiteral("slideText")).toString();
                }
            }
            // Exactly ONE layout message with the video background (no intermediate empty-background bounce)
            QCOMPARE(switchLayoutCount, 1);
            QCOMPARE(switchBgMedia, QStringLiteral("christmas_motion_loop.mp4"));
            QCOMPARE(switchSlideText, QString());

            // 5b. Advance from Slide 0 (no text) to Slide 1 ("Joy to the world"):
            //     ZERO layout messages may be emitted — only state updates!
            engine.jumpToSlide(1);
            const QList<QJsonObject> advanceMsgs = drainWsTextPayloads();
            int advanceLayoutCount = 0;
            QString advanceSlideText;
            for (const QJsonObject& m : advanceMsgs) {
                const QString t = m.value(QStringLiteral("type")).toString();
                if (t == QLatin1String("layout")) {
                    ++advanceLayoutCount;
                } else if (t == QLatin1String("state")) {
                    advanceSlideText = m.value(QStringLiteral("slideText")).toString();
                }
            }
            QCOMPARE(advanceLayoutCount, 0);
            QCOMPARE(advanceSlideText, QStringLiteral("Joy to the world"));

            // 5c. Stage monitor preview & physical Stage window must NOT inherit deck globalBackgroundMedia
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Audience")).value(QStringLiteral("globalBackgroundMedia")).toString(),
                     QStringLiteral("christmas_motion_loop.mp4"));
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Stage")).value(QStringLiteral("globalBackgroundMedia")).toString(),
                     QString());
            engine.setScreenLocked(QStringLiteral("Stage"), true);
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Stage")).value(QStringLiteral("globalBackgroundMedia")).toString(),
                     QString());
            engine.setScreenLocked(QStringLiteral("Stage"), false);

            wsSock.disconnectFromHost();
            engine.stop();
        }
    }

    void testWindowsGpuAndHwVideoFallbackGuard() {
        // 1. Verify Qt 6's "," empty-list sentinel keeps QT_FFMPEG_DECODING_HW_DEVICE_TYPES set
        // (unlike "" which _putenv_s deletes on Windows CRT) and parses to zero HW device types.
        const bool hadPrev = qEnvironmentVariableIsSet("QT_FFMPEG_DECODING_HW_DEVICE_TYPES");
        const QByteArray prevVal = qgetenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES");
        const auto restoreEnv = qScopeGuard([&]() {
            if (hadPrev) {
                qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", prevVal);
            } else {
                qunsetenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES");
            }
        });

        qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", ",");
        QVERIFY(qEnvironmentVariableIsSet("QT_FFMPEG_DECODING_HW_DEVICE_TYPES"));
        const QString envVal = QString::fromUtf8(qgetenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES"));
        QCOMPARE(envVal, QStringLiteral(","));
        const QStringList parsedDevices = envVal.split(QLatin1Char(','), Qt::SkipEmptyParts);
        QVERIFY(parsedDevices.isEmpty());

        // 2. Verify main.cpp uses "," for disableHwVideo and exports Windows discrete-GPU affinity symbols
        QFile mainFile(QString(QT_TESTCASE_SOURCEDIR) + "/src/main.cpp");
        QVERIFY(mainFile.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString mainContent = QString::fromUtf8(mainFile.readAll());
        QVERIFY(mainContent.contains("qputenv(\"QT_FFMPEG_DECODING_HW_DEVICE_TYPES\", \",\")"));
        QVERIFY(!mainContent.contains("qputenv(\"QT_FFMPEG_DECODING_HW_DEVICE_TYPES\", \"\")"));
        QVERIFY(mainContent.contains("NvOptimusEnablement = 0x00000001"));
        QVERIFY(mainContent.contains("AmdPowerXpressRequestHighPerformance = 1"));
    }

    void testTildeBlankLinesInSlideDecksRoundTripHighlighterAndRendering() {
        Library::ensureDirectories();

        // ── 1. Trailing blank line ("Alone\n~") and empty [Intro] round-trip ──
        {
            LyricsEditorViewModel lvm;
            lvm.newDeck();
            const QString songTitle = QStringLiteral("__TestMoonlitHill_%1").arg(QDateTime::currentMSecsSinceEpoch());
            lvm.setCurrentTitle(songTitle);
            lvm.setRawLyricsText(QStringLiteral(
                "[Intro]\n\n\n"
                "[Verse 1]\n"
                "My world's standin' still\n"
                "On this moonlit hill\n\n"
                "Alone\n"
                "~\n\n"
                "The stars fill my eyes\n"
                "A strange and beautiful sight"
            ));
            lvm.saveDeck(true);
            const QString savedFilename = lvm.currentDeck()->sourceFile();
            QVERIFY(!savedFilename.isEmpty());
            const auto cleanup = qScopeGuard([&]() {
                QFile::remove(QDir(Library::slidedecksDir()).filePath(savedFilename));
            });

            const auto& comps = lvm.currentDeck()->components();
            QVERIFY(comps.contains(QStringLiteral("Intro")));
            QCOMPARE(comps.value(QStringLiteral("Intro")).size(), 1);
            QVERIFY(comps.contains(QStringLiteral("Verse 1")));
            const QList<SlideData>& v1 = comps.value(QStringLiteral("Verse 1"));
            QCOMPARE(v1.size(), 3);
            QCOMPARE(v1[0].lines, (QStringList{QStringLiteral("My world's standin' still"), QStringLiteral("On this moonlit hill")}));
            QCOMPARE(v1[1].lines, (QStringList{QStringLiteral("Alone"), QString()}));
            QCOMPARE(v1[2].lines, (QStringList{QStringLiteral("The stars fill my eyes"), QStringLiteral("A strange and beautiful sight")}));

            // Reload from .fohd on disk into a fresh LyricsEditorViewModel -> raw text preserves ~ ONLY where needed (no ~ under empty [Intro])
            LyricsEditorViewModel reloaded;
            reloaded.loadFromLibrary(savedFilename);
            const QString raw = reloaded.rawLyricsText();
            QVERIFY(raw.startsWith(QStringLiteral("[Intro]\n\n[Verse 1]\n")));
            QVERIFY(raw.contains(QStringLiteral("\n\nAlone\n~\n\nThe stars fill my eyes")));

            // Re-parsing the generated raw text must yield identical SlideData.lines
            reloaded.updateDeckFromRawText();
            const QList<SlideData>& v1Reparsed = reloaded.currentDeck()->components().value(QStringLiteral("Verse 1"));
            QCOMPARE(v1Reparsed.size(), 3);
            QCOMPARE(v1Reparsed[1].lines, (QStringList{QStringLiteral("Alone"), QString()}));
        }

        // ── 2. Leading blank line ("~\nMaking you feel..."), middle blank line, and standalone blank slide ──
        {
            LyricsEditorViewModel lvm;
            lvm.newDeck();
            lvm.setRawLyricsText(QStringLiteral(
                "[Verse 1]\n"
                "There is a moonlit day\n"
                "Making you feel so far away\n\n"
                "~\n"
                "Making you feel so far away\n\n"
                "Sing Hallelujah\n"
                "~\n"
                "Echo Hallelujah\n\n"
                "~"
            ));
            lvm.updateDeckFromRawText();

            const QList<SlideData>& v1 = lvm.currentDeck()->components().value(QStringLiteral("Verse 1"));
            QCOMPARE(v1.size(), 4);
            QCOMPARE(v1[0].lines, (QStringList{QStringLiteral("There is a moonlit day"), QStringLiteral("Making you feel so far away")}));
            QCOMPARE(v1[1].lines, (QStringList{QString(), QStringLiteral("Making you feel so far away")}));
            QCOMPARE(v1[2].lines, (QStringList{QStringLiteral("Sing Hallelujah"), QString(), QStringLiteral("Echo Hallelujah")}));
            QCOMPARE(v1[3].lines, (QStringList{QString()}));

            auto* previewVm = qobject_cast<SlideDeckViewModel*>(lvm.previewDeckModel());
            QVERIFY(previewVm != nullptr);
            QCOMPARE(previewVm->slideCount(), 4);
            QCOMPARE(previewVm->slideAt(1)->plainText(), QStringLiteral("\nMaking you feel so far away"));
            QCOMPARE(previewVm->slideAt(2)->plainText(), QStringLiteral("Sing Hallelujah\n\nEcho Hallelujah"));
            QCOMPARE(previewVm->slideAt(3)->plainText(), QString());
        }

        // ── 3. LyricsSyntaxHighlighter groups ~ with its owning slide and styles it as a blank-line marker ──
        {
            QTextDocument doc;
            LyricsSyntaxHighlighter highlighter(&doc);
            doc.setPlainText(QStringLiteral(
                "[Verse 1]\n"
                "Alone\n"
                "~\n"
                "\n"
                "~\n"
                "Making you feel so far away"
            ));
            highlighter.rehighlight();

            const QTextBlock bAlone = doc.findBlockByNumber(1);
            const QTextBlock bTildeBottom = doc.findBlockByNumber(2);
            const QTextBlock bTildeTop = doc.findBlockByNumber(4);
            const QTextBlock bMaking = doc.findBlockByNumber(5);

            QCOMPARE(bAlone.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentEven));
            QCOMPARE(bTildeBottom.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentEven));
            QCOMPARE(bTildeTop.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentOdd));
            QCOMPARE(bMaking.userState(), static_cast<int>(LyricsSyntaxHighlighter::StateInComponentOdd));

            const auto ranges = bTildeBottom.layout()->formats();
            QVERIFY(!ranges.isEmpty());
            QCOMPARE(ranges.first().format.fontWeight(), static_cast<int>(QFont::Bold));
        }

        // ── 4. SlidePreview QQuickText preserves exact 2-line height for BOTH trailing ("Alone\n") and leading ("\nAlone") blank lines ──
        {
            QQmlEngine qmlEngine;
            qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider);
            AppContext appCtx(&qmlEngine);
            qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
            qmlRegisterType(QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"),
                            "fohmedia", 0, 5, "SlidePreview");
            qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
            qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

            QQmlComponent comp(&qmlEngine, QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"));
            QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
            std::unique_ptr<QQuickItem> preview(qobject_cast<QQuickItem*>(comp.create(qmlEngine.rootContext())));
            QVERIFY(preview != nullptr);
            preview->setWidth(1920);
            preview->setHeight(1080);
            preview->setProperty("layoutName", QStringLiteral("Default"));

            QQuickItem* txtItem = preview->findChild<QQuickItem*>(QStringLiteral("textDisplayItem"));
            QVERIFY(txtItem != nullptr);

            preview->setProperty("slideText", QStringLiteral("Alone"));
            const qreal h1 = txtItem->property("contentHeight").toReal();
            QVERIFY(h1 > 20.0);

            preview->setProperty("slideText", QStringLiteral("Alone\n"));
            const qreal hTrailingBlank = txtItem->property("contentHeight").toReal();

            preview->setProperty("slideText", QStringLiteral("\nAlone"));
            const qreal hLeadingBlank = txtItem->property("contentHeight").toReal();

            preview->setProperty("slideText", QStringLiteral("Alone\n\n"));
            const qreal hTwoTrailingBlanks = txtItem->property("contentHeight").toReal();

            QVERIFY2(qAbs(hTrailingBlank - 2.0 * h1) < 2.0,
                     qPrintable(QStringLiteral("Expected 2-line height (%1), got %2").arg(2.0 * h1).arg(hTrailingBlank)));
            QVERIFY2(qAbs(hLeadingBlank - hTrailingBlank) < 1.0,
                     qPrintable(QStringLiteral("Leading (%1) vs Trailing (%2) blank line height mismatch").arg(hLeadingBlank).arg(hTrailingBlank)));
            QVERIFY2(qAbs(hTwoTrailingBlanks - 3.0 * h1) < 3.0,
                     qPrintable(QStringLiteral("Expected 3-line height (%1), got %2").arg(3.0 * h1).arg(hTwoTrailingBlanks)));
        }
    }

    void testCustomComponentTypesEndToEnd() {
        const QString settingsPath = QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
                                         .absoluteFilePath(QStringLiteral("settings.json"));
        QByteArray origBytes;
        bool hadOrig = false;
        {
            QFile f(settingsPath);
            if (f.open(QIODevice::ReadOnly)) {
                origBytes = f.readAll();
                hadOrig = true;
            }
        }
        const auto restoreSettings = qScopeGuard([&]() {
            if (hadOrig) {
                QFile f(settingsPath);
                if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    f.write(origBytes);
                }
            } else {
                QFile::remove(settingsPath);
            }
        });

        // 1. Validation, CRUD, persistence, and reset preservation
        {
            SettingsManager sm;
            QVERIFY(sm.customComponentTypes().isEmpty());
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("   ")).isEmpty());
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("Verse")).isEmpty());
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("verse")).isEmpty());
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("Pre-Chorus")).isEmpty());
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("PassThrough")).isEmpty());
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("Verse 1")).isEmpty());
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("Images")).isEmpty());
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("Bad[Tag")).isEmpty());

            QSignalSpy customSpy(&sm, &SettingsManager::customComponentTypesChanged);
            QSignalSpy colorSpy(&sm, &SettingsManager::lyricsColorChanged);

            // Outer brackets sanitize cleanly: "[Solo]" -> "Solo"
            QVERIFY(sm.validateCustomComponentName(QStringLiteral("[Solo]")).isEmpty());
            QVERIFY(sm.addCustomComponentType(QStringLiteral("[Solo]"), QColor("#14B8A6")));
            QCOMPARE(customSpy.count(), 1);
            QCOMPARE(colorSpy.count(), 1);

            // Duplicate check is case-insensitive
            QVERIFY(!sm.validateCustomComponentName(QStringLiteral("solo")).isEmpty());
            QVERIFY(!sm.addCustomComponentType(QStringLiteral("solo"), QColor("#FF00FF")));

            // Multi-word custom component
            QVERIFY(sm.addCustomComponentType(QStringLiteral("Post Chorus"), QColor("#F97316")));
            QCOMPARE(sm.customComponentNames(), (QStringList{QStringLiteral("Solo"), QStringLiteral("Post Chorus")}));

            // Single entry only in masterComponentNames (no numbered auto-expansion)
            const QStringList master = sm.masterComponentNames();
            QVERIFY(master.contains(QStringLiteral("Solo")));
            QVERIFY(!master.contains(QStringLiteral("Solo 1")));
            QVERIFY(master.contains(QStringLiteral("Post Chorus")));
            QVERIFY(!master.contains(QStringLiteral("Post Chorus 1")));

            // Color resolution for exact and manually typed numbered variants
            const QColor fallback("#2d2d2d");
            QCOMPARE(sm.resolveComponentColor(QStringLiteral("Solo"), fallback), QColor("#14B8A6"));
            QCOMPARE(sm.resolveComponentColor(QStringLiteral("solo"), fallback), QColor("#14B8A6"));
            QCOMPARE(sm.resolveComponentColor(QStringLiteral("Solo 1"), fallback), QColor("#14B8A6").darker(150));
            QCOMPARE(sm.resolveComponentColor(QStringLiteral("Solo 2"), fallback), QColor("#14B8A6").darker(200));
            QCOMPARE(sm.resolveComponentColor(QStringLiteral("Post Chorus"), fallback), QColor("#F97316"));
            QCOMPARE(sm.resolveComponentColor(QStringLiteral("Post Chorus 1"), fallback), QColor("#F97316").darker(150));

            // Recolor custom component
            QVERIFY(sm.setCustomComponentColor(QStringLiteral("solo"), QColor("#06B6D4")));
            QCOMPARE(sm.resolveComponentColor(QStringLiteral("Solo"), fallback), QColor("#06B6D4"));

            // resetComponentColors() resets built-ins ONLY and preserves custom components
            sm.setIntroComponentColor(QColor("#112233"));
            sm.resetComponentColors();
            QCOMPARE(sm.introComponentColor(), QColor("#BDB76B"));
            QCOMPARE(sm.customComponentNames(), (QStringList{QStringLiteral("Solo"), QStringLiteral("Post Chorus")}));
            QCOMPARE(sm.resolveComponentColor(QStringLiteral("Solo"), fallback), QColor("#06B6D4"));

            // Persistence round-trip
            sm.flushPendingSave();
            SettingsManager reloaded;
            reloaded.loadSettings();
            QCOMPARE(reloaded.customComponentNames(), (QStringList{QStringLiteral("Solo"), QStringLiteral("Post Chorus")}));
            QCOMPARE(reloaded.resolveComponentColor(QStringLiteral("Solo"), fallback), QColor("#06B6D4"));
            QCOMPARE(reloaded.resolveComponentColor(QStringLiteral("Post Chorus"), fallback), QColor("#F97316"));

            // Renaming custom components (typo fix + case-only fix + collision rejection)
            QVERIFY(!reloaded.validateCustomComponentRename(QStringLiteral("Post Chorus"), QStringLiteral("Solo")).isEmpty());
            QVERIFY(!reloaded.validateCustomComponentRename(QStringLiteral("Post Chorus"), QStringLiteral("Chorus")).isEmpty());
            QVERIFY(reloaded.validateCustomComponentRename(QStringLiteral("Solo"), QStringLiteral("solo")).isEmpty());
            QVERIFY(reloaded.renameCustomComponentType(QStringLiteral("Solo"), QStringLiteral("solo")));
            QCOMPARE(reloaded.customComponentNames(), (QStringList{QStringLiteral("solo"), QStringLiteral("Post Chorus")}));
            QVERIFY(reloaded.renameCustomComponentType(QStringLiteral("solo"), QStringLiteral("Guitar Solo")));
            QCOMPARE(reloaded.customComponentNames(), (QStringList{QStringLiteral("Guitar Solo"), QStringLiteral("Post Chorus")}));
            QCOMPARE(reloaded.resolveComponentColor(QStringLiteral("Guitar Solo"), fallback), QColor("#06B6D4"));
            QVERIFY(reloaded.masterComponentNames().contains(QStringLiteral("Guitar Solo")));
            QVERIFY(!reloaded.masterComponentNames().contains(QStringLiteral("Solo")));

            // SlideDeck::renameComponentType migrates exact + numbered variants across components, order, and arrangements
            SlideDeck typoDeck(QStringLiteral("Typo Deck"));
            typoDeck.addComponent(QStringLiteral("PostChours"), {QStringList{QStringLiteral("Praise line")}});
            typoDeck.addComponent(QStringLiteral("PostChours 1"), {QStringList{QStringLiteral("Praise v1")}});
            typoDeck.setComponentOrder({QStringLiteral("PostChours"), QStringLiteral("PostChours 1")});
            Arrangement* typoArr = typoDeck.appendArrangement(QStringLiteral("Default"));
            typoArr->setSequence({QStringLiteral("PostChours"), QStringLiteral("PostChours 1")});
            QVERIFY(typoDeck.usesComponentType(QStringLiteral("PostChours")));
            QVERIFY(typoDeck.renameComponentType(QStringLiteral("PostChours"), QStringLiteral("PostChorus")));
            QVERIFY(!typoDeck.usesComponentType(QStringLiteral("PostChours")));
            QVERIFY(typoDeck.usesComponentType(QStringLiteral("PostChorus")));
            QCOMPARE(typoDeck.componentOrder(), (QStringList{QStringLiteral("PostChorus"), QStringLiteral("PostChorus 1")}));
            QCOMPARE(typoArr->sequence(), (QStringList{QStringLiteral("PostChorus"), QStringLiteral("PostChorus 1")}));

            // Deletion
            QVERIFY(reloaded.removeCustomComponentType(QStringLiteral("Post Chorus")));
            QCOMPARE(reloaded.customComponentNames(), QStringList{QStringLiteral("Guitar Solo")});
            QVERIFY(!reloaded.masterComponentNames().contains(QStringLiteral("Post Chorus")));
        }

        // 2. Services (SlideDeckViewModel) arrangement editing, AVAILABLE COMPONENTS sync, and conflict checking
        {
            SettingsManager sm;
            QVERIFY(sm.addCustomComponentType(QStringLiteral("PostChorus"), QColor("#14B8A6")));

            SlideDeck deck;
            deck.setName(QStringLiteral("Test Song"));
            deck.addComponent(QStringLiteral("Chorus"), {QStringList{QStringLiteral("Sing aloud")}});
            deck.addComponent(QStringLiteral("Post-Chorus"), {
                QStringList{QStringLiteral("Oh praise line 1")},
                QStringList{QStringLiteral("Oh praise line 2")}
            });
            deck.addComponent(QStringLiteral("Outro"), {QStringList{QStringLiteral("Different outro lyrics")}});
            // Simulate a deck loaded from disk where m_componentOrder is explicitly populated
            deck.setComponentOrder({QStringLiteral("Chorus"), QStringLiteral("Post-Chorus"), QStringLiteral("Outro")});

            Arrangement* arr = deck.appendArrangement(QStringLiteral("Default"));
            arr->setSequence({
                QStringLiteral("Chorus"),
                QStringLiteral("Post-Chorus"),
                QStringLiteral("Chorus"),
                QStringLiteral("Post-Chorus"),
                QStringLiteral("Outro")
            });
            deck.setDefaultArrangement(QStringLiteral("Default"));
            deck.setActiveArrangement(QStringLiteral("Default"));

            SlideDeckViewModel vm(&deck);
            vm.setSettingsManager(&sm);
            // Slides: [0]=Chorus, [1..2]=1st Post-Chorus, [3]=Chorus, [4..5]=2nd Post-Chorus, [6]=Outro
            QCOMPARE(vm.rowCount(), 7);

            QSignalSpy availSpy(&vm, &SlideDeckViewModel::availableComponentNamesChanged);
            QVERIFY(sm.addCustomComponentType(QStringLiteral("Spontaneous"), QColor("#A855F7")));
            QCOMPARE(availSpy.count(), 1);
            QVERIFY(vm.availableComponentNames().contains(QStringLiteral("PostChorus")));
            QVERIFY(vm.availableComponentNames().contains(QStringLiteral("Spontaneous")));

            // Changing 1st "Post-Chorus" (slide 1) to "PostChorus":
            // - not yet defined -> status "ok"
            // - immediately adds "PostChorus" to deck.componentNames() (AVAILABLE COMPONENTS)
            // - keeps "PostChorus" in vm.availableComponentNames() (Change Component dropdown)
            QSignalSpy deckCompsSpy(&deck, &SlideDeck::componentsChanged);
            const QVariantMap checkFirst = vm.checkComponentAssignment(1, QStringLiteral("PostChorus"));
            QCOMPARE(checkFirst.value(QStringLiteral("status")).toString(), QStringLiteral("ok"));
            vm.splitComponentGroup(1, QStringLiteral("PostChorus"));
            QVERIFY(deckCompsSpy.count() >= 1);
            QVERIFY(deck.componentNames().contains(QStringLiteral("PostChorus")));
            QVERIFY(deck.componentNames().contains(QStringLiteral("Post-Chorus"))); // 2nd instance still uses Post-Chorus
            QVERIFY(vm.availableComponentNames().contains(QStringLiteral("PostChorus")));

            // Changing 2nd "Post-Chorus" (slide 4) to "PostChorus":
            // - already defined, AND slide definitions match -> status "ok" (no conflict prompt)
            // - cleans up orphaned "Post-Chorus" once zero arrangements reference it
            const QVariantMap checkSecondMatching = vm.checkComponentAssignment(4, QStringLiteral("PostChorus"));
            QCOMPARE(checkSecondMatching.value(QStringLiteral("status")).toString(), QStringLiteral("ok"));
            vm.splitComponentGroup(4, QStringLiteral("PostChorus"));
            QCOMPARE(arr->sequence(), (QStringList{
                QStringLiteral("Chorus"),
                QStringLiteral("PostChorus"),
                QStringLiteral("Chorus"),
                QStringLiteral("PostChorus"),
                QStringLiteral("Outro")
            }));
            QVERIFY(deck.componentNames().contains(QStringLiteral("PostChorus")));
            QVERIFY(!deck.componentNames().contains(QStringLiteral("Post-Chorus")));

            // Changing 1-slide "Outro" (slide 6) to already-defined 2-slide "PostChorus":
            // - slide text & slide count differ -> status "conflict"
            const QVariantMap checkConflict = vm.checkComponentAssignment(6, QStringLiteral("PostChorus"));
            QCOMPARE(checkConflict.value(QStringLiteral("status")).toString(), QStringLiteral("conflict"));
            QCOMPARE(checkConflict.value(QStringLiteral("oldComponent")).toString(), QStringLiteral("Outro"));
            QCOMPARE(checkConflict.value(QStringLiteral("newComponent")).toString(), QStringLiteral("PostChorus"));
            QCOMPARE(checkConflict.value(QStringLiteral("currentSlideCount")).toInt(), 1);
            QCOMPARE(checkConflict.value(QStringLiteral("existingSlideCount")).toInt(), 2);
            QVERIFY(checkConflict.value(QStringLiteral("currentPreview")).toString().contains(QStringLiteral("Different outro lyrics")));
            QVERIFY(checkConflict.value(QStringLiteral("existingPreview")).toString().contains(QStringLiteral("Oh praise line 1")));

            // Confirming "Use Existing Definition" replaces the 1-slide Outro at arrIndex 4 with the 2-slide PostChorus definition
            vm.splitComponentGroup(6, QStringLiteral("PostChorus"));
            QCOMPARE(vm.rowCount(), 8);
            QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::ComponentNameRole).toString(), QStringLiteral("PostChorus"));
            QCOMPARE(vm.data(vm.index(6, 0), SlideDeckViewModel::SlideTextRole).toString(), QStringLiteral("Oh praise line 1"));
            QCOMPARE(vm.data(vm.index(7, 0), SlideDeckViewModel::ComponentNameRole).toString(), QStringLiteral("PostChorus"));
            QCOMPARE(vm.data(vm.index(7, 0), SlideDeckViewModel::SlideTextRole).toString(), QStringLiteral("Oh praise line 2"));
            // Authoritative PostChorus definition was NOT overwritten by "Different outro lyrics"
            QCOMPARE(deck.components().value(QStringLiteral("PostChorus")).size(), 2);
            QCOMPARE(deck.components().value(QStringLiteral("PostChorus"))[0].lines.join(QLatin1Char('\n')),
                     QStringLiteral("Oh praise line 1"));

            // Exiting Edit Arrangement (saveAllEdits) keeps PostChorus in deck.componentNames()
            vm.saveAllEdits();
            QVERIFY(deck.componentNames().contains(QStringLiteral("PostChorus")));
        }

        // 3. Full AppContext regression: changing component during Edit Arrangement NEVER resets model or jumps selection to slide 0
        {
            AppContext appCtx(nullptr);
            if (!appCtx.settingsManager()->customComponentNames().contains(QStringLiteral("PostChorus"), Qt::CaseInsensitive)) {
                QVERIFY(appCtx.settingsManager()->addCustomComponentType(QStringLiteral("PostChorus"), QColor("#14B8A6")));
            }

            SlideDeck deck;
            deck.setName(QStringLiteral("No Jump Song"));
            deck.addComponent(QStringLiteral("Chorus"), {QStringList{QStringLiteral("Sing aloud")}});
            deck.addComponent(QStringLiteral("Post-Chorus"), {
                QStringList{QStringLiteral("Oh praise line 1")},
                QStringList{QStringLiteral("Oh praise line 2")}
            });
            deck.setComponentOrder({QStringLiteral("Chorus"), QStringLiteral("Post-Chorus")});
            Arrangement* arr = deck.appendArrangement(QStringLiteral("Default"));
            arr->setSequence({
                QStringLiteral("Chorus"),
                QStringLiteral("Post-Chorus"),
                QStringLiteral("Chorus"),
                QStringLiteral("Post-Chorus")
            });
            deck.setDefaultArrangement(QStringLiteral("Default"));
            deck.setActiveArrangement(QStringLiteral("Default"));

            SlideDeckViewModel* deckVm = appCtx.slideDeckModel();
            deckVm->setDeck(&deck);
            QCOMPARE(appCtx.displayEngine()->currentSlideNumber(), 1); // DisplayEngine holds slide 0

            // Enter Edit Arrangement mode and scroll/select down to slide 4 (2nd Post-Chorus)
            deckVm->setEditingArrangement(true);
            deckVm->setSelectedSlideIndex(1);

            QSignalSpy resetSpy(deckVm, &QAbstractItemModel::modelAboutToBeReset);

            // Change 1st Post-Chorus (slide 1) -> PostChorus: no model reset, selection stays on slide 1
            deckVm->splitComponentGroup(1, QStringLiteral("PostChorus"));
            QCOMPARE(resetSpy.count(), 0);
            QCOMPARE(deckVm->selectedSlideIndex(), 1);
            QCOMPARE(appCtx.displayEngine()->currentSlideNumber(), 1);

            // Select 2nd Post-Chorus (slide 4) and change to identical PostChorus: no model reset, selection stays on slide 4 (NOT 0!)
            deckVm->setSelectedSlideIndex(4);
            QCOMPARE(deckVm->checkComponentAssignment(4, QStringLiteral("PostChorus")).value(QStringLiteral("status")).toString(),
                     QStringLiteral("ok"));
            deckVm->splitComponentGroup(4, QStringLiteral("PostChorus"));
            QCOMPARE(resetSpy.count(), 0);
            QCOMPARE(deckVm->selectedSlideIndex(), 4);
            QCOMPARE(appCtx.displayEngine()->currentSlideNumber(), 1);

            // Editing slide text while editingArrangement is true also preserves selectedSlideIndex = 4
            deckVm->setSlideText(4, QStringLiteral("Oh praise line 1 edited"));
            deckVm->saveAllEdits();
            QCOMPARE(resetSpy.count(), 0);
            QCOMPARE(deckVm->selectedSlideIndex(), 4);

            // Performance checks:
            // - Recoloring a custom component does NOT emit customComponentNamesChanged or availableComponentNamesChanged
            QSignalSpy namesSpy(appCtx.settingsManager(), &SettingsManager::customComponentNamesChanged);
            QSignalSpy availSpy(deckVm, &SlideDeckViewModel::availableComponentNamesChanged);
            QVERIFY(appCtx.settingsManager()->setCustomComponentColor(QStringLiteral("PostChorus"), QColor("#EC4899")));
            QCOMPARE(namesSpy.count(), 0);
            QCOMPARE(availSpy.count(), 0);
            // - Cache invalidates immediately on recolor and unknown names preserve distinct caller fallbacks
            QCOMPARE(appCtx.getComponentColor(QStringLiteral("PostChorus 1"), QColor("#111111")), QColor("#EC4899").darker(150));
            QCOMPARE(appCtx.getComponentColor(QStringLiteral("UnknownSection"), QColor("#111111")), QColor("#111111"));
            QCOMPARE(appCtx.getComponentColor(QStringLiteral("UnknownSection"), QColor("#999999")), QColor("#999999"));

            // - SlideDeck::renameComponentType on an active deck triggers only 1 rebuild (not 2) with non-empty slides
            resetSpy.clear();
            QVERIFY(deck.renameComponentType(QStringLiteral("PostChorus"), QStringLiteral("RefrainTag")));
            QCOMPARE(resetSpy.count(), 1);
            QCOMPARE(deckVm->data(deckVm->index(1, 0), SlideDeckViewModel::ComponentNameRole).toString(),
                     QStringLiteral("RefrainTag"));
            QVERIFY(!deckVm->data(deckVm->index(1, 0), SlideDeckViewModel::SlideTextRole).toString().isEmpty());
        }

        // 4. QML compilation, lazy-loading, & binding verification for SettingsView, LyricsEditorView, and ServicesView
        {
            QFile svFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SettingsView.qml");
            QVERIFY(svFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString svContent = QString::fromUtf8(svFile.readAll());
            QVERIFY(svContent.contains("AppContext.settingsManager.addCustomComponentType("));
            QVERIFY(svContent.contains("AppContext.settingsManager.removeCustomComponentType("));
            QVERIFY(svContent.contains("AppContext.settingsManager.setCustomComponentColor("));
            QVERIFY(svContent.contains("id: renameCustomCompDialogLoader"));
            QVERIFY(svContent.contains("id: renameCustomCompDialog"));
            QVERIFY(svContent.contains("id: customActionsLoader"));
            QVERIFY(svContent.contains("AppContext.renameCustomComponent("));

            QFile leFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LyricsEditorView.qml");
            QVERIFY(leFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString leContent = QString::fromUtf8(leFile.readAll());
            QVERIFY(leContent.contains("AppContext.settingsManager.masterComponentNames"));

            QFile srvFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/ServicesView.qml");
            QVERIFY(srvFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString srvContent = QString::fromUtf8(srvFile.readAll());
            QVERIFY(srvContent.contains("AppContext.slideDeckModel.checkComponentAssignment("));
            QVERIFY(srvContent.contains("id: componentConflictDialogLoader"));
            QVERIFY(srvContent.contains("id: componentConflictDialog"));
            QVERIFY(srvContent.contains("id: changeCompInstantiator"));
        }
    }

    void testArrangementPrefixEnabledSettingAndBindings() {
        {
            SettingsManager baseline;
            QCOMPARE(baseline.arrangementPrefixEnabled(), true);

            baseline.loadSettings();
            const bool prevEnabled = baseline.arrangementPrefixEnabled();
            const QString prevPrefix = baseline.arrangementPrefix();
            const auto restoreGuard = qScopeGuard([&]() {
                SettingsManager restore;
                restore.loadSettings();
                restore.setArrangementPrefixEnabled(prevEnabled);
                restore.setArrangementPrefix(prevPrefix);
                restore.flushPendingSave();
            });

            SettingsManager sm;
            sm.loadSettings();
            sm.setArrangementPrefixEnabled(true);
            QSignalSpy enabledSpy(&sm, &SettingsManager::arrangementPrefixEnabledChanged);

            sm.setArrangementPrefixEnabled(false);
            QCOMPARE(sm.arrangementPrefixEnabled(), false);
            QCOMPARE(enabledSpy.count(), 1);
            sm.flushPendingSave();

            SettingsManager reloadedOff;
            reloadedOff.loadSettings();
            QCOMPARE(reloadedOff.arrangementPrefixEnabled(), false);

            sm.setArrangementPrefixEnabled(true);
            QCOMPARE(sm.arrangementPrefixEnabled(), true);
            QCOMPARE(enabledSpy.count(), 2);
            sm.flushPendingSave();

            SettingsManager reloadedOn;
            reloadedOn.loadSettings();
            QCOMPARE(reloadedOn.arrangementPrefixEnabled(), true);
        }

        {
            QFile svFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SettingsView.qml");
            QVERIFY(svFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString svContent = QString::fromUtf8(svFile.readAll());
            QVERIFY(svContent.contains("id: prefixEnableSwitch"));
            QVERIFY(svContent.contains("checked: AppContext.settingsManager.arrangementPrefixEnabled"));
            QVERIFY(svContent.contains("onToggled: AppContext.settingsManager.arrangementPrefixEnabled = checked"));

            QFile srvFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/ServicesView.qml");
            QVERIFY(srvFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString srvContent = QString::fromUtf8(srvFile.readAll());
            QCOMPARE(srvContent.count("if (!AppContext.settingsManager.arrangementPrefixEnabled)"), 2);

            QFile leFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LyricsEditorView.qml");
            QVERIFY(leFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString leContent = QString::fromUtf8(leFile.readAll());
            QCOMPARE(leContent.count("if (!AppContext.settingsManager.arrangementPrefixEnabled)"), 1);
        }
    }

    void testLayoutDropShadowEndToEnd() {
        // 1. SlideLayout, SlideLayoutTimer, and SlideLayoutElement JSON round-trip (including explicit 0 blur/offset & legacy defaults)
        {
            SlideLayout src;
            src.name = QStringLiteral("OverlayShadowTest");
            src.backgroundColor = QColor(0, 0, 0, 0);
            src.shadowEnabled = true;
            src.shadowColor = QColor(10, 20, 30, 210);
            src.shadowBlur = 14;
            src.shadowOffsetX = -4;
            src.shadowOffsetY = 6;

            src.hasNextText = true;
            src.nextShadowEnabled = true;
            src.nextShadowColor = QColor(0, 0, 0, 180);
            src.nextShadowBlur = 0; // Explicit hard shadow (0 blur) must preserve 0, not fall back to default 8
            src.nextShadowOffsetX = 0;
            src.nextShadowOffsetY = 0;

            SlideLayoutTimer tmr;
            tmr.timerId = QStringLiteral("countdown1");
            tmr.shadowEnabled = true;
            tmr.shadowColor = QColor(0, 0, 0, 230);
            tmr.shadowBlur = 12;
            tmr.shadowOffsetX = 5;
            tmr.shadowOffsetY = 5;
            src.timers.append(tmr);

            SlideLayoutElement customEl;
            customEl.elementId = QStringLiteral("ComponentName_1");
            customEl.shadowEnabled = true;
            customEl.shadowColor = QColor(5, 10, 15, 195);
            customEl.shadowBlur = 6;
            customEl.shadowOffsetX = 2;
            customEl.shadowOffsetY = 4;
            src.customElements.append(customEl);

            const SlideLayout loaded = SlideLayout::fromJson(src.toJson());
            QCOMPARE(loaded.shadowEnabled, true);
            QCOMPARE(loaded.shadowColor, QColor(10, 20, 30, 210));
            QCOMPARE(loaded.shadowBlur, 14);
            QCOMPARE(loaded.shadowOffsetX, -4);
            QCOMPARE(loaded.shadowOffsetY, 6);

            QCOMPARE(loaded.nextShadowEnabled, true);
            QCOMPARE(loaded.nextShadowColor, QColor(0, 0, 0, 180));
            QCOMPARE(loaded.nextShadowBlur, 0);
            QCOMPARE(loaded.nextShadowOffsetX, 0);
            QCOMPARE(loaded.nextShadowOffsetY, 0);

            QCOMPARE(loaded.timers.size(), 1);
            QCOMPARE(loaded.timers[0].shadowEnabled, true);
            QCOMPARE(loaded.timers[0].shadowColor, QColor(0, 0, 0, 230));
            QCOMPARE(loaded.timers[0].shadowBlur, 12);
            QCOMPARE(loaded.timers[0].shadowOffsetX, 5);
            QCOMPARE(loaded.timers[0].shadowOffsetY, 5);

            QCOMPARE(loaded.customElements.size(), 1);
            QCOMPARE(loaded.customElements[0].shadowEnabled, true);
            QCOMPARE(loaded.customElements[0].shadowColor, QColor(5, 10, 15, 195));
            QCOMPARE(loaded.customElements[0].shadowBlur, 6);
            QCOMPARE(loaded.customElements[0].shadowOffsetX, 2);
            QCOMPARE(loaded.customElements[0].shadowOffsetY, 4);

            // Legacy JSON without shadow keys: disabled by default, ready-to-use defaults when toggled on
            QJsonObject legacyObj;
            legacyObj[QStringLiteral("name")] = QStringLiteral("LegacyNoShadow");
            const SlideLayout legacy = SlideLayout::fromJson(legacyObj);
            QCOMPARE(legacy.shadowEnabled, false);
            QCOMPARE(legacy.shadowColor, QColor(0, 0, 0, 200));
            QCOMPARE(legacy.shadowBlur, 8);
            QCOMPARE(legacy.shadowOffsetX, 3);
            QCOMPARE(legacy.shadowOffsetY, 3);
            QCOMPARE(legacy.nextShadowEnabled, false);

            // StageProtocol serialization check for Chromecast & WebStageServer
            const StageProtocol::LayoutPayload payload = StageProtocol::buildLayoutPayload(src, QStringLiteral("OverlayShadowTest"), false);
            QVERIFY(payload.isValid());
            const QJsonArray widgets = QJsonDocument::fromJson(payload.compactJsonUtf8).object()[QStringLiteral("widgets")].toArray();
            QCOMPARE(widgets.size(), 4);
            bool checkedMain = false, checkedNext = false, checkedTimer = false, checkedCustom = false;
            for (const QJsonValue& v : widgets) {
                const QJsonObject w = v.toObject();
                const QString kind = w[QStringLiteral("kind")].toString();
                if (kind == QLatin1String("mainText")) {
                    checkedMain = true;
                    QCOMPARE(w[QStringLiteral("shadowEnabled")].toBool(), true);
                    QCOMPARE(w[QStringLiteral("shadowBlur")].toInt(), 14);
                    QCOMPARE(w[QStringLiteral("shadowOffsetX")].toInt(), -4);
                    QCOMPARE(w[QStringLiteral("shadowOffsetY")].toInt(), 6);
                    QVERIFY(w[QStringLiteral("shadowColor")].toString().startsWith(QLatin1String("rgba(10, 20, 30,")));
                } else if (kind == QLatin1String("nextText")) {
                    checkedNext = true;
                    QCOMPARE(w[QStringLiteral("shadowEnabled")].toBool(), true);
                    QCOMPARE(w[QStringLiteral("shadowBlur")].toInt(), 0);
                } else if (kind == QLatin1String("timer")) {
                    checkedTimer = true;
                    QCOMPARE(w[QStringLiteral("shadowEnabled")].toBool(), true);
                    QCOMPARE(w[QStringLiteral("shadowBlur")].toInt(), 12);
                } else if (kind == QLatin1String("ComponentName")) {
                    checkedCustom = true;
                    QCOMPARE(w[QStringLiteral("shadowEnabled")].toBool(), true);
                    QCOMPARE(w[QStringLiteral("shadowBlur")].toInt(), 6);
                }
            }
            QVERIFY(checkedMain && checkedNext && checkedTimer && checkedCustom);
        }

        // 2. LayoutEditorViewModel unified selection proxies, undo/redo, and Library::getLayoutProperties cache
        {
            LayoutEditorViewModel vm;
            const QString testName = QStringLiteral("__TestDropShadow_%1").arg(QDateTime::currentMSecsSinceEpoch());
            vm.createNewLayout(testName, 1920, 1080, QStringLiteral("confidence"));
            QVERIFY(vm.hasActiveLayout());
            const QString createdName = vm.layoutName();
            const auto cleanup = qScopeGuard([&]() {
                if (vm.hasActiveLayout() && vm.layoutName() == createdName) {
                    vm.removeActiveLayout();
                } else {
                    const QString path = QDir(Library::layoutsDir()).filePath(createdName + QStringLiteral(".fohl"));
                    QFile::remove(path);
                    Library::invalidateLayoutCache(createdName);
                }
            });

            // Main Text selection proxy & undo/redo
            vm.setSelectedElementId(QStringLiteral("mainText"));
            QCOMPARE(vm.selectedShadowEnabled(), false);
            vm.setSelectedShadowEnabled(true);
            QCOMPARE(vm.shadowEnabled(), true);
            QCOMPARE(vm.selectedShadowEnabled(), true);
            vm.setSelectedShadowColor(QColor(0, 0, 0, 220));
            vm.setSelectedShadowBlur(16);
            vm.setSelectedShadowOffsetX(5);
            vm.setSelectedShadowOffsetY(7);
            QCOMPARE(vm.shadowBlur(), 16);
            QCOMPARE(vm.shadowOffsetX(), 5);
            QCOMPARE(vm.shadowOffsetY(), 7);

            // Timer & Custom element proxies
            vm.addTimerToLayout(QStringLiteral("tmrA"));
            vm.setSelectedElementId(QStringLiteral("timer_tmrA"));
            vm.setSelectedShadowEnabled(true);
            vm.setSelectedShadowBlur(10);
            QCOMPARE(vm.selectedShadowEnabled(), true);
            QCOMPARE(vm.selectedShadowBlur(), 10);

            vm.addCustomElementToLayout(QStringLiteral("SlideCount_99"));
            vm.setSelectedElementId(QStringLiteral("SlideCount_99"));
            vm.setSelectedShadowEnabled(true);
            vm.setSelectedShadowOffsetX(-3);
            QCOMPARE(vm.selectedShadowEnabled(), true);
            QCOMPARE(vm.selectedShadowOffsetX(), -3);

            vm.flushPendingSave();
            const QVariantMap props = Library::getLayoutProperties(createdName);
            QCOMPARE(props.value(QStringLiteral("shadowEnabled")).toBool(), true);
            QCOMPARE(props.value(QStringLiteral("shadowBlur")).toInt(), 16);
            QCOMPARE(props.value(QStringLiteral("shadowOffsetX")).toInt(), 5);
            QCOMPARE(props.value(QStringLiteral("shadowOffsetY")).toInt(), 7);

            // Undo/Redo restores shadow properties cleanly
            vm.setSelectedElementId(QStringLiteral("mainText"));
            vm.setSelectedShadowEnabled(false);
            QCOMPARE(vm.shadowEnabled(), false);
            vm.undo();
            QCOMPARE(vm.shadowEnabled(), true);
            vm.redo();
            QCOMPARE(vm.shadowEnabled(), false);
        }

        // 3. LayoutEditorView.qml & receiver.js wiring checks
        {
            QFile leFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LayoutEditorView.qml");
            QVERIFY(leFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString leSrc = QString::fromUtf8(leFile.readAll());
            QVERIFY(leSrc.contains(QStringLiteral("title: \"Drop Shadow\"")));
            QVERIFY(leSrc.contains(QStringLiteral("id: shadowColorDialog")));
            QVERIFY(leSrc.contains(QStringLiteral("shadowColorDialog.visible")));
            QVERIFY(leSrc.contains(QStringLiteral("selectedShadowEnabled")));

            QFile rxFile(QString(QT_TESTCASE_SOURCEDIR) + "/chromecast-receiver/receiver.js");
            QVERIFY(rxFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString rxSrc = QString::fromUtf8(rxFile.readAll());
            QVERIFY(rxSrc.contains(QStringLiteral("el.style.textShadow")));
        }

        // 4. Real GPU RHI pixel verification: white text over pure white background & transparent overlay
        {
            const int kW = 320;
            const int kH = 180;
            QQuickRenderControl renderControl;
            QQuickWindow quickWindow(&renderControl);
            quickWindow.setColor(QColor(0, 0, 0, 0));
            quickWindow.setGeometry(0, 0, kW, kH);
            if (!renderControl.initialize()) {
                QSKIP("Headless QQuickRenderControl RHI backend unavailable in this environment");
            }

            QRhi* rhi = renderControl.rhi();
            QVERIFY(rhi != nullptr);
            std::unique_ptr<QRhiTexture> colorTex(rhi->newTexture(
                QRhiTexture::RGBA8, QSize(kW, kH), 1,
                QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
            QVERIFY(colorTex->create());
            std::unique_ptr<QRhiRenderBuffer> dsBuf(rhi->newRenderBuffer(
                QRhiRenderBuffer::DepthStencil, QSize(kW, kH), 1));
            QVERIFY(dsBuf->create());
            QRhiTextureRenderTargetDescription rtDesc(QRhiColorAttachment(colorTex.get()));
            rtDesc.setDepthStencilBuffer(dsBuf.get());
            std::unique_ptr<QRhiTextureRenderTarget> rt(rhi->newTextureRenderTarget(rtDesc));
            std::unique_ptr<QRhiRenderPassDescriptor> rp(rt->newCompatibleRenderPassDescriptor());
            rt->setRenderPassDescriptor(rp.get());
            QVERIFY(rt->create());
            QQuickRenderTarget qrt = QQuickRenderTarget::fromRhiRenderTarget(rt.get());
            if (rhi->isYUpInFramebuffer()) {
                qrt.setMirrorVertically(true);
            }
            quickWindow.setRenderTarget(qrt);

            auto renderFrame = [&](QImage& outImg) {
                renderControl.polishItems();
                renderControl.beginFrame();
                renderControl.sync();
                renderControl.render();
                QRhiReadbackResult rb;
                QRhiResourceUpdateBatch* batch = rhi->nextResourceUpdateBatch();
                batch->readBackTexture(QRhiReadbackDescription(colorTex.get()), &rb);
                renderControl.commandBuffer()->resourceUpdate(batch);
                renderControl.endFrame();
                if (!rb.data.isEmpty()) {
                    outImg = QImage(reinterpret_cast<const uchar*>(rb.data.constData()),
                                    rb.pixelSize.width(), rb.pixelSize.height(),
                                    rb.pixelSize.width() * 4, QImage::Format_RGBA8888_Premultiplied).copy();
                }
            };

            QQmlEngine qmlEngine;
            qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider);
            AppContext appCtx(&qmlEngine);
            qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
            qmlRegisterType(QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"),
                            "fohmedia", 0, 5, "SlidePreview");
            qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
            qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

            QQmlComponent comp(&qmlEngine, QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"));
            QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
            std::unique_ptr<QQuickItem> preview(qobject_cast<QQuickItem*>(comp.create(qmlEngine.rootContext())));
            QVERIFY(preview != nullptr);
            preview->setParentItem(quickWindow.contentItem());
            preview->setWidth(kW);
            preview->setHeight(kH);
            preview->setProperty("layoutName", QStringLiteral("OverlayWhiteTest"));
            preview->setProperty("showBackground", true);
            preview->setProperty("renderBackground", true);
            preview->setProperty("renderText", true);
            preview->setProperty("slideText", QStringLiteral("WHITE OVERLAY"));

            QVariantMap whiteBgProps;
            whiteBgProps[QStringLiteral("width")] = 320;
            whiteBgProps[QStringLiteral("height")] = 180;
            whiteBgProps[QStringLiteral("backgroundColor")] = QStringLiteral("#ffffffff"); // Pure white background
            whiteBgProps[QStringLiteral("hasMainText")] = true;
            whiteBgProps[QStringLiteral("textBoundsX")] = 10;
            whiteBgProps[QStringLiteral("textBoundsY")] = 10;
            whiteBgProps[QStringLiteral("textBoundsWidth")] = 300;
            whiteBgProps[QStringLiteral("textBoundsHeight")] = 160;
            whiteBgProps[QStringLiteral("fontFamily")] = QStringLiteral("Bebas Neue");
            whiteBgProps[QStringLiteral("fontSize")] = 56;
            whiteBgProps[QStringLiteral("fontColor")] = QStringLiteral("#ffffffff"); // Pure white text
            whiteBgProps[QStringLiteral("shadowEnabled")] = false;
            whiteBgProps[QStringLiteral("shadowColor")] = QStringLiteral("#e0000000");
            whiteBgProps[QStringLiteral("shadowBlur")] = 10;
            whiteBgProps[QStringLiteral("shadowOffsetX")] = 4;
            whiteBgProps[QStringLiteral("shadowOffsetY")] = 4;
            preview->setProperty("sharedLayoutProps", whiteBgProps);

            auto countDarkPixels = [](const QImage& img) {
                int dark = 0;
                for (int y = 0; y < img.height(); ++y) {
                    for (int x = 0; x < img.width(); ++x) {
                        const QColor c = img.pixelColor(x, y);
                        if (c.red() < 225 || c.green() < 225 || c.blue() < 225) {
                            ++dark;
                        }
                    }
                }
                return dark;
            };

            // 4a. Without drop shadow: zero TextDropShadow objects instantiated & white text disappears into pure white background
            QCOMPARE(preview->findChild<QObject*>(QStringLiteral("mainTextShadow")), nullptr);
            QImage noShadowImg;
            renderFrame(noShadowImg);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
            renderFrame(noShadowImg);
            QVERIFY(!noShadowImg.isNull());
            QCOMPARE(countDarkPixels(noShadowImg), 0);

            // 4b. With 2-pass separable blurred drop shadow enabled: both RHI shaders compile cleanly and render dark shadow halo
            whiteBgProps[QStringLiteral("shadowEnabled")] = true;
            preview->setProperty("sharedLayoutProps", whiteBgProps);
            QImage blurredShadowImg;
            renderFrame(blurredShadowImg);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
            renderFrame(blurredShadowImg);
            QVERIFY(preview->findChild<QObject*>(QStringLiteral("mainTextShadow")) != nullptr);
            QObject* horizFx = preview->findChild<QObject*>(QStringLiteral("dropShadowHorizShaderEffect"));
            QObject* shaderFx = preview->findChild<QObject*>(QStringLiteral("dropShadowShaderEffect"));
            QVERIFY(horizFx != nullptr);
            QVERIFY(shaderFx != nullptr);
            QVERIFY2(horizFx->property("status").toInt() == 0,
                     qPrintable(QStringLiteral("drop_shadow_h.frag shader error: %1").arg(horizFx->property("log").toString())));
            QVERIFY2(shaderFx->property("status").toInt() == 0,
                     qPrintable(QStringLiteral("drop_shadow.frag shader error: %1").arg(shaderFx->property("log").toString())));
            const int blurredDarkCount = countDarkPixels(blurredShadowImg);
            QVERIFY2(blurredDarkCount > 200,
                     qPrintable(QStringLiteral("Expected visible blurred drop shadow pixels on white background, got %1").arg(blurredDarkCount)));

            // 4c. Hard drop shadow (blur == 0) fast path also renders crisp dark shadow pixels with zero FBO shader active
            whiteBgProps[QStringLiteral("shadowBlur")] = 0;
            preview->setProperty("sharedLayoutProps", whiteBgProps);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QImage hardShadowImg;
            renderFrame(hardShadowImg);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            renderFrame(hardShadowImg);
            QCOMPARE(preview->findChild<QObject*>(QStringLiteral("dropShadowShaderEffect")), nullptr);
            const int hardDarkCount = countDarkPixels(hardShadowImg);
            QVERIFY2(hardDarkCount > 100,
                     qPrintable(QStringLiteral("Expected visible hard drop shadow pixels on white background, got %1").arg(hardDarkCount)));

            // 4d. Transparent broadcast overlay (#00000000): preserves 0-alpha background & exact premultiplied black shadow halo
            QVariantMap overlayProps = whiteBgProps;
            overlayProps[QStringLiteral("backgroundColor")] = QStringLiteral("#00000000");
            overlayProps[QStringLiteral("shadowBlur")] = 10;
            preview->setProperty("sharedLayoutProps", overlayProps);
            QImage overlayImg;
            renderFrame(overlayImg);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
            renderFrame(overlayImg);
            QVERIFY(!overlayImg.isNull());
            // Corner pixel stays 100% transparent
            QCOMPARE(overlayImg.pixelColor(0, 0).alpha(), 0);
            int translucentBlackShadowPixels = 0;
            int opaqueWhiteGlyphPixels = 0;
            for (int y = 0; y < overlayImg.height(); ++y) {
                for (int x = 0; x < overlayImg.width(); ++x) {
                    const QRgb px = overlayImg.pixel(x, y); // Format_RGBA8888_Premultiplied -> QRgb ARGB premul
                    const int a = qAlpha(px);
                    const int r = qRed(px);
                    const int g = qGreen(px);
                    const int b = qBlue(px);
                    if (a > 20 && a < 220 && r == 0 && g == 0 && b == 0) {
                        ++translucentBlackShadowPixels;
                    } else if (a == 255 && r > 250 && g > 250 && b > 250) {
                        ++opaqueWhiteGlyphPixels;
                    }
                }
            }
            QVERIFY2(translucentBlackShadowPixels > 100,
                     qPrintable(QStringLiteral("Expected premultiplied translucent black shadow halo pixels on transparent overlay, got %1")
                                    .arg(translucentBlackShadowPixels)));
            QVERIFY2(opaqueWhiteGlyphPixels > 50,
                     qPrintable(QStringLiteral("Expected crisp opaque white foreground glyph pixels, got %1")
                                    .arg(opaqueWhiteGlyphPixels)));
        }
    }

    void testMacApplicationQuitInterception() {
        QQmlEngine engine;
        QQmlComponent comp(&engine);
        comp.setData(QByteArrayLiteral(R"(
            import QtQuick
            import QtQuick.Window
            Window {
                width: 320
                height: 200
                visible: true
                property bool forceQuit: false
                property int quitDialogOpenCount: 0
                onClosing: function(close_event) {
                    if (!forceQuit) {
                        close_event.accepted = false
                        quitDialogOpenCount += 1
                    }
                }
            }
        )"), QUrl());
        QVERIFY2(comp.isReady(), qPrintable(comp.errorString()));
        std::unique_ptr<QObject> rootObj(comp.create());
        auto* win = qobject_cast<QQuickWindow*>(rootObj.get());
        QVERIFY(win != nullptr);
        QVERIFY(QTest::qWaitForWindowExposed(win));

        QuitEventFilter filter(win);
        QCoreApplication::instance()->installEventFilter(&filter);
        QSignalSpy aboutToQuitSpy(QCoreApplication::instance(), &QCoreApplication::aboutToQuit);

#if defined(Q_OS_MACOS)
        // Invoke the REAL Cocoa [QCocoaApplicationDelegate applicationShouldTerminate:NSApp] path triggered by Cmd+Q!
        id nsApp = reinterpret_cast<id(*)(id, SEL)>(objc_msgSend)(
            reinterpret_cast<id>(objc_getClass("NSApplication")),
            sel_registerName("sharedApplication"));
        id delegate = reinterpret_cast<id(*)(id, SEL)>(objc_msgSend)(
            nsApp, sel_registerName("delegate"));
        QVERIFY(delegate != nullptr);

        // Invoke the REAL Cocoa [NSApp terminate:nil] inside a live QEventLoop (exact path executed by macOS Cmd+Q)!
        bool survivedTerminate = false;
        QEventLoop loop;
        QTimer::singleShot(0, &loop, [&]() {
            reinterpret_cast<void(*)(id, SEL, id)>(objc_msgSend)(
                nsApp, sel_registerName("terminate:"), nullptr);
            survivedTerminate = true;
            loop.quit();
        });
        loop.exec();
        QVERIFY(survivedTerminate);
#else
        QEvent quitEvent(QEvent::Quit);
        QCoreApplication::sendEvent(QCoreApplication::instance(), &quitEvent);
        QVERIFY(!quitEvent.isAccepted());
#endif

        // Window must remain open, QCoreApplication must NOT have entered quit/aboutToQuit,
        // and QML onClosing must have fired to open the confirmation dialog!
        QCOMPARE(aboutToQuitSpy.count(), 0);
        QVERIFY(win->isVisible());
        QCOMPARE(win->property("quitDialogOpenCount").toInt(), 1);
    }

    void testLinuxNativePerformanceOptimizations() {
        // 1. MediaImageProvider normalizes images to QRhi-native 32-bit RGBA layouts on background worker threads
        //    so Qt Quick's 60/120 Hz QSGRenderThread never stalls swizzling BGRA or premultiplying alpha.
        {
            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());

            MediaImageProvider provider;

            QImage opaqueSrc(200, 100, QImage::Format_RGB32);
            opaqueSrc.fill(QColor(220, 60, 40));
            const QString opaquePath = tempDir.filePath(QStringLiteral("rhi_opaque.jpg"));
            QVERIFY(opaqueSrc.save(opaquePath, "JPEG", 95));

            QSize outSz;
            const QImage opaqueDecoded = provider.requestImage(
                QString::fromLatin1(QUrl::toPercentEncoding(opaquePath)), &outSz, QSize(100, 50));
            QCOMPARE(opaqueDecoded.size(), QSize(100, 50));
            QCOMPARE(opaqueDecoded.format(), QImage::Format_RGBX8888);

            QImage alphaSrc(200, 100, QImage::Format_ARGB32);
            alphaSrc.fill(QColor(0, 200, 100, 128));
            const QString alphaPath = tempDir.filePath(QStringLiteral("rhi_translucent.png"));
            QVERIFY(alphaSrc.save(alphaPath, "PNG"));

            const QImage alphaDecoded = provider.requestImage(
                QString::fromLatin1(QUrl::toPercentEncoding(alphaPath)), &outSz, QSize(100, 50));
            QCOMPARE(alphaDecoded.size(), QSize(100, 50));
            QCOMPARE(alphaDecoded.format(), QImage::Format_RGBA8888_Premultiplied);
            QVERIFY(alphaDecoded.pixelColor(10, 10).alpha() >= 126 && alphaDecoded.pixelColor(10, 10).alpha() <= 130);
        }

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        // 2. PipeWireFrameSink reports hasActiveConsumer() == false while no PipeWire receiver is streaming
        //    (allowing VirtualDisplayOutput to skip per-frame GPU glReadPixels stalls when OBS isn't connected).
        {
            auto sink = VirtualDisplayOutput::createPlatformSink();
            QVERIFY(sink != nullptr);
            bool callbackWired = false;
            sink->setConsumerStateCallback([&](bool) { callbackWired = true; });
            Q_UNUSED(callbackWired);
            QVERIFY(sink->initialize(QStringLiteral("PerfAuditStream"), 320, 180));
            QVERIFY(sink->isActive());
            QTest::qWait(100);
            QCOMPARE(sink->hasActiveConsumer(), false);
            sink->shutdown();
            QVERIFY(!sink->isActive());
        }
#endif

        // 3. Verify startup O(1) font check, opaque default compositor surfaces, and Wayland direct-scanout setup
        {
            QFile mainFile(QString(QT_TESTCASE_SOURCEDIR) + "/src/main.cpp");
            QVERIFY(mainFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString mainSrc = QString::fromUtf8(mainFile.readAll());
            QVERIFY(mainSrc.contains(QStringLiteral("QQuickWindow::setDefaultAlphaBuffer(false)")));
            QVERIFY(mainSrc.contains(QStringLiteral("QFontDatabase::hasFamily(QStringLiteral(\"Inter\"))")));
            QVERIFY(!mainSrc.contains(QStringLiteral("QFontDatabase::families().contains")));

            QFile deFile(QString(QT_TESTCASE_SOURCEDIR) + "/src/DisplayEngine.cpp");
            QVERIFY(deFile.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString deSrc = QString::fromUtf8(deFile.readAll());
            QVERIFY(deSrc.contains(QStringLiteral("useFullscreenHardwareScanout")));
            QVERIFY(deSrc.contains(QStringLiteral("const bool needWatchdog = m_running && m_hidePointer && m_cursorOverridden")));
        }

        // 4. Verify still-image Cast MP4 encoding emits zero B-frames (no `ctts` reorder atom, zero negative PTS
        //    packet duration warnings) and places `+faststart` `moov` header ahead of `mdat` when ffmpeg is available.
        if (!QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());
            QImage testStill(1280, 720, QImage::Format_RGB32);
            testStill.fill(QColor(35, 95, 165));
            const QString stillPath = tempDir.filePath(QStringLiteral("bf0_faststart_check.jpg"));
            QVERIFY(testStill.save(stillPath, "JPEG", 92));

            const QList<QByteArray> chunks = StageProtocol::buildMediaChunkPayloads(
                QStringLiteral("bf0_faststart_check.jpg"), stillPath, 1920, false);
            QVERIFY(!chunks.isEmpty());
            QByteArray rawMp4;
            for (const QByteArray& chunkJson : chunks) {
                const QJsonObject obj = QJsonDocument::fromJson(chunkJson).object();
                QCOMPARE(obj.value(QStringLiteral("mimeType")).toString(), QStringLiteral("video/mp4"));
                rawMp4.append(QByteArray::fromBase64(obj.value(QStringLiteral("data")).toString().toLatin1()));
            }
            const qsizetype moovPos = rawMp4.indexOf(QByteArrayLiteral("moov"));
            const qsizetype mvexPos = rawMp4.indexOf(QByteArrayLiteral("mvex"));
            const qsizetype moofPos = rawMp4.indexOf(QByteArrayLiteral("moof"));
            const qsizetype mdatPos = rawMp4.indexOf(QByteArrayLiteral("mdat"));
            QVERIFY(moovPos > 0 && mvexPos > moovPos && moofPos > moovPos && mdatPos > moofPos);
            QCOMPARE(rawMp4.indexOf(QByteArrayLiteral("ctts")), qsizetype(-1));
            QCOMPARE(rawMp4.indexOf(QByteArrayLiteral("mfra")), qsizetype(-1));
            QVERIFY2(rawMp4.indexOf(QByteArrayLiteral("FOHPREV1")) > mdatPos,
                     "Expected trailing FOHPREV1 Plane-0 JPEG bridge box after mdat on Cast still MP4");
        }
    }

    void testAuditObsSdiAndChromecastPerformanceFixes() {
        // 1. F-01 + F-08 + Blackmagic SDI Readiness:
        //    Custom BGRA8 IVirtualFrameSink renders alpha == 0 (transparent) when layout is Disabled/blank,
        //    stays idle (0 Hz timer) while hasActiveConsumer() == false, and wakes immediately on consumer connect.
        {
            class MockSdiSink final : public IVirtualFrameSink {
            public:
                bool active = false;
                bool consumerConnected = false;
                int submittedCount = 0;
                QImage lastSubmitted;
                std::function<void(bool)> consumerCb;

                PreferredPixelFormat preferredPixelFormat() const override {
                    return PreferredPixelFormat::BGRA8;
                }
                bool requiresCpuReadback() const override { return true; }
                bool hasActiveConsumer() const override { return consumerConnected; }
                void setConsumerStateCallback(std::function<void(bool)> cb) override {
                    consumerCb = std::move(cb);
                }
                bool initialize(const QString&, int, int) override {
                    active = true;
                    return true;
                }
                void submitFrame(QRhi*, QRhiTexture*, const QImage& rgbaImage) override {
                    ++submittedCount;
                    lastSubmitted = rgbaImage;
                }
                void shutdown() override { active = false; }
                bool isActive() const override { return active; }
                QString backendDescription() const override { return QStringLiteral("Mock DeckLink SDI BGRA8"); }
            };

            QQmlEngine qmlEngine;
            qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider);
            AppContext appCtx(&qmlEngine);
            qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
            qmlRegisterType(QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"),
                            "fohmedia", 0, 5, "SlidePreview");
            qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
            qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

            // Verify LiveOutputWindow.qml color binding directly (works even on headless -platform offscreen without RHI)
            {
                QQmlComponent liveComp(&qmlEngine, QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/LiveOutputWindow.qml"));
                QVERIFY2(!liveComp.isError(), qPrintable(liveComp.errorString()));
                std::unique_ptr<QQuickItem> liveRoot(qobject_cast<QQuickItem*>(liveComp.create(qmlEngine.rootContext())));
                QVERIFY(liveRoot != nullptr);
                liveRoot->setProperty("layoutName", QStringLiteral("Disabled"));
                QCOMPARE(liveRoot->property("transparentWhenBlank").toBool(), false);
                QCOMPARE(liveRoot->property("color").value<QColor>().alpha(), 255);
                liveRoot->setProperty("transparentWhenBlank", true);
                QCOMPARE(liveRoot->property("color").value<QColor>().alpha(), 0);
            }

            QQuickRenderControl probeRc;
            QQuickWindow probeWin(&probeRc);
            if (probeRc.initialize()) {
                auto sdiSink = std::make_unique<MockSdiSink>();
                MockSdiSink* rawSink = sdiSink.get();
                VirtualDisplayOutput vdo(&qmlEngine, QStringLiteral("SDI Key+Fill"), 320, 180, false, std::move(sdiSink));
                QVERIFY(vdo.start());
                QVERIFY(vdo.rootObject() != nullptr);
                QCOMPARE(vdo.rootObject()->property("transparentWhenBlank").toBool(), true);

                // Blank / Disabled output on Virtual/SDI display MUST output pure transparent alpha == 0 (not opaque black)
                vdo.rootObject()->setProperty("layoutName", QStringLiteral("Disabled"));
                QMetaObject::invokeMethod(vdo.rootObject(), "checkTransition", Qt::DirectConnection);
                rawSink->consumerConnected = true;
                vdo.renderNextFrame(true);
                QVERIFY(!rawSink->lastSubmitted.isNull());
                QCOMPARE(rawSink->lastSubmitted.size(), QSize(320, 180));
                QCOMPARE(rawSink->lastSubmitted.pixelColor(0, 0).alpha(), 0);
                QCOMPARE(rawSink->lastSubmitted.pixelColor(160, 90).alpha(), 0);

                // Disconnect consumer: timer must stop and remain unarmed on scene changes, then wake on consumer callback
                rawSink->consumerConnected = false;
                if (rawSink->consumerCb) {
                    rawSink->consumerCb(false);
                }
                QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
                const int countBeforeIdle = rawSink->submittedCount;
                QMetaObject::invokeMethod(&vdo, "onSceneChanged", Qt::DirectConnection);
                QVERIFY(!vdo.isFrameTimerActive());
                QCOMPARE(rawSink->submittedCount, countBeforeIdle);

                rawSink->consumerConnected = true;
                if (rawSink->consumerCb) {
                    rawSink->consumerCb(true);
                }
                QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
                QVERIFY(rawSink->submittedCount > countBeforeIdle);
                vdo.stop();
            }
        }

        // 2. F-05: Layout-driven deck background suppression (`allowDeckBackground == false` on StageDefault / Confidence)
        //    ensures screens named "Backstage" or "PGR" using StageDefault never leak Audience background videos.
        {
            QJsonObject legacyStageJson;
            legacyStageJson[QStringLiteral("name")] = QStringLiteral("StageDefault");
            const SlideLayout legacyStage = SlideLayout::fromJson(legacyStageJson);
            QCOMPARE(legacyStage.allowDeckBackground, false);

            QJsonObject legacyAudJson;
            legacyAudJson[QStringLiteral("name")] = QStringLiteral("Default");
            const SlideLayout legacyAud = SlideLayout::fromJson(legacyAudJson);
            QCOMPARE(legacyAud.allowDeckBackground, true);

            SlideLayout customConf;
            customConf.name = QStringLiteral("BackstageConfidence");
            customConf.allowDeckBackground = false;
            const SlideLayout roundTripped = SlideLayout::fromJson(customConf.toJson());
            QCOMPARE(roundTripped.allowDeckBackground, false);

            Library::ensureDirectories();
            // Ensure StageDefault.fohl on disk carries allowDeckBackground == false
            {
                const QString stagePath = QDir(Library::layoutsDir()).filePath(QStringLiteral("StageDefault.fohl"));
                SlideLayout stLayout = ShowSerializer::loadLayoutFile(stagePath);
                stLayout.name = QStringLiteral("StageDefault");
                stLayout.allowDeckBackground = false;
                QVERIFY(ShowSerializer::saveLayoutToFile(stLayout, stagePath));
                Library::invalidateLayoutCache(QStringLiteral("StageDefault.fohl"));
            }

            Show testShow(QStringLiteral("Backstage Suppress Show"));
            SlideDeck* deck = new SlideDeck(&testShow);
            deck->setName(QStringLiteral("Motion Song"));
            deck->setGlobalBackgroundMedia(QStringLiteral("audience_loop.mp4"));
            SlideData s0;
            s0.componentName = QStringLiteral("Verse 1");
            s0.lines = {QStringLiteral("Line One")};
            s0.layouts.insert(QStringLiteral("Audience"), QStringLiteral("Default.fohl"));
            s0.layouts.insert(QStringLiteral("Backstage"), QStringLiteral("StageDefault.fohl"));
            QMap<QString, QList<SlideData>> comps;
            comps.insert(QStringLiteral("Verse 1"), {s0});
            deck->setComponents(comps);
            deck->setComponentOrder({QStringLiteral("Verse 1")});
            testShow.addDeck(deck);
            testShow.setDeckLayoutForScreen(0, QStringLiteral("Audience"), QStringLiteral("Default"));
            testShow.setDeckLayoutForScreen(0, QStringLiteral("Backstage"), QStringLiteral("StageDefault"));

            ShowViewModel showVm(&testShow);
            showVm.setActiveIndex(0);
            ScreenModel screenModel;
            ScreenConfig audCfg;
            audCfg.name = QStringLiteral("Audience");
            audCfg.hardwareDisplayIndex = ScreenConfig::DisabledDisplay;
            ScreenConfig backCfg;
            backCfg.name = QStringLiteral("Backstage");
            backCfg.hardwareDisplayIndex = ScreenConfig::DisabledDisplay;
            screenModel.setScreens({audCfg, backCfg});

            DisplayOptions opts;
            opts.audienceDelayMs = 0;
            DisplayEngine engine(opts);
            engine.setScreenModel(&screenModel);
            engine.setShowViewModel(&showVm);
            engine.setSlidesContent({s0});
            engine.setGlobalBackgroundMedia(QStringLiteral("audience_loop.mp4"));

            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Audience")).value(QStringLiteral("globalBackgroundMedia")).toString(),
                     QStringLiteral("audience_loop.mp4"));
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Backstage")).value(QStringLiteral("globalBackgroundMedia")).toString(),
                     QString());
            engine.setScreenLocked(QStringLiteral("Backstage"), true);
            QCOMPARE(engine.screenEffectivePreviewState(QStringLiteral("Backstage")).value(QStringLiteral("globalBackgroundMedia")).toString(),
                     QString());
            engine.setScreenLocked(QStringLiteral("Backstage"), false);
        }

        // 3. F-07: Sub-pixel UI thumbnail drop-shadow culling (zero 3-FBO shader chain at 220x124 slide-card scale)
        {
            QQmlEngine qmlEngine;
            qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider);
            AppContext appCtx(&qmlEngine);
            qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
            qmlRegisterType(QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"),
                            "fohmedia", 0, 5, "SlidePreview");
            qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
            qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

            QQmlComponent comp(&qmlEngine, QUrl::fromLocalFile(QString(QT_TESTCASE_SOURCEDIR) + "/qml/SlidePreview.qml"));
            QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
            std::unique_ptr<QQuickItem> cardPreview(qobject_cast<QQuickItem*>(comp.create(qmlEngine.rootContext())));
            QVERIFY(cardPreview != nullptr);
            cardPreview->setWidth(220);
            cardPreview->setHeight(124);
            cardPreview->setProperty("visible", true);
            cardPreview->setProperty("renderText", true);
            cardPreview->setProperty("slideText", QStringLiteral("Thumbnail Card"));

            QVariantMap cardProps;
            cardProps[QStringLiteral("width")] = 1920;
            cardProps[QStringLiteral("height")] = 1080;
            cardProps[QStringLiteral("hasMainText")] = true;
            cardProps[QStringLiteral("textBoundsX")] = 100;
            cardProps[QStringLiteral("textBoundsY")] = 100;
            cardProps[QStringLiteral("textBoundsWidth")] = 1720;
            cardProps[QStringLiteral("textBoundsHeight")] = 880;
            cardProps[QStringLiteral("shadowEnabled")] = true;
            cardProps[QStringLiteral("shadowColor")] = QStringLiteral("#c8000000");
            cardProps[QStringLiteral("shadowBlur")] = 8;
            cardPreview->setProperty("sharedLayoutProps", cardProps);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);

            QObject* shadowItem = cardPreview->findChild<QObject*>(QStringLiteral("mainTextShadow"));
            QVERIFY(shadowItem != nullptr);
            QCOMPARE(shadowItem->property("useSubpixelHardFallback").toBool(), true);
            QCOMPARE(cardPreview->findChild<QObject*>(QStringLiteral("dropShadowShaderEffect")), nullptr);
        }

        // 4. F-04 + F-09: ISO-BMFF `avcC` 8-bit level validation & zero-readAll disk-backed chunk streaming
        {
            QTemporaryDir tempDir;
            QVERIFY(tempDir.isValid());

            auto writeSyntheticMp4 = [&](const QString& name, const QByteArray& codecFourcc, uint8_t profileIdc, uint8_t levelIdc, int padBytes) -> QString {
                const QString p = tempDir.filePath(name);
                QFile f(p);
                if (!f.open(QIODevice::WriteOnly)) return {};
                // 24-byte ftyp box
                f.write(QByteArrayLiteral("\x00\x00\x00\x18""ftypmp42\x00\x00\x00\x00mp42isom"));
                // Optional large free box (>64 KB) BEFORE moov to prove top-level ISO-BMFF box seeking works!
                if (padBytes > 0) {
                    const quint32 freeSz = static_cast<quint32>(8 + padBytes);
                    const char freeHdr[8] = {
                        static_cast<char>((freeSz >> 24) & 0xff),
                        static_cast<char>((freeSz >> 16) & 0xff),
                        static_cast<char>((freeSz >> 8) & 0xff),
                        static_cast<char>(freeSz & 0xff),
                        'f', 'r', 'e', 'e'
                    };
                    f.write(freeHdr, 8);
                    f.write(QByteArray(padBytes, '\0'));
                }
                // 19-byte codec config box inside a 27-byte moov box
                QByteArray codecBox(19, '\0');
                codecBox[0] = 0; codecBox[1] = 0; codecBox[2] = 0; codecBox[3] = 19;
                codecBox.replace(4, 4, codecFourcc.leftJustified(4, ' ', true));
                codecBox[8]  = 1; // configurationVersion = 1
                codecBox[9]  = static_cast<char>(profileIdc);
                codecBox[10] = 0;
                codecBox[11] = static_cast<char>(levelIdc);

                const quint32 moovSz = static_cast<quint32>(8 + codecBox.size());
                const char moovHdr[8] = {
                    static_cast<char>((moovSz >> 24) & 0xff),
                    static_cast<char>((moovSz >> 16) & 0xff),
                    static_cast<char>((moovSz >> 8) & 0xff),
                    static_cast<char>(moovSz & 0xff),
                    'm', 'o', 'o', 'v'
                };
                f.write(moovHdr, 8);
                f.write(codecBox);
                f.close();
                return p;
            };

            // 8-bit High Profile (100), Level 5.1 (51), with 96 KB box ahead of moov -> MUST pass!
            const QString valid8BitL51 = writeSyntheticMp4(QStringLiteral("valid_h264_l51.mp4"), QByteArrayLiteral("avcC"), 100, 51, 96 * 1024);
            QCOMPARE(StageProtocol::isCastCompatibleAvcMp4(valid8BitL51, 52), true);

            // 8-bit High Profile (100), Level 6.0 (60) -> MUST reject for transcode!
            const QString highLevel60 = writeSyntheticMp4(QStringLiteral("invalid_h264_l60.mp4"), QByteArrayLiteral("avcC"), 100, 60, 0);
            QCOMPARE(StageProtocol::isCastCompatibleAvcMp4(highLevel60, 52), false);

            // 10-bit High 10 Profile (110), Level 5.1 (51) -> MUST reject for 8-bit transcode!
            const QString tenBitH264 = writeSyntheticMp4(QStringLiteral("invalid_h264_10bit.mp4"), QByteArrayLiteral("avcC"), 110, 51, 0);
            QCOMPARE(StageProtocol::isCastCompatibleAvcMp4(tenBitH264, 52), false);

            // HEVC (`hvcC`, no `avcC`) inside `.mp4` -> MUST reject for H.264 transcode!
            const QString hevcInMp4 = writeSyntheticMp4(QStringLiteral("hevc_in_mp4.mp4"), QByteArrayLiteral("hvcC"), 1, 51, 0);
            QCOMPARE(StageProtocol::isCastCompatibleAvcMp4(hevcInMp4, 52), false);

            // Verify prepareCastMediaSource streams `valid8BitL51` directly from disk with 0 in-memory file copy
            const StageProtocol::PreparedCastMedia prepared =
                StageProtocol::prepareCastMediaSource(QStringLiteral("valid_h264_l51.mp4"), valid8BitL51, 3840, false);
            QVERIFY(prepared.isValid());
            QCOMPARE(prepared.isDiskBacked(), true);
            QVERIFY(prepared.inMemoryBytes.isEmpty());
            QVERIFY(prepared.totalChunks >= 3);

            QByteArray reassembled;
            QFile streamFile;
            for (int i = 0; i < prepared.totalChunks; ++i) {
                const QByteArray chunkJson = prepared.buildChunkPayload(i, &streamFile);
                QVERIFY(!chunkJson.isEmpty());
                const QJsonObject obj = QJsonDocument::fromJson(chunkJson).object();
                QCOMPARE(obj.value(QStringLiteral("chunkIndex")).toInt(-1), i);
                QCOMPARE(obj.value(QStringLiteral("totalChunks")).toInt(-1), prepared.totalChunks);
                reassembled.append(QByteArray::fromBase64(obj.value(QStringLiteral("data")).toString().toLatin1()));
            }
            QFile orig(valid8BitL51);
            QVERIFY(orig.open(QIODevice::ReadOnly));
            QCOMPARE(reassembled, orig.readAll());
        }
    }

    void testPipeWireObsVirtualDisplayEndToEndLoopback() {
#if !defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
        QSKIP("Linux PipeWire OBS loopback test applies only to Linux desktop");
#else
        QQuickWindow::setDefaultAlphaBuffer(false);

        QQuickRenderControl probeRc;
        QQuickWindow probeWin(&probeRc);
        if (!probeRc.initialize()) {
            QSKIP("Headless QQuickRenderControl RHI backend unavailable in this environment");
        }

        pw_init(nullptr, nullptr);
        // Probe whether a live PipeWire daemon socket is reachable in this test session
        {
            pw_thread_loop* probeLoop = pw_thread_loop_new("pw-probe", nullptr);
            QVERIFY(probeLoop != nullptr);
            pw_context* probeCtx = pw_context_new(pw_thread_loop_get_loop(probeLoop), nullptr, 0);
            pw_thread_loop_start(probeLoop);
            pw_thread_loop_lock(probeLoop);
            pw_core* probeCore = probeCtx ? pw_context_connect(probeCtx, nullptr, 0) : nullptr;
            const bool hasDaemon = (probeCore != nullptr);
            if (probeCore) pw_core_disconnect(probeCore);
            pw_thread_loop_unlock(probeLoop);
            pw_thread_loop_stop(probeLoop);
            if (probeCtx) pw_context_destroy(probeCtx);
            pw_thread_loop_destroy(probeLoop);
            if (!hasDaemon) {
                QSKIP("No live PipeWire daemon reachable in this sandbox/headless session");
            }
        }

        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        Library::ensureDirectories();

        // Create a 3840x2160 ImageDefault-like layout and a bright blue lyrics layout on disk
        const QString blueLayoutName = QStringLiteral("__TestObsBlue_%1").arg(QDateTime::currentMSecsSinceEpoch());
        const QString imgLayoutName  = QStringLiteral("__TestObsImg4K_%1").arg(QDateTime::currentMSecsSinceEpoch());
        const QString ovlLayoutName  = QStringLiteral("__TestObsAlpha_%1").arg(QDateTime::currentMSecsSinceEpoch());
        const QString blueLayoutPath = QDir(Library::layoutsDir()).filePath(blueLayoutName + QStringLiteral(".fohl"));
        const QString imgLayoutPath  = QDir(Library::layoutsDir()).filePath(imgLayoutName  + QStringLiteral(".fohl"));
        const QString ovlLayoutPath  = QDir(Library::layoutsDir()).filePath(ovlLayoutName  + QStringLiteral(".fohl"));

        const auto layoutCleanup = qScopeGuard([&]() {
            QFile::remove(blueLayoutPath);
            QFile::remove(imgLayoutPath);
            QFile::remove(ovlLayoutPath);
            Library::invalidateLayoutCache(blueLayoutName);
            Library::invalidateLayoutCache(imgLayoutName);
            Library::invalidateLayoutCache(ovlLayoutName);
        });

        {
            SlideLayout blueL;
            blueL.name = blueLayoutName;
            blueL.width = 1920;
            blueL.height = 1080;
            blueL.backgroundColor = QColor(0x10, 0x40, 0xDD, 0xFF);
            blueL.hasMainText = true;
            blueL.textBounds = QRect(100, 100, 1720, 880);
            blueL.fontColor = QColor(Qt::white);
            blueL.fontSize = 96;
            QVERIFY(ShowSerializer::saveLayoutToFile(blueL, blueLayoutPath));

            SlideLayout imgL;
            imgL.name = imgLayoutName;
            imgL.width = 3840;
            imgL.height = 2160;
            imgL.backgroundColor = QColor(0x00, 0x00, 0x00, 0xFF);
            imgL.hasMainText = false;
            imgL.hasSlideImage = true;
            imgL.slideImageBounds = QRect(0, 0, 3840, 2160);
            imgL.slideImageFitMode = QStringLiteral("fit");
            QVERIFY(ShowSerializer::saveLayoutToFile(imgL, imgLayoutPath));

            SlideLayout ovlL;
            ovlL.name = ovlLayoutName;
            ovlL.width = 1920;
            ovlL.height = 1080;
            ovlL.backgroundColor = QColor(0, 0, 0, 0); // Transparent key/alpha overlay
            ovlL.hasMainText = true;
            ovlL.textBounds = QRect(200, 750, 1520, 250);
            ovlL.fontColor = QColor(0xFF, 0xEE, 0x22, 0xFF);
            ovlL.fontSize = 96;
            QVERIFY(ShowSerializer::saveLayoutToFile(ovlL, ovlLayoutPath));
        }

        // Save a 1920x1080 turquoise boat-like test image on disk (loaded asynchronously via MediaImageProvider)
        const QString photoPath = tempDir.filePath(QStringLiteral("lake_boat.png"));
        {
            QImage img(1920, 1080, QImage::Format_RGBA8888);
            img.fill(QColor(0x18, 0x9A, 0xC4, 0xFF)); // Bright turquoise lake color
            QVERIFY(img.save(photoPath, "PNG"));
        }

        QQmlEngine qmlEngine;
        qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider);
        AppContext appCtx(&qmlEngine);
        qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
        qmlRegisterType(QUrl("qrc:/fohmedia/qml/SlidePreview.qml"), "fohmedia", 0, 5, "SlidePreview");
        qmlRegisterType(QUrl("qrc:/fohmedia/qml/TextDropShadow.qml"), "fohmedia", 0, 5, "TextDropShadow");
        qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
        qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

        // Keep an active visible top-level QQuickWindow alive (mirrors Main.qml on Wayland EGL)
        QQuickWindow studioWin;
        studioWin.setGeometry(20, 20, 320, 200);
        studioWin.setColor(QColor(35, 35, 35));
        studioWin.show();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 30);

        // Configure Show with Slide 0 = Blue Lyrics, Slide 1 = 4K ImageDefault Photo, Slide 2 = Transparent Alpha Overlay
        appCtx.showModel()->newShow(QStringLiteral("OBS Loopback Show"));
        Show* show = appCtx.showModel()->activeShow();
        QVERIFY(show != nullptr);
        SlideDeck* deck = show->appendDeck(QStringLiteral("OBS Test Deck"));
        SlideData s0;
        s0.componentName = QStringLiteral("Intro");
        s0.lines = {QStringLiteral("AMAZING GRACE")};
        s0.layouts.insert(QStringLiteral("ObsTestAud"), blueLayoutName);
        SlideData s1;
        s1.componentName = QStringLiteral("Images");
        s1.foregroundImage = photoPath;
        s1.layouts.insert(QStringLiteral("ObsTestAud"), imgLayoutName);
        SlideData s2;
        s2.componentName = QStringLiteral("Overlay");
        s2.lines = {QStringLiteral("LOWER THIRD")};
        s2.layouts.insert(QStringLiteral("ObsTestAud"), ovlLayoutName);
        QMap<QString, QList<SlideData>> comps;
        comps.insert(QStringLiteral("Intro"), {s0, s1, s2});
        deck->setComponents(comps);
        deck->setComponentOrder({QStringLiteral("Intro")});
        show->setDeckLayoutForScreen(0, QStringLiteral("ObsTestAud"), blueLayoutName);
        appCtx.showModel()->setActiveIndex(0);

        ScreenConfig audCfg;
        audCfg.name = QStringLiteral("ObsTestAud");
        audCfg.hardwareDisplayIndex = ScreenConfig::VirtualObsDisplay;
        audCfg.width = 1920;
        audCfg.height = 1080;
        appCtx.screenModel()->setScreens({audCfg});

        DisplayEngine* engine = appCtx.displayEngine();
        engine->setSlidesContent({s0, s1, s2});
        engine->jumpToSlide(0);
        engine->start();
        const auto stopGuard = qScopeGuard([&]() { engine->stop(); });

        VirtualDisplayOutput* vOut = engine->virtualOutputForScreen(QStringLiteral("ObsTestAud"));
        QVERIFY(vOut != nullptr);
        QVERIFY(vOut->isRunning());
        QVERIFY(vOut->frameSink() != nullptr);

        // 1. Wait 120 ms BEFORE connecting any OBS consumer: while no consumer is connected,
        //    hasActiveConsumer() MUST remain false (0 Hz idle, no "node.always-process" self-streaming).
        QTest::qWait(120);
        QCOMPARE(vOut->frameSink()->hasActiveConsumer(), false);
        QVERIFY(!vOut->isFrameTimerActive());

        // Helper matching OBS 32.1.0 linux-pipewire.so camera consumer stream
        struct ObsSimConsumer {
            pw_thread_loop* loop = nullptr;
            pw_context* context = nullptr;
            pw_core* core = nullptr;
            pw_registry* registry = nullptr;
            pw_stream* stream = nullptr;
            pw_registry_events regEvents{};
            pw_stream_events streamEvents{};
            spa_hook regListener{};
            spa_hook streamListener{};

            std::atomic<uint32_t> targetNodeId{PW_ID_ANY};
            std::atomic<int> validFrames{0};
            std::atomic<bool> sawError{false};
            QMutex frameMutex;
            QImage latestReceived;

            static void onGlobal(void* data, uint32_t id, uint32_t, const char* type, uint32_t, const spa_dict* props) {
                auto* self = static_cast<ObsSimConsumer*>(data);
                if (!type || std::strcmp(type, PW_TYPE_INTERFACE_Node) != 0 || !props) return;
                const char* name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
                if (name && std::strcmp(name, "fohmedia_virtual_obstestaud") == 0) {
                    self->targetNodeId.store(id);
                }
            }

            static void onStateChanged(void* data, pw_stream_state /*old*/, pw_stream_state state, const char* /*err*/) {
                auto* self = static_cast<ObsSimConsumer*>(data);
                if (state == PW_STREAM_STATE_ERROR) {
                    self->sawError.store(true);
                }
            }

            static void onParamChanged(void* data, uint32_t id, const spa_pod* param) {
                auto* self = static_cast<ObsSimConsumer*>(data);
                if (!param || id != SPA_PARAM_Format) return;
                spa_video_info_raw info{};
                if (spa_format_video_raw_parse(param, &info) < 0) return;

                uint8_t buf[1024];
                spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
                const spa_pod* params[3];
                params[0] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
                    &b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
                    SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header),
                    SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_header))
                ));
                params[1] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
                    &b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
                    SPA_PARAM_META_type, SPA_POD_Id(SPA_META_VideoCrop),
                    SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_region))
                ));
                params[2] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
                    &b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
                    SPA_PARAM_BUFFERS_dataType, SPA_POD_Int(1 << SPA_DATA_MemPtr)
                ));
                pw_stream_update_params(self->stream, params, 3);
            }

            static void onProcess(void* data) {
                auto* self = static_cast<ObsSimConsumer*>(data);
                pw_buffer* b = pw_stream_dequeue_buffer(self->stream);
                if (!b) return;
                // Drain to newest buffer just like OBS 32.1.0 linux-pipewire camera on_process_cb
                while (pw_buffer* newer = pw_stream_dequeue_buffer(self->stream)) {
                    pw_stream_queue_buffer(self->stream, b);
                    b = newer;
                }
                spa_data* d = &b->buffer->datas[0];
                if ((d->chunk->flags & (SPA_CHUNK_FLAG_CORRUPTED | SPA_CHUNK_FLAG_EMPTY)) == 0 &&
                    d->chunk->size >= 1920u * 1080u * 4u && d->data != nullptr) {
                    QImage copy(static_cast<const uchar*>(d->data), 1920, 1080, 1920 * 4,
                                QImage::Format_RGBA8888_Premultiplied);
                    QImage detached = copy.copy();
                    {
                        QMutexLocker locker(&self->frameMutex);
                        self->latestReceived = std::move(detached);
                    }
                    self->validFrames.fetch_add(1);
                }
                pw_stream_queue_buffer(self->stream, b);
            }

            static const spa_pod* buildObsEnumFormat(spa_pod_builder* cb, uint32_t w, uint32_t h, uint32_t fpsNum = 60, uint32_t fpsDen = 1) {
                spa_rectangle rect = SPA_RECTANGLE(w, h);
                spa_fraction fps = SPA_FRACTION(fpsNum, fpsDen);
                return static_cast<const spa_pod*>(spa_pod_builder_add_object(
                    cb, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
                    SPA_FORMAT_mediaType,      SPA_POD_Id(SPA_MEDIA_TYPE_video),
                    SPA_FORMAT_mediaSubtype,   SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
                    SPA_FORMAT_VIDEO_format,   SPA_POD_Id(SPA_VIDEO_FORMAT_RGBA),
                    SPA_FORMAT_VIDEO_size,     SPA_POD_CHOICE_RANGE_Rectangle(&rect, &rect, &rect),
                    SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_RANGE_Fraction(&fps, &fps, &fps)
                ));
            }

            bool startAndConnect(uint32_t reqW = 1920, uint32_t reqH = 1080, bool doObsRenegotiate = true, uint32_t fpsNum = 60, uint32_t fpsDen = 1) {
                loop = pw_thread_loop_new("obs-sim-loop", nullptr);
                context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0);
                pw_thread_loop_start(loop);
                pw_thread_loop_lock(loop);
                core = pw_context_connect(context, nullptr, 0);
                if (!core) {
                    pw_thread_loop_unlock(loop);
                    return false;
                }
                registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
                regEvents.version = PW_VERSION_REGISTRY_EVENTS;
                regEvents.global = &ObsSimConsumer::onGlobal;
                pw_registry_add_listener(registry, &regListener, &regEvents, this);
                pw_thread_loop_unlock(loop);

                QElapsedTimer waitReg;
                waitReg.start();
                while (targetNodeId.load() == PW_ID_ANY && waitReg.elapsed() < 1500) {
                    QTest::qWait(10);
                }
                if (targetNodeId.load() == PW_ID_ANY) return false;

                pw_thread_loop_lock(loop);
                streamEvents.version = PW_VERSION_STREAM_EVENTS;
                streamEvents.state_changed = &ObsSimConsumer::onStateChanged;
                streamEvents.param_changed = &ObsSimConsumer::onParamChanged;
                streamEvents.process = &ObsSimConsumer::onProcess;

                stream = pw_stream_new(
                    core,
                    "OBS PipeWire Camera",
                    pw_properties_new(
                        PW_KEY_MEDIA_TYPE, "Video",
                        PW_KEY_MEDIA_CATEGORY, "Capture",
                        PW_KEY_MEDIA_ROLE, "Camera",
                        nullptr
                    )
                );
                pw_stream_add_listener(stream, &streamListener, &streamEvents, this);

                uint8_t cbuf[512];
                spa_pod_builder cb = SPA_POD_BUILDER_INIT(cbuf, sizeof(cbuf));
                const spa_pod* cparams[1] = { buildObsEnumFormat(&cb, reqW, reqH, fpsNum, fpsDen) };
                int r = pw_stream_connect(
                    stream,
                    PW_DIRECTION_INPUT,
                    targetNodeId.load(),
                    static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_INACTIVE),
                    cparams,
                    1
                );
                pw_stream_set_active(stream, true);
                pw_thread_loop_unlock(loop);

                if (r >= 0 && doObsRenegotiate) {
                    QTest::qWait(2);
                    pw_thread_loop_lock(loop);
                    uint8_t rbuf[512];
                    spa_pod_builder rb = SPA_POD_BUILDER_INIT(rbuf, sizeof(rbuf));
                    const spa_pod* rparams[1] = { buildObsEnumFormat(&rb, reqW, reqH, fpsNum, fpsDen) };
                    pw_stream_update_params(stream, rparams, 1);
                    pw_thread_loop_unlock(loop);
                }
                return r >= 0;
            }

            void setActive(bool active) {
                if (!loop || !stream) return;
                pw_thread_loop_lock(loop);
                pw_stream_set_active(stream, active);
                pw_thread_loop_unlock(loop);
            }

            QImage snapshotFrame() {
                QMutexLocker locker(&frameMutex);
                return latestReceived;
            }

            void stop() {
                if (!loop) return;
                pw_thread_loop_lock(loop);
                if (stream) {
                    spa_hook_remove(&streamListener);
                    pw_stream_disconnect(stream);
                    pw_stream_destroy(stream);
                    stream = nullptr;
                }
                if (registry) {
                    spa_hook_remove(&regListener);
                    pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry));
                    registry = nullptr;
                }
                if (core) {
                    pw_core_disconnect(core);
                    core = nullptr;
                }
                pw_thread_loop_unlock(loop);
                pw_thread_loop_stop(loop);
                if (context) {
                    pw_context_destroy(context);
                    context = nullptr;
                }
                pw_thread_loop_destroy(loop);
                loop = nullptr;
            }

            ~ObsSimConsumer() { stop(); }
        };

        // 2. Regression test for OBS saved-resolution mismatch (-22 "no more input formats"):
        //    An old saved OBS source requesting 1920x640 fails negotiation and disconnects;
        //    PipeWireFrameSink MUST NOT latch in ERROR or fail to wake for subsequent valid 1920x1080 OBS streams.
        {
            ObsSimConsumer badSavedObs;
            if (!badSavedObs.startAndConnect(1920, 640, false)) {
                QSKIP("PipeWire daemon unavailable in this test environment");
            }
            QTRY_VERIFY_WITH_TIMEOUT(badSavedObs.sawError.load(), 1500);
            badSavedObs.stop();
        }
        QTest::qWait(50);
        QCOMPARE(vOut->frameSink()->hasActiveConsumer(), false);

        // 3. Connect real OBS 1920x1080@60 consumer (+ immediate OBS "Renegotiating stream" update_params):
        //    Must receive Slide 0 (#1040DD blue background + white "AMAZING GRACE" lyrics text, NOT black/blank!).
        ObsSimConsumer obs1;
        QVERIFY(obs1.startAndConnect(1920, 1080, true, 60, 1));
        QTRY_COMPARE_WITH_TIMEOUT(vOut->frameSink()->hasActiveConsumer(), true, 1500);

        QImage rxBlue;
        QTRY_VERIFY_WITH_TIMEOUT(([&]() {
            if (obs1.validFrames.load() < 1) return false;
            rxBlue = obs1.snapshotFrame();
            if (rxBlue.isNull()) return false;
            const QColor corner = rxBlue.pixelColor(40, 40);
            return qAbs(corner.red() - 0x10) <= 4 &&
                   qAbs(corner.green() - 0x40) <= 4 &&
                   qAbs(corner.blue() - 0xDD) <= 4 &&
                   corner.alpha() == 255;
        }()), 2000);

        // Verify white lyrics glyphs ("AMAZING GRACE") rendered inside textBounds (100..1820, 100..980)
        int whiteGlyphPixels = 0;
        for (int y = 400; y <= 680; y += 2) {
            for (int x = 300; x <= 1620; x += 2) {
                const QColor c = rxBlue.pixelColor(x, y);
                if (c.red() > 220 && c.green() > 220 && c.blue() > 220) {
                    whiteGlyphPixels++;
                }
            }
        }
        QVERIFY2(whiteGlyphPixels > 80, "Expected visible white lyrics pixels on Slide 0 in OBS PipeWire frame");

        // 4. Switch live to Slide 1 (3840x2160 4K ImageDefault layout scaling async MediaImageProvider photo to 1080p)
        engine->jumpToSlide(1);
        QImage rxPhoto;
        QTRY_VERIFY_WITH_TIMEOUT(([&]() {
            rxPhoto = obs1.snapshotFrame();
            if (rxPhoto.isNull()) return false;
            const QColor center = rxPhoto.pixelColor(960, 540);
            return qAbs(center.red() - 0x18) <= 4 &&
                   qAbs(center.green() - 0x9A) <= 4 &&
                   qAbs(center.blue() - 0xC4) <= 4 &&
                   center.alpha() == 255;
        }()), 2500);

        // 5. Simulate OBS Scene Switch deactivation (pw_stream_set_active(false)) -> reactivation (true)
        obs1.setActive(false);
        QTRY_COMPARE_WITH_TIMEOUT(vOut->frameSink()->hasActiveConsumer(), false, 1500);
        obs1.validFrames.store(0);
        obs1.setActive(true);
        QTRY_COMPARE_WITH_TIMEOUT(vOut->frameSink()->hasActiveConsumer(), true, 1500);
        QTRY_VERIFY_WITH_TIMEOUT(obs1.validFrames.load() >= 2, 1500);

        // 6. Disconnect OBS #1 completely, change slide while disconnected to Slide 2 (transparent key/alpha
        //    lower-third overlay), then connect OBS #2 at 30 FPS (testing broadcast framerate enum choice +
        //    stale-readback protection so OBS #2 gets Slide 2 immediately with alpha==0 background!).
        obs1.stop();
        QTRY_COMPARE_WITH_TIMEOUT(vOut->frameSink()->hasActiveConsumer(), false, 1500);

        engine->jumpToSlide(2);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
        QTest::qWait(60);

        ObsSimConsumer obs2;
        QVERIFY(obs2.startAndConnect(1920, 1080, true, 30, 1));
        QTRY_COMPARE_WITH_TIMEOUT(vOut->frameSink()->hasActiveConsumer(), true, 1500);

        QImage rxOverlay;
        int yellowOverlayPixels = 0;
        QTRY_VERIFY_WITH_TIMEOUT(([&]() {
            if (obs2.validFrames.load() < 1) return false;
            rxOverlay = obs2.snapshotFrame();
            if (rxOverlay.isNull()) return false;
            if (rxOverlay.pixelColor(40, 40).alpha() != 0) return false;
            yellowOverlayPixels = 0;
            for (int y = 760; y <= 980; y += 2) {
                for (int x = 300; x <= 1620; x += 2) {
                    const QColor c = rxOverlay.pixelColor(x, y);
                    if (c.alpha() > 220 && c.red() > 220 && c.green() > 200 && c.blue() < 80) {
                        yellowOverlayPixels++;
                    }
                }
            }
            return yellowOverlayPixels > 60;
        }()), 2500);

        obs2.stop();
        QTRY_COMPARE_WITH_TIMEOUT(vOut->frameSink()->hasActiveConsumer(), false, 1500);
#endif
    }

    void testWebViewVideoStreamingKeepAliveTranscodeAndSync() {
        // 1. SettingsManager::webVideoMaxDim default, clamping, persistence, and SettingsView.qml UI wiring
        {
            SettingsManager sm;
            const int origWebMax = sm.webVideoMaxDim();
            QCOMPARE(origWebMax, 1920);

            int changedCount = 0;
            QObject::connect(&sm, &SettingsManager::webVideoMaxDimChanged, [&]() { ++changedCount; });

            sm.setWebVideoMaxDim(1280);
            QCOMPARE(sm.webVideoMaxDim(), 1280);
            QCOMPARE(changedCount, 1);

            sm.setWebVideoMaxDim(200);
            QCOMPARE(sm.webVideoMaxDim(), 640);
            sm.setWebVideoMaxDim(9999);
            QCOMPARE(sm.webVideoMaxDim(), 3840);

            sm.setWebVideoMaxDim(2560);
            sm.flushPendingSave();
            {
                SettingsManager reloaded;
                reloaded.loadSettings();
                QCOMPARE(reloaded.webVideoMaxDim(), 2560);
            }
            sm.setWebVideoMaxDim(1920);
            sm.flushPendingSave();

            QFile qmlFile(QString(QT_TESTCASE_SOURCEDIR) + QStringLiteral("/qml/SettingsView.qml"));
            QVERIFY(qmlFile.open(QIODevice::ReadOnly));
            const QByteArray qmlSrc = qmlFile.readAll();
            QVERIFY(qmlSrc.contains("Web Video Max Resolution"));
            QVERIFY(qmlSrc.contains("AppContext.settingsManager.webVideoMaxDim = modelData.dim"));
        }

        // 2. Media ID normalization & resolution-aware revision tokens
        const QString mediaDir = Library::mediaDir();
        QDir().mkpath(mediaDir);

        const QString keepAliveImgName = QStringLiteral("__web_ka_stream_test.png");
        const QString keepAliveImgPath = mediaDir + QLatin1Char('/') + keepAliveImgName;
        const QString movClipName = QStringLiteral("__web_transcode_1080p_test.mov");
        const QString movClipPath = mediaDir + QLatin1Char('/') + movClipName;
        const QString bigBinName = QStringLiteral("__web_concurrent_2mb_test.png");
        const QString bigBinPath = mediaDir + QLatin1Char('/') + bigBinName;
        const QString bgLoopName = QStringLiteral("__web_bg_loop_sync_test.mp4");
        const QString bgLoopPath = mediaDir + QLatin1Char('/') + bgLoopName;
        const QString fgClipName = QStringLiteral("__web_fg_clip_sync_test.mp4");
        const QString fgClipPath = mediaDir + QLatin1Char('/') + fgClipName;

        struct CleanupFiles {
            QStringList paths;
            ~CleanupFiles() {
                for (const QString& p : paths) {
                    QFile::remove(p);
                }
            }
        } cleanup{{keepAliveImgPath, movClipPath, bigBinPath, bgLoopPath, fgClipPath}};

        QImage testImg(64, 64, QImage::Format_RGBA8888);
        testImg.fill(QColor(0x20, 0x80, 0xE0, 0xFF));
        QVERIFY(testImg.save(keepAliveImgPath, "PNG"));

        QByteArray dummyMp4Bytes(4096, '\0');
        for (int i = 0; i < dummyMp4Bytes.size(); ++i) {
            dummyMp4Bytes[i] = static_cast<char>((i * 37 + 13) & 0xFF);
        }
        {
            QFile f1(bgLoopPath);
            QVERIFY(f1.open(QIODevice::WriteOnly));
            f1.write(dummyMp4Bytes);
            f1.close();
            QFile f2(fgClipPath);
            QVERIFY(f2.open(QIODevice::WriteOnly));
            f2.write(dummyMp4Bytes);
            f2.close();
        }

        QCOMPARE(StageProtocol::normalizeRemoteMediaId(fgClipName), fgClipName);
        QCOMPARE(StageProtocol::normalizeRemoteMediaId(fgClipPath), fgClipName);
        QCOMPARE(StageProtocol::normalizeRemoteMediaId(QUrl::fromLocalFile(fgClipPath).toString()), fgClipName);

        const QString rev1920 = StageProtocol::computeMediaRevisionToken(fgClipName, 1920);
        const QString rev1280 = StageProtocol::computeMediaRevisionToken(fgClipName, 1280);
        QVERIFY(!rev1920.isEmpty());
        QVERIFY(!rev1280.isEmpty());
        QVERIFY(rev1920 != rev1280);
        QVERIFY(rev1920.endsWith(QLatin1String("-1920")));
        QVERIFY(rev1280.endsWith(QLatin1String("-1280")));

        // 3. HTTP/1.1 Keep-Alive sequential Range streaming + `?v=` immutable caching + `If-Range` RFC 9110 fallback
        QFile imgReadFile(keepAliveImgPath);
        QVERIFY(imgReadFile.open(QIODevice::ReadOnly));
        const QByteArray fullImgBytes = imgReadFile.readAll();
        imgReadFile.close();
        QVERIFY(fullImgBytes.size() >= 64);
        const QString imgRev = StageProtocol::computeMediaRevisionToken(keepAliveImgName, 1920);

        WebStageServer server;
        server.setEnabledScreenNames({QStringLiteral("WebConf")});
        QVERIFY(server.start(0));
        const quint16 port = static_cast<quint16>(server.port());
        QVERIFY(port > 0);

        auto readFramedHttpResponse = [](QTcpSocket& sock, QByteArray& rxBuf, QByteArray& outHeaders, QByteArray& outBody, int timeoutMs = 4000) -> bool {
            QElapsedTimer t;
            t.start();
            qsizetype hdrEnd = -1;
            while (t.elapsed() < timeoutMs) {
                hdrEnd = rxBuf.indexOf("\r\n\r\n");
                if (hdrEnd >= 0) break;
                QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
                if (sock.bytesAvailable() > 0) rxBuf.append(sock.readAll());
                else sock.waitForReadyRead(10);
                if (sock.bytesAvailable() > 0) rxBuf.append(sock.readAll());
            }
            if (hdrEnd < 0) return false;
            outHeaders = rxBuf.left(hdrEnd + 4);
            rxBuf.remove(0, hdrEnd + 4);

            qint64 contentLen = 0;
            const QList<QByteArray> lines = outHeaders.split('\n');
            for (const QByteArray& line : lines) {
                const QByteArray trimmed = line.trimmed();
                if (trimmed.toLower().startsWith("content-length:")) {
                    contentLen = trimmed.mid(15).trimmed().toLongLong();
                    break;
                }
            }
            while (rxBuf.size() < contentLen && t.elapsed() < timeoutMs) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
                if (sock.bytesAvailable() > 0) rxBuf.append(sock.readAll());
                else sock.waitForReadyRead(10);
                if (sock.bytesAvailable() > 0) rxBuf.append(sock.readAll());
            }
            if (rxBuf.size() < contentLen) return false;
            outBody = rxBuf.left(static_cast<qsizetype>(contentLen));
            rxBuf.remove(0, static_cast<qsizetype>(contentLen));
            return true;
        };

        {
            QTcpSocket kaSock;
            kaSock.connectToHost(QHostAddress::LocalHost, port);
            QVERIFY(kaSock.waitForConnected(2000));
            QByteArray rxBuf;

            const QList<QPair<int, int>> ranges = {{0, 7}, {8, 23}, {4, 35}};
            for (const auto& r : ranges) {
                const QByteArray req =
                    "GET /media/" + keepAliveImgName.toUtf8() + "?v=" + imgRev.toUtf8() + " HTTP/1.1\r\n"
                    "Host: localhost\r\n"
                    "Connection: keep-alive\r\n"
                    "Range: bytes=" + QByteArray::number(r.first) + "-" + QByteArray::number(r.second) + "\r\n\r\n";
                kaSock.write(req);
                kaSock.flush();

                QByteArray hdrs, body;
                QVERIFY(readFramedHttpResponse(kaSock, rxBuf, hdrs, body));
                QVERIFY2(hdrs.startsWith("HTTP/1.1 206 Partial Content\r\n"), hdrs.constData());
                QVERIFY2(hdrs.toLower().contains("connection: keep-alive\r\n"), hdrs.constData());
                QVERIFY2(hdrs.contains("Cache-Control: private, max-age=86400, immutable\r\n"), hdrs.constData());
                QCOMPARE(body, fullImgBytes.mid(r.first, r.second - r.first + 1));
                QCOMPARE(kaSock.state(), QAbstractSocket::ConnectedState);
            }

            // 4th request on the SAME keep-alive socket with stale If-Range -> must fall back to 200 OK full body
            const QByteArray staleIfRangeReq =
                "GET /media/" + keepAliveImgName.toUtf8() + "?v=" + imgRev.toUtf8() + " HTTP/1.1\r\n"
                "Host: localhost\r\n"
                "Connection: close\r\n"
                "If-Range: \"stale-etag\"\r\n"
                "Range: bytes=0-7\r\n\r\n";
            kaSock.write(staleIfRangeReq);
            kaSock.flush();

            QByteArray hdrs4, body4;
            QVERIFY(readFramedHttpResponse(kaSock, rxBuf, hdrs4, body4));
            QVERIFY2(hdrs4.startsWith("HTTP/1.1 200 OK\r\n"), hdrs4.constData());
            QCOMPARE(body4, fullImgBytes);
        }

        // 4. First-use `.mov` (1920x1080 + audio) -> off-GUI-thread `+faststart` silent `video/mp4` capped to 1280x720 + `media_ready` WS broadcast
        const QString ffmpegExe = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
        if (!ffmpegExe.isEmpty()) {
            QProcess genMov;
            genMov.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-f"), QStringLiteral("lavfi"),
                QStringLiteral("-i"), QStringLiteral("color=c=0x1864ab:s=1920x1080:d=0.35:r=15"),
                QStringLiteral("-f"), QStringLiteral("lavfi"),
                QStringLiteral("-i"), QStringLiteral("anullsrc=r=44100:cl=mono"),
                QStringLiteral("-shortest"),
                QStringLiteral("-c:v"), QStringLiteral("libx264"),
                QStringLiteral("-preset"), QStringLiteral("ultrafast"),
                QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                QStringLiteral("-c:a"), QStringLiteral("aac"),
                movClipPath
            });
            if (genMov.waitForFinished(15000) && genMov.exitCode() == 0 && QFileInfo(movClipPath).size() > 256) {
                server.setMaxVideoDim(1280);
                QCOMPARE(StageProtocol::isWebDirectStreamableVideo(movClipPath, 1280), false);

                // Connect a WebSocket viewer to capture the `media_ready` notification when background transcode finishes
                QTcpSocket wsObserver;
                wsObserver.connectToHost(QHostAddress::LocalHost, port);
                QVERIFY(wsObserver.waitForConnected(2000));
                wsObserver.write(
                    "GET /ws?screen=WebConf HTTP/1.1\r\n"
                    "Host: localhost\r\n"
                    "Upgrade: websocket\r\n"
                    "Connection: Upgrade\r\n"
                    "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                    "Sec-WebSocket-Version: 13\r\n\r\n");
                wsObserver.flush();

                QTcpSocket vidSock;
                vidSock.connectToHost(QHostAddress::LocalHost, port);
                QVERIFY(vidSock.waitForConnected(2000));
                const QString movRev = StageProtocol::computeMediaRevisionToken(movClipName, 1280);
                vidSock.write(
                    "GET /media/" + movClipName.toUtf8() + "?v=" + movRev.toUtf8() + " HTTP/1.1\r\n"
                    "Host: localhost\r\n"
                    "Connection: keep-alive\r\n\r\n");
                vidSock.flush();

                QByteArray vidRxBuf, vidHdrs, vidBody;
                QVERIFY2(readFramedHttpResponse(vidSock, vidRxBuf, vidHdrs, vidBody, 25000),
                         "Timed out waiting for background .mov -> +faststart .mp4 Web transcode stream");
                QVERIFY2(vidHdrs.startsWith("HTTP/1.1 200 OK\r\n"), vidHdrs.constData());
                QVERIFY2(vidHdrs.toLower().contains("content-type: video/mp4\r\n"), vidHdrs.constData());
                QVERIFY(vidBody.size() > 256);

                // Walk top-level ISO-BMFF boxes of streamed MP4: verify `moov` precedes `mdat` (+faststart),
                // no `mp4a` audio box exists (-an muted policy), and `avc1` coded size is 1280x720!
                qint64 pos = 0;
                qint64 moovPos = -1;
                qint64 mdatPos = -1;
                QByteArray moovSlice;
                while (pos + 8 <= vidBody.size()) {
                    const auto* p = reinterpret_cast<const uchar*>(vidBody.constData() + pos);
                    quint64 boxSz = qFromBigEndian<quint32>(p);
                    const QByteArray bType(vidBody.constData() + pos + 4, 4);
                    qint64 hdrLen = 8;
                    if (boxSz == 1 && pos + 16 <= vidBody.size()) {
                        boxSz = qFromBigEndian<quint64>(p + 8);
                        hdrLen = 16;
                    } else if (boxSz == 0) {
                        boxSz = static_cast<quint64>(vidBody.size() - pos);
                    }
                    if (boxSz < static_cast<quint64>(hdrLen) || pos + static_cast<qint64>(boxSz) > vidBody.size()) {
                        break;
                    }
                    if (bType == "moov" && moovPos < 0) {
                        moovPos = pos;
                        moovSlice = vidBody.mid(pos + hdrLen, static_cast<qsizetype>(boxSz) - hdrLen);
                    } else if (bType == "mdat" && mdatPos < 0) {
                        mdatPos = pos;
                    }
                    pos += static_cast<qint64>(boxSz);
                }
                QVERIFY2(moovPos >= 0 && mdatPos >= 0 && moovPos < mdatPos,
                         "Web video stream must place `moov` before `mdat` (+faststart)");
                QVERIFY2(!moovSlice.contains("mp4a"),
                         "Transcoded Web video must strip audio tracks (-an)");
                const qsizetype avc1Idx = moovSlice.indexOf("avc1");
                QVERIFY2(avc1Idx >= 4 && avc1Idx + 36 <= moovSlice.size(), "Expected avc1 sample entry in moov");
                const auto* avc1Box = reinterpret_cast<const uchar*>(moovSlice.constData() + (avc1Idx - 4));
                const quint16 codedW = qFromBigEndian<quint16>(avc1Box + 32);
                const quint16 codedH = qFromBigEndian<quint16>(avc1Box + 34);
                QCOMPARE(static_cast<int>(codedW), 1280);
                QCOMPARE(static_cast<int>(codedH), 720);

                // Subsequent Range request on the same keep-alive socket hits the hot disk cache in <50 ms
                QElapsedTimer hotTimer;
                hotTimer.start();
                vidSock.write(
                    "GET /media/" + movClipName.toUtf8() + "?v=" + movRev.toUtf8() + " HTTP/1.1\r\n"
                    "Host: localhost\r\n"
                    "Connection: close\r\n"
                    "Range: bytes=0-63\r\n\r\n");
                vidSock.flush();
                QByteArray hotHdrs, hotBody;
                QVERIFY(readFramedHttpResponse(vidSock, vidRxBuf, hotHdrs, hotBody, 2000));
                QVERIFY(hotHdrs.startsWith("HTTP/1.1 206 Partial Content\r\n"));
                QCOMPARE(hotBody, vidBody.left(64));

                // Verify WebSocket observer received the `media_ready` broadcast
                QByteArray wsAll;
                QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                    if (wsObserver.bytesAvailable() > 0) wsAll.append(wsObserver.readAll());
                    return wsAll.contains("\"media_ready\"") && wsAll.contains(movClipName.toUtf8());
                }()), 2000);
                wsObserver.abort();
                server.setMaxVideoDim(1920);
            }
        }

        // 5. Multi-client concurrent 2 MiB chunked streaming + mid-stream client abort resilience
        {
            QByteArray bigPayload(2 * 1024 * 1024, '\0');
            for (qsizetype i = 0; i < bigPayload.size(); ++i) {
                bigPayload[i] = static_cast<char>((i * 17 + (i >> 9)) & 0xFF);
            }
            QFile bf(bigBinPath);
            QVERIFY(bf.open(QIODevice::WriteOnly));
            QCOMPARE(bf.write(bigPayload), static_cast<qint64>(bigPayload.size()));
            bf.close();

            QTcpSocket fullA, fullB, abortA, abortB;
            for (QTcpSocket* s : {&fullA, &fullB, &abortA, &abortB}) {
                s->connectToHost(QHostAddress::LocalHost, port);
                QVERIFY(s->waitForConnected(2000));
            }

            fullA.write("GET /media/" + bigBinName.toUtf8() + " HTTP/1.1\r\nHost: localhost\r\nRange: bytes=0-1048575\r\n\r\n");
            fullB.write("GET /media/" + bigBinName.toUtf8() + " HTTP/1.1\r\nHost: localhost\r\nRange: bytes=524288-2097151\r\n\r\n");
            abortA.write("GET /media/" + bigBinName.toUtf8() + " HTTP/1.1\r\nHost: localhost\r\n\r\n");
            abortB.write("GET /media/" + bigBinName.toUtf8() + " HTTP/1.1\r\nHost: localhost\r\n\r\n");
            for (QTcpSocket* s : {&fullA, &fullB, &abortA, &abortB}) s->flush();

            // Wait until abortA receives initial chunk bytes, then abruptly abort abortA & abortB mid-stream
            QTRY_VERIFY_WITH_TIMEOUT(abortA.bytesAvailable() > 0, 2000);
            abortA.abort();
            abortB.abort();

            QByteArray rxA, hdrA, bodyA;
            QByteArray rxB, hdrB, bodyB;
            QVERIFY(readFramedHttpResponse(fullA, rxA, hdrA, bodyA, 5000));
            QVERIFY(readFramedHttpResponse(fullB, rxB, hdrB, bodyB, 5000));
            QCOMPARE(bodyA.size(), 1048576);
            QCOMPARE(bodyB.size(), 1572864);
            QCOMPARE(bodyA, bigPayload.mid(0, 1048576));
            QCOMPARE(bodyB, bigPayload.mid(524288, 1572864));
        }

        // 6. End-to-end DisplayEngine -> WebStageServer foreground video epoch sync, media revisions & tab-wake resync
        {
            const QString layoutName = QStringLiteral("__WebVideoSyncLayout_Test");
            const QString layoutFile = QDir(Library::layoutsDir()).filePath(layoutName + QLatin1String(".fohl"));
            struct CleanupLayout {
                QString path;
                ~CleanupLayout() { QFile::remove(path); Library::invalidateLayoutCache(); }
            } cleanupLayout{layoutFile};

            SlideLayout vidLayout;
            vidLayout.width = 1920;
            vidLayout.height = 1080;
            vidLayout.hasSlideImage = true;
            vidLayout.slideImageBounds = QRect(0, 0, 1920, 1080);
            vidLayout.hasMainText = true;
            vidLayout.textBounds = QRect(100, 800, 1720, 200);
            vidLayout.name = layoutName;
            QVERIFY(ShowSerializer::saveLayoutToFile(vidLayout, layoutFile));
            Library::invalidateLayoutCache();

            ScreenModel screenModel;
            ScreenConfig webCfg;
            webCfg.name = QStringLiteral("WebConf");
            webCfg.hardwareDisplayIndex = ScreenConfig::WebDisplay;
            screenModel.setScreens({webCfg});

            DisplayOptions opts;
            opts.audienceDelayMs = 0;
            DisplayEngine engine(opts);
            engine.setScreenModel(&screenModel);
            engine.setWebStageServer(&server);
            engine.setGlobalBackgroundMedia(bgLoopPath, false); // Absolute path inside Library::mediaDir() -> must normalize

            SlideData s0;
            s0.lines = {QStringLiteral("Video Slide 1")};
            s0.foregroundImage = fgClipPath; // Absolute path inside Library::mediaDir() -> must normalize to fgClipName
            s0.layouts.insert(QStringLiteral("WebConf"), layoutName);

            SlideData s1;
            s1.lines = {QStringLiteral("Lyrics Only Slide 2")};
            s1.layouts.insert(QStringLiteral("WebConf"), layoutName);

            engine.setSlidesContent({s0, s1});
            const qint64 beforeStartMs = QDateTime::currentMSecsSinceEpoch();
            engine.start();
            const qint64 afterStartMs = QDateTime::currentMSecsSinceEpoch();
            QVERIFY(engine.isRunning());

            QTcpSocket wsSock;
            wsSock.connectToHost(QHostAddress::LocalHost, port);
            QVERIFY(wsSock.waitForConnected(2000));
            wsSock.write(
                "GET /ws?screen=WebConf HTTP/1.1\r\n"
                "Host: localhost\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                "Sec-WebSocket-Version: 13\r\n\r\n");
            wsSock.flush();

            auto drainWsJsonObjects = [](QTcpSocket& sock, QByteArray& buf, QList<QJsonObject>& outObjs) {
                if (sock.bytesAvailable() > 0) buf.append(sock.readAll());
                const qsizetype httpEnd = buf.indexOf("\r\n\r\n");
                if (httpEnd >= 0 && buf.startsWith("HTTP/1.1 101")) {
                    buf.remove(0, httpEnd + 4);
                }
                while (buf.size() >= 2) {
                    const auto* d = reinterpret_cast<const uchar*>(buf.constData());
                    const quint8 opcode = d[0] & 0x0F;
                    quint64 len = d[1] & 0x7F;
                    qsizetype hLen = 2;
                    if (len == 126) {
                        if (buf.size() < 4) break;
                        len = qFromBigEndian<quint16>(d + 2);
                        hLen = 4;
                    } else if (len == 127) {
                        if (buf.size() < 10) break;
                        len = qFromBigEndian<quint64>(d + 2);
                        hLen = 10;
                    }
                    if (buf.size() < hLen + static_cast<qsizetype>(len)) break;
                    const QByteArray payload = buf.mid(hLen, static_cast<qsizetype>(len));
                    buf.remove(0, hLen + static_cast<qsizetype>(len));
                    if (opcode == 0x01) {
                        const QJsonDocument doc = QJsonDocument::fromJson(payload);
                        if (doc.isObject()) outObjs.append(doc.object());
                    }
                }
            };

            QByteArray wsBuf;
            QList<QJsonObject> wsMsgs;
            QJsonObject gotLayout, gotState;
            QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                drainWsJsonObjects(wsSock, wsBuf, wsMsgs);
                for (const QJsonObject& m : std::as_const(wsMsgs)) {
                    if (m.value(QStringLiteral("type")).toString() == QLatin1String("layout")) gotLayout = m;
                    if (m.value(QStringLiteral("type")).toString() == QLatin1String("state")) gotState = m;
                }
                return !gotLayout.isEmpty() && !gotState.isEmpty();
            }()), 2000);

            const QJsonObject canvas = gotLayout.value(QStringLiteral("canvas")).toObject();
            QCOMPARE(canvas.value(QStringLiteral("backgroundImage")).toString(), bgLoopName);
            QVERIFY(!canvas.value(QStringLiteral("backgroundMediaRev")).toString().isEmpty());

            QCOMPARE(gotState.value(QStringLiteral("foregroundImage")).toString(), fgClipName);
            QVERIFY(!gotState.value(QStringLiteral("foregroundMediaRev")).toString().isEmpty());
            const qint64 fgEpoch = static_cast<qint64>(gotState.value(QStringLiteral("foregroundMediaStartEpochMs")).toDouble());
            QVERIFY2(fgEpoch >= beforeStartMs && fgEpoch <= afterStartMs + 50,
                     "foregroundMediaStartEpochMs must match slide activation timestamp");

            // Advance to non-video Slide 1 -> foregroundMediaStartEpochMs must reset to 0
            wsMsgs.clear();
            gotState = QJsonObject{};
            engine.advanceSlides(1);
            QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                drainWsJsonObjects(wsSock, wsBuf, wsMsgs);
                for (const QJsonObject& m : std::as_const(wsMsgs)) {
                    if (m.value(QStringLiteral("type")).toString() == QLatin1String("state")) gotState = m;
                }
                return !gotState.isEmpty();
            }()), 2000);
            QCOMPARE(gotState.value(QStringLiteral("foregroundImage")).toString(), QString());
            QCOMPARE(static_cast<qint64>(gotState.value(QStringLiteral("foregroundMediaStartEpochMs")).toDouble()), 0LL);

            // Simulate browser tab wake sending masked client `{ "type": "hello", "resync": true }` frame
            wsMsgs.clear();
            const QByteArray helloJson = R"({"type":"hello","resync":true,"bundledFonts":["Bebas Neue"]})";
            QByteArray maskedFrame;
            maskedFrame.append(static_cast<char>(0x81));
            maskedFrame.append(static_cast<char>(0x80 | helloJson.size()));
            const uchar maskKey[4] = {0x12, 0x34, 0x56, 0x78};
            maskedFrame.append(reinterpret_cast<const char*>(maskKey), 4);
            for (qsizetype i = 0; i < helloJson.size(); ++i) {
                maskedFrame.append(static_cast<char>(static_cast<uchar>(helloJson[i]) ^ maskKey[i & 3]));
            }
            wsSock.write(maskedFrame);
            wsSock.flush();

            bool sawResyncLayout = false;
            bool sawResyncState = false;
            QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                drainWsJsonObjects(wsSock, wsBuf, wsMsgs);
                for (const QJsonObject& m : std::as_const(wsMsgs)) {
                    if (m.value(QStringLiteral("type")).toString() == QLatin1String("layout")) sawResyncLayout = true;
                    if (m.value(QStringLiteral("type")).toString() == QLatin1String("state")) sawResyncState = true;
                }
                return sawResyncLayout && sawResyncState;
            }()), 2000);

            wsSock.abort();
            engine.stop();
        }

        server.stop();

        // 7. Verify embedded Web Receiver HTML/JS features & Modern Web Guidance attributes
        {
            QFile idxFile(QString(QT_TESTCASE_SOURCEDIR) + QStringLiteral("/chromecast-receiver/index.html"));
            QVERIFY(idxFile.open(QIODevice::ReadOnly));
            const QByteArray idxHtml = idxFile.readAll();
            QVERIFY(idxHtml.contains("id=\"autoplay-unlock-btn\""));

            QFile jsFile(QString(QT_TESTCASE_SOURCEDIR) + QStringLiteral("/chromecast-receiver/receiver.js"));
            QVERIFY(jsFile.open(QIODevice::ReadOnly));
            const QByteArray jsSrc = jsFile.readAll();
            QVERIFY(jsSrc.contains("enableHttpMediaMode"));
            QVERIFY(jsSrc.contains("_safePlayVideo"));
            QVERIFY(jsSrc.contains("_attachForegroundVideoClockSync"));
            QVERIFY(jsSrc.contains("foregroundMediaStartEpochMs"));
            QVERIFY(jsSrc.contains("media_ready"));
            QVERIFY(jsSrc.contains("disablepictureinpicture"));
        }
    }

    void testSlideDeckPreviewLayoutAndMonitorMetadata() {
        // 1. LyricsEditorViewModel preview layout default, media-deck auto-default, and sticky user selection
        LyricsEditorViewModel editor;
        QCOMPARE(editor.previewLayoutName(), QStringLiteral("Default"));

        QSignalSpy previewLayoutSpy(&editor, &LyricsEditorViewModel::previewLayoutNameChanged);

        // Creating a media deck before manual selection auto-selects ImageDefault
        editor.newImageDeck(QStringLiteral("Sunday Media"));
        QCOMPARE(editor.previewLayoutName(), QStringLiteral("ImageDefault"));
        QCOMPARE(previewLayoutSpy.count(), 1);

        // Switching back to a lyrics deck before manual selection restores Default
        editor.newDeck();
        QCOMPARE(editor.previewLayoutName(), QStringLiteral("Default"));
        QCOMPARE(previewLayoutSpy.count(), 2);

        // Explicit user selection strips .fohl and persists across deck switches
        editor.setPreviewLayoutName(QStringLiteral("StageDefault.fohl"));
        QCOMPARE(editor.previewLayoutName(), QStringLiteral("StageDefault"));
        QCOMPARE(previewLayoutSpy.count(), 3);

        editor.newImageDeck(QStringLiteral("Sticky Test Media"));
        QCOMPARE(editor.previewLayoutName(), QStringLiteral("StageDefault"));

        editor.newDeck();
        QCOMPARE(editor.previewLayoutName(), QStringLiteral("StageDefault"));

        // Invalid/Disabled selection falls back cleanly to Default
        editor.setPreviewLayoutName(QStringLiteral("Disabled"));
        QCOMPARE(editor.previewLayoutName(), QStringLiteral("Default"));

        // 2. SlideDeckViewModel monitor-parity preview metadata (groupSlideCountText, nextComponentName, minimapTypes)
        editor.setRawLyricsText(QStringLiteral(
            "[Verse 1]\nLine A\n\nLine B\n\n[Chorus]\nChorus Line\n\n[Bridge]\nBridge 1\n\nBridge 2\n\nBridge 3"));
        editor.updateDeckFromRawText();

        auto* previewModel = qobject_cast<SlideDeckViewModel*>(editor.previewDeckModel());
        QVERIFY(previewModel != nullptr);
        QCOMPARE(previewModel->rowCount(), 6);

        const QStringList expectedMinimap{
            QStringLiteral("Verse 1"), QStringLiteral("Verse 1"),
            QStringLiteral("Chorus"),
            QStringLiteral("Bridge"), QStringLiteral("Bridge"), QStringLiteral("Bridge")
        };
        QCOMPARE(previewModel->minimapTypes(), expectedMinimap);

        QCOMPARE(previewModel->data(previewModel->index(0), SlideDeckViewModel::GroupSlideCountTextRole).toString(),
                 QStringLiteral("1 / 2"));
        QCOMPARE(previewModel->data(previewModel->index(1), SlideDeckViewModel::GroupSlideCountTextRole).toString(),
                 QStringLiteral("2 / 2"));
        QCOMPARE(previewModel->data(previewModel->index(2), SlideDeckViewModel::GroupSlideCountTextRole).toString(),
                 QStringLiteral("1 / 1"));
        QCOMPARE(previewModel->data(previewModel->index(5), SlideDeckViewModel::GroupSlideCountTextRole).toString(),
                 QStringLiteral("3 / 3"));

        QCOMPARE(previewModel->data(previewModel->index(0), SlideDeckViewModel::NextComponentNameRole).toString(),
                 QStringLiteral("Verse 1"));
        QCOMPARE(previewModel->data(previewModel->index(1), SlideDeckViewModel::NextComponentNameRole).toString(),
                 QStringLiteral("Chorus"));
        QCOMPARE(previewModel->data(previewModel->index(2), SlideDeckViewModel::NextComponentNameRole).toString(),
                 QStringLiteral("Bridge"));
        QCOMPARE(previewModel->data(previewModel->index(5), SlideDeckViewModel::NextComponentNameRole).toString(),
                 QString());

        QSignalSpy minimapSpy(previewModel, &SlideDeckViewModel::minimapTypesChanged);
        auto* arrModel = qobject_cast<ArrangementViewModel*>(editor.arrangementModel());
        QVERIFY(arrModel != nullptr);
        arrModel->appendComponent(QStringLiteral("Chorus"));
        QVERIFY(minimapSpy.count() >= 1);
        QCOMPARE(previewModel->rowCount(), 7);
        QCOMPARE(previewModel->data(previewModel->index(5), SlideDeckViewModel::NextComponentNameRole).toString(),
                 QStringLiteral("Chorus"));
        QCOMPARE(previewModel->data(previewModel->index(6), SlideDeckViewModel::NextComponentNameRole).toString(),
                 QString());

        // 3. SlidePreview background resolution (allowDeckBackground=false + video background with spaces)
        const QString videoRel = QStringLiteral("videos/Worship Loop Test.mp4");
        const QString videoAbs = QDir(Library::mediaDir()).filePath(videoRel);
        QDir().mkpath(QFileInfo(videoAbs).absolutePath());
        {
            QFile vf(videoAbs);
            QVERIFY(vf.open(QIODevice::WriteOnly));
            vf.write("stub");
        }

        SlideLayout customBgLayout;
        customBgLayout.name = QStringLiteral("CustomVideoBgPreview");
        customBgLayout.allowDeckBackground = false;
        customBgLayout.backgroundImage = videoRel;
        const QString layoutPath = QDir(Library::layoutsDir()).filePath(QStringLiteral("CustomVideoBgPreview.fohl"));
        ShowSerializer::saveLayoutToFile(customBgLayout, layoutPath);
        Library::invalidateLayoutCache(QStringLiteral("CustomVideoBgPreview.fohl"));

        const QVariantMap props = Library::getLayoutProperties(QStringLiteral("CustomVideoBgPreview"));
        QCOMPARE(props.value(QStringLiteral("allowDeckBackground")).toBool(), false);
        QVERIFY2(QUrl(props.value(QStringLiteral("backgroundUrl")).toString()).toLocalFile() == videoAbs,
                 qPrintable(props.value(QStringLiteral("backgroundUrl")).toString()));

        QQmlEngine qmlEngine;
        qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider());
        AppContext appCtx(&qmlEngine);
        qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
        qmlRegisterType(QUrl(QStringLiteral("qrc:/fohmedia/qml/SlidePreview.qml")), "fohmedia", 0, 5, "SlidePreview");
        qmlRegisterType(QUrl(QStringLiteral("qrc:/fohmedia/qml/TextDropShadow.qml")), "fohmedia", 0, 5, "TextDropShadow");
        qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
        qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");

        QQmlComponent comp(&qmlEngine, QUrl(QStringLiteral("qrc:/fohmedia/qml/SlidePreview.qml")));
        QVERIFY2(comp.status() == QQmlComponent::Ready, qPrintable(comp.errorString()));
        std::unique_ptr<QObject> previewObj(comp.create(qmlEngine.rootContext()));
        QVERIFY(previewObj != nullptr);

        previewObj->setProperty("width", 320);
        previewObj->setProperty("height", 180);
        previewObj->setProperty("showBackground", true);
        previewObj->setProperty("playVideos", false);
        previewObj->setProperty("globalBackgroundMedia", QStringLiteral("images/deck_override.png"));
        previewObj->setProperty("layoutName", QStringLiteral("CustomVideoBgPreview"));

        // allowDeckBackground=false must ignore deck image and resolve to the layout's video background
        QCOMPARE(QUrl(previewObj->property("effectiveBackgroundPath").toString()).toLocalFile(), videoAbs);
        QCOMPARE(previewObj->property("isBackgroundVideo").toBool(), true);

        // Switching to Default (allowDeckBackground=true) must use deck's globalBackgroundMedia
        previewObj->setProperty("layoutName", QStringLiteral("Default"));
        QCOMPARE(previewObj->property("effectiveBackgroundPath").toString(), QStringLiteral("images/deck_override.png"));
        QCOMPARE(previewObj->property("isBackgroundVideo").toBool(), false);

        QFile::remove(layoutPath);
        QFile::remove(videoAbs);
        Library::invalidateLayoutCache(QStringLiteral("CustomVideoBgPreview.fohl"));
    }

    void testDeckBackgroundVideoFitModeFillVsFitCentered() {
        // 1. SlideDeck property defaults, normalization, signal emission, and copyFrom()
        SlideDeck deck(QStringLiteral("Fit Mode Test Deck"));
        QCOMPARE(deck.globalBackgroundFitMode(), QStringLiteral("fill"));

        QSignalSpy fitSpy(&deck, &SlideDeck::globalBackgroundFitModeChanged);
        deck.setGlobalBackgroundMedia(QStringLiteral("videos/MotionLoop.mp4"));
        deck.setGlobalBackgroundFitMode(QStringLiteral("FIT"));
        QCOMPARE(deck.globalBackgroundFitMode(), QStringLiteral("fit"));
        QCOMPARE(fitSpy.count(), 1);

        // Idempotent write should not re-emit
        deck.setGlobalBackgroundFitMode(QStringLiteral("fit"));
        QCOMPARE(fitSpy.count(), 1);

        // Unknown values normalize safely to "fill"
        deck.setGlobalBackgroundFitMode(QStringLiteral("unknown_mode"));
        QCOMPARE(deck.globalBackgroundFitMode(), QStringLiteral("fill"));
        QCOMPARE(fitSpy.count(), 2);

        deck.setGlobalBackgroundFitMode(QStringLiteral("fit"));
        SlideDeck copied(QStringLiteral("Copied Deck"));
        copied.copyFrom(&deck);
        QCOMPARE(copied.globalBackgroundMedia(), QStringLiteral("videos/MotionLoop.mp4"));
        QCOMPARE(copied.globalBackgroundFitMode(), QStringLiteral("fit"));

        // 2. ShowSerializer .fohd round-trip + legacy .fohd backward-compatibility default ("fill")
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString fohdPath = tempDir.filePath(QStringLiteral("FitModeSong.fohd"));
        deck.setSourceFile(fohdPath);
        deck.addComponent(QStringLiteral("Verse 1"), {QStringList{QStringLiteral("Line 1")}});
        ShowSerializer::saveDeckToFile(&deck);

        std::unique_ptr<SlideDeck> loaded(ShowSerializer::loadFohdFile(fohdPath));
        QVERIFY(loaded != nullptr);
        QCOMPARE(loaded->globalBackgroundMedia(), QStringLiteral("videos/MotionLoop.mp4"));
        QCOMPARE(loaded->globalBackgroundFitMode(), QStringLiteral("fit"));

        // Legacy .fohd missing "global_background_fit_mode" must default to "fill"
        const QString legacyPath = tempDir.filePath(QStringLiteral("LegacySong.fohd"));
        {
            QFile f(legacyPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(R"({"title":"Legacy","global_background_media":"videos/OldLoop.mp4","components":{},"arrangements":{}})");
        }
        std::unique_ptr<SlideDeck> legacyDeck(ShowSerializer::loadFohdFile(legacyPath));
        QVERIFY(legacyDeck != nullptr);
        QCOMPARE(legacyDeck->globalBackgroundMedia(), QStringLiteral("videos/OldLoop.mp4"));
        QCOMPARE(legacyDeck->globalBackgroundFitMode(), QStringLiteral("fill"));

        // 3. StageProtocol::buildLayoutPayload propagation for Web Views & Chromecast
        SlideLayout bannerLayout;
        bannerLayout.name = QStringLiteral("Banner1920x640");
        bannerLayout.width = 1920;
        bannerLayout.height = 640;
        bannerLayout.allowDeckBackground = true;
        bannerLayout.backgroundImage = QStringLiteral("videos/FixedLayoutBg.mp4");

        const auto fitPayload = StageProtocol::buildLayoutPayload(
            bannerLayout, QStringLiteral("Audience"), false,
            QStringLiteral("videos/DeckLoop.mp4"), QStringLiteral("fit"));
        QCOMPARE(fitPayload.backgroundFitMode, QStringLiteral("fit"));
        const QJsonObject fitJson = QJsonDocument::fromJson(fitPayload.compactJsonUtf8).object();
        QCOMPARE(fitJson.value(QStringLiteral("canvas")).toObject().value(QStringLiteral("backgroundFitMode")).toString(),
                 QStringLiteral("fit"));

        const auto fillPayload = StageProtocol::buildLayoutPayload(
            bannerLayout, QStringLiteral("Audience"), false,
            QStringLiteral("videos/DeckLoop.mp4"), QStringLiteral("fill"));
        QCOMPARE(fillPayload.backgroundFitMode, QStringLiteral("fill"));
        const QJsonObject fillJson = QJsonDocument::fromJson(fillPayload.compactJsonUtf8).object();
        QCOMPARE(fillJson.value(QStringLiteral("canvas")).toObject().value(QStringLiteral("backgroundFitMode")).toString(),
                 QStringLiteral("fill"));

        // When no deck override is active (using layout's fixed backgroundImage), fit mode stays "fill"
        const auto layoutFixedPayload = StageProtocol::buildLayoutPayload(
            bannerLayout, QStringLiteral("Audience"), false,
            QString(), QStringLiteral("fit"));
        QCOMPARE(layoutFixedPayload.backgroundFitMode, QStringLiteral("fill"));

        // When allowDeckBackground is false, deck fit mode must also stay "fill"
        bannerLayout.allowDeckBackground = false;
        const auto disallowedPayload = StageProtocol::buildLayoutPayload(
            bannerLayout, QStringLiteral("Audience"), false,
            QStringLiteral("videos/DeckLoop.mp4"), QStringLiteral("fit"));
        QCOMPARE(disallowedPayload.backgroundFitMode, QStringLiteral("fill"));

        // 4. DisplayEngine screen lock state + QML SlidePreview & LiveOutputWindow VideoOutput fillMode binding
        const QString bannerLayoutPath = QDir(Library::layoutsDir()).filePath(QStringLiteral("Banner1920x640Test.fohl"));
        bannerLayout.name = QStringLiteral("Banner1920x640Test");
        bannerLayout.allowDeckBackground = true;
        bannerLayout.backgroundImage.clear();
        ShowSerializer::saveLayoutToFile(bannerLayout, bannerLayoutPath);
        Library::invalidateLayoutCache(QStringLiteral("Banner1920x640Test.fohl"));

        const QString loopRel = QStringLiteral("videos/FitFillUnitTestLoop.mp4");
        const QString loopAbs = QDir(Library::mediaDir()).filePath(loopRel);
        QDir().mkpath(QFileInfo(loopAbs).absolutePath());
        {
            QFile vf(loopAbs);
            QVERIFY(vf.open(QIODevice::WriteOnly));
            vf.write("stub");
        }

        QQmlEngine qmlEngine;
        qmlEngine.addImageProvider(QStringLiteral("media"), new MediaImageProvider());
        AppContext appCtx(&qmlEngine);
        qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", &appCtx);
        qmlRegisterType(QUrl(QStringLiteral("qrc:/fohmedia/qml/SlidePreview.qml")), "fohmedia", 0, 5, "SlidePreview");
        qmlRegisterType(QUrl(QStringLiteral("qrc:/fohmedia/qml/TextDropShadow.qml")), "fohmedia", 0, 5, "TextDropShadow");

        DisplayEngine* engine = appCtx.displayEngine();
        QVERIFY(engine != nullptr);
        engine->setGlobalBackgroundMedia(loopRel);
        engine->setGlobalBackgroundFitMode(QStringLiteral("fit"));
        QCOMPARE(engine->globalBackgroundFitMode(), QStringLiteral("fit"));
        QCOMPARE(engine->screenEffectivePreviewState(QStringLiteral("Audience")).value(QStringLiteral("globalBackgroundFitMode")).toString(),
                 QStringLiteral("fit"));

        // Freeze Audience screen while in "fit" mode, then flip live engine to "fill"
        engine->setScreenLocked(QStringLiteral("Audience"), true);
        engine->setGlobalBackgroundFitMode(QStringLiteral("fill"));
        QCOMPARE(engine->screenEffectivePreviewState(QStringLiteral("Audience")).value(QStringLiteral("globalBackgroundFitMode")).toString(),
                 QStringLiteral("fit"));
        engine->setScreenLocked(QStringLiteral("Audience"), false);
        QCOMPARE(engine->screenEffectivePreviewState(QStringLiteral("Audience")).value(QStringLiteral("globalBackgroundFitMode")).toString(),
                 QStringLiteral("fill"));

        // Verify SlidePreview fitDeckBackgroundMedia & LiveOutputWindow VideoOutput fillMode
        {
            QQmlComponent prevComp(&qmlEngine, QUrl(QStringLiteral("qrc:/fohmedia/qml/SlidePreview.qml")));
            QVERIFY2(prevComp.status() == QQmlComponent::Ready, qPrintable(prevComp.errorString()));
            std::unique_ptr<QObject> prevObj(prevComp.create(qmlEngine.rootContext()));
            QVERIFY(prevObj != nullptr);
            prevObj->setProperty("layoutName", QStringLiteral("Banner1920x640Test"));
            prevObj->setProperty("globalBackgroundMedia", loopRel);
            prevObj->setProperty("globalBackgroundFitMode", QStringLiteral("fill"));
            QCOMPARE(prevObj->property("fitDeckBackgroundMedia").toBool(), false);
            prevObj->setProperty("globalBackgroundFitMode", QStringLiteral("fit"));
            QCOMPARE(prevObj->property("fitDeckBackgroundMedia").toBool(), true);
        }

        {
            QQmlComponent liveComp(&qmlEngine, QUrl(QStringLiteral("qrc:/fohmedia/qml/LiveOutputWindow.qml")));
            QVERIFY2(liveComp.status() == QQmlComponent::Ready, qPrintable(liveComp.errorString()));
            std::unique_ptr<QObject> liveObj(liveComp.create(qmlEngine.rootContext()));
            QVERIFY(liveObj != nullptr);
            liveObj->setProperty("layoutName", QStringLiteral("Banner1920x640Test"));
            liveObj->setProperty("globalBackgroundMedia", loopRel);
            liveObj->setProperty("globalBackgroundFitMode", QStringLiteral("fill"));
            QCoreApplication::processEvents();

            QCOMPARE(liveObj->property("effectiveBackgroundFitMode").toString(), QStringLiteral("fill"));
            auto videoOutputs = liveObj->findChildren<QObject*>(QStringLiteral("backgroundVideoOutput"));
            QCOMPARE(videoOutputs.size(), 1); // Strictly 1 active BgSlot MediaPlayer/VideoOutput at rest
            const int fillEnumVal = videoOutputs.first()->property("fillMode").toInt();

            liveObj->setProperty("globalBackgroundFitMode", QStringLiteral("fit"));
            QTRY_COMPARE(liveObj->property("effectiveBackgroundFitMode").toString(), QStringLiteral("fit"));
            QTRY_VERIFY(videoOutputs.first()->property("fillMode").toInt() != fillEnumVal);

            // Switch to static image background -> single winning background, 0 MediaPlayer/VideoOutput instances at rest
            const QString imgRel = QStringLiteral("images/FitFillUnitTestBg.png");
            const QString imgAbs = QDir(Library::mediaDir()).filePath(imgRel);
            QDir().mkpath(QFileInfo(imgAbs).absolutePath());
            {
                QImage testImg(64, 36, QImage::Format_RGBA8888);
                testImg.fill(QColor(30, 60, 120));
                QVERIFY(testImg.save(imgAbs));
            }
            liveObj->setProperty("globalBackgroundMedia", imgRel);
            QTRY_COMPARE(liveObj->property("effectiveBackgroundMedia").toString(), imgRel);
            QCOMPARE(liveObj->property("effectiveBackgroundIsVideo").toBool(), false);
            QTRY_VERIFY(liveObj->findChildren<QObject*>(QStringLiteral("backgroundVideoOutput")).isEmpty());

            QQuickItem* slotA = liveObj->findChild<QQuickItem*>(QStringLiteral("bgSlotA"));
            QQuickItem* slotB = liveObj->findChild<QQuickItem*>(QStringLiteral("bgSlotB"));
            QVERIFY(slotA && slotB);
            QTRY_VERIFY(slotA->isVisible() != slotB->isVisible()); // Strictly 1 BgSlot active at rest

            // Stage display ignores deck background override
            liveObj->setProperty("isStage", true);
            QCOMPARE(liveObj->property("effectiveBackgroundMedia").toString(), QString());
            liveObj->setProperty("isStage", false);
            QCOMPARE(liveObj->property("effectiveBackgroundMedia").toString(), imgRel);
            QFile::remove(imgAbs);
        }

        // 5. Verify UI slider switches & receiver Fit/Fill math exist in QML and JS sources
        {
            QFile lyricsQml(QString(QT_TESTCASE_SOURCEDIR) + QStringLiteral("/qml/LyricsEditorView.qml"));
            QVERIFY(lyricsQml.open(QIODevice::ReadOnly));
            const QByteArray lyricsBytes = lyricsQml.readAll();
            QVERIFY(lyricsBytes.contains("bgFitFillSwitch"));
            QVERIFY(lyricsBytes.contains("globalBackgroundFitMode"));

            QFile servicesQml(QString(QT_TESTCASE_SOURCEDIR) + QStringLiteral("/qml/ServicesView.qml"));
            QVERIFY(servicesQml.open(QIODevice::ReadOnly));
            const QByteArray servicesBytes = servicesQml.readAll();
            QVERIFY(servicesBytes.contains("svcBgFitFillSwitch"));
            QVERIFY(servicesBytes.contains("globalBackgroundFitMode"));

            QFile rxJs(QString(QT_TESTCASE_SOURCEDIR) + QStringLiteral("/chromecast-receiver/receiver.js"));
            QVERIFY(rxJs.open(QIODevice::ReadOnly));
            const QByteArray rxBytes = rxJs.readAll();
            QVERIFY(rxBytes.contains("_displayedBgFitMode"));
            QVERIFY(rxBytes.contains("backgroundFitMode"));
        }

        QFile::remove(bannerLayoutPath);
        QFile::remove(loopAbs);
        Library::invalidateLayoutCache(QStringLiteral("Banner1920x640Test.fohl"));
    }
};

QTEST_MAIN(GUITests)
#include "GUITests.moc"

