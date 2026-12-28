// SPDX-License-Identifier: GPL-2.0-or-later
#define main bomiMain
#include "main.cpp"
#undef main
#include <QtTest/QTest>
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  std::setlocale(LC_NUMERIC, "C");
  QTemporaryDir tmp;
  if (!tmp.isValid() || (argc != 3 && argc != 4))
    return 2;
  QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, tmp.path());
  app.setApplicationName("BomiTest");
  app.setOrganizationName("BomiTest");
  auto h = mpv_create();
  mpv_set_option_string(h, "vo", "libmpv");
  mpv_set_option_string(h, "ao", "null");
  mpv_set_option_string(h, "idle", "yes");
  mpv_set_option_string(
      h, "reset-on-next-file",
      "audio-delay,sub-delay,aid,sid,sub-visibility,secondary-sid,secondary-"
      "sub-delay,secondary-sub-visibility,video-crop");
  streams::configure(h);
  if (mpv_initialize(h) < 0)
    return 3;
  int errors = 0;
  auto check = [&](bool good, const char *msg) {
    printf("%s %s\n", good ? "OK" : "FAIL", msg);
    fflush(stdout);
    if (!good)
      ++errors;
  };
  auto number = [&](const char *k) {
    double n = -1;
    mpv_get_property(h, k, MPV_FORMAT_DOUBLE, &n);
    return n;
  };
  {
    WindowRequest receiver;
    check(!sessions::forward(receiver, {}, false), "primary instance");
    struct TestNetwork : QNetworkAccessManager {
      int port = 0;
      QList<QNetworkRequest> calls;
      QNetworkReply *createRequest(Operation op, const QNetworkRequest &request,
                                   QIODevice *body) override {
        calls.append(request);
        auto local = request;
        auto url = request.url();
        url.setScheme("http");
        url.setHost("127.0.0.1");
        url.setPort(port);
        local.setUrl(url);
        return QNetworkAccessManager::createRequest(op, local, body);
      }
    } network;
    qputenv("OPENSUBTITLES_API_KEY", "fixture");
    QSettings().setValue("cacheLocal", "16");
    QSettings().setValue("cacheNetwork", "32");
    Player w(h, &network);
    qunsetenv("OPENSUBTITLES_API_KEY");
    QObject::connect(&receiver, &WindowRequest::received, &w,
                     &Player::openRequest);
    mpris::RootObject media(&w);
    w.show();
    w.activateWindow();
    QTest::qWait(150);
    auto key = [&](Qt::Key k, Qt::KeyboardModifiers mods = Qt::NoModifier) {
      if (!w.isActiveWindow()) {
        w.raise();
        w.activateWindow();
        check(QTest::qWaitForWindowActive(&w, 1500), "focus");
      }
      QTest::keyClick(&w, k, mods);
      QTest::qWait(300);
    };
    auto welcome = w.findChild<QWidget *>("welcome");
    auto controls = w.findChild<QWidget *>("controls");
    auto video = w.findChild<QOpenGLWidget *>();
    check(welcome && welcome->isVisible() &&
              welcome->findChild<QPushButton *>("start"),
          "welcome");
    if (qEnvironmentVariableIsSet("BOMI_TEST_PREVIEW"))
      w.grab().save("build/home7.png");
    w.load({argv[1], argv[2]});
    QTest::qWait(1100);
    check(number("time-pos") > 0, "playback");
    check(!welcome->isVisible(), "welcome hidden");
    for (QString theme : {"Šuma", "Grafit", "Sumrak", "Ponoć"}) {
      for (auto a : w.findChildren<QAction *>())
        if (a->text() == theme)
          a->trigger();
      check(QSettings().value("theme") == theme, qPrintable(theme));
    }
    QDBusInterface remote(
        "org.mpris.MediaPlayer2.bomi", "/org/mpris/MediaPlayer2",
        "org.mpris.MediaPlayer2.Player", QDBusConnection::sessionBus());
    check(remote.isValid() &&
              remote.property("PlaybackStatus").toString() == "Playing",
          "MPRIS");
    auto list = w.findChild<QListWidget *>();
    check(list->count() == 2, "playlist");
    check(!QPixmap(":/classic/play.png").isNull(), "classic");
    key(Qt::Key_Space);
    int paused = 0;
    mpv_get_property(h, "pause", MPV_FORMAT_FLAG, &paused);
    check(paused, "pause");
    key(Qt::Key_Right);
    check(number("time-pos") >= 4, "seek");
    key(Qt::Key_T);
    check(number("brightness") == 2, "brightness");
    key(Qt::Key_Z, Qt::ControlModifier);
    check(number("brightness") == 0, "undo");
    key(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    check(number("brightness") == 2, "redo");
    key(Qt::Key_O);
    check(number("brightness") == 0, "reset");
    auto get = [&](const char *name) {
      auto ptr = mpv_get_property_string(h, name);
      auto s = QString::fromUtf8(ptr);
      mpv_free(ptr);
      return s;
    };

    auto trigger = [&](QString group, QString label) {
      for (auto menu : w.findChildren<QMenu *>())
        if (menu->title() == group)
          for (auto action : menu->actions())
            if (action->text() == label) {
              action->trigger();
              QTest::qWait(350);
              return true;
            }
      return false;
    };
    check(get("cache") == "yes" &&
              number("demuxer-max-bytes") == 16 * 1024 * 1024,
          "local cache override");
    check(playback::cacheKey("bd:////dev/sr0") == "cacheDisc" &&
              playback::cacheKey("dvd:////media/test.iso") == "cacheDisc" &&
              playback::cacheKey("cdda:///dev/sr0") == "cacheDisc" &&
              playback::navigation(Qt::Key_Return) == "select" &&
              playback::navigation(Qt::Key_Up) == "up",
          "disc source and navigation keys");
    QSettings().setValue("doubleClick", "Bez zvuka");
    QTest::mouseDClick(video, Qt::LeftButton);
    check(QTest::qWaitFor([&] { return get("mute") == "yes"; }, 1200) &&
              !w.isFullScreen(),
          "custom double click");
    QSettings().setValue("backButton", "Bez zvuka");
    QTest::mouseClick(video, Qt::BackButton);
    check(QTest::qWaitFor([&] { return get("mute") == "no"; }, 1200),
          "custom mouse back button");
    QSettings().remove("doubleClick");
    QSettings().remove("backButton");
    auto impulse = [&](QString left, QString right, float first, float second) {
      QProcess process;
      process.start("/usr/bin/ffmpeg",
                    {"-v", "error", "-f", "f32le", "-ar", "48000", "-ac", "2",
                     "-i", "pipe:0", "-af",
                     QString::fromUtf8(playback::stereoFilter(left, right)),
                     "-f", "f32le", "pipe:1"});
      if (!process.waitForStarted(2000))
        return false;
      float samples[128] = {0.5f, -0.25f};
      process.write(reinterpret_cast<const char *>(samples), sizeof(samples));
      process.closeWriteChannel();
      if (!process.waitForFinished(3000) || process.exitCode() != 0)
        return false;
      auto data = process.readAllStandardOutput();
      if (data.size() != sizeof(samples))
        return false;
      memcpy(samples, data.constData(), sizeof(samples));
      return qAbs(samples[0] - first) < 0.0001f &&
             qAbs(samples[1] - second) < 0.0001f;
    };
    check(impulse("Desni", "Levi", -0.25f, 0.5f) &&
              impulse("Oba", "Tišina", 0.125f, 0.f),
          "stereo impulse routing and mute");
    auto original = w.geometry();
    key(Qt::Key_QuoteLeft);
    check(w.screen()->availableGeometry().contains(w.geometry()) &&
              w.size() != original.size(),
          "proper size");
    w.setGeometry(original);
    QTest::qWait(200);
    key(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
    check(get("dither") == "ordered", "dither method shortcut");
    check(trigger("Filteri", "Ogledalo") && get("vf").contains("bomi_hflip"),
          "labelled mirror filter");
    check(trigger("Filteri", "Isključi sve filtere slike") &&
              !get("vf").contains("bomi_hflip"),
          "disable video filters");
    key(Qt::Key_B, Qt::ControlModifier | Qt::ShiftModifier);
    check(QSettings().value("favoriteFiles").toStringList().contains(argv[1]),
          "favorite shortcut");
    key(Qt::Key_B, Qt::ControlModifier | Qt::ShiftModifier);
    check(QSettings().value("favoriteFiles").toStringList().isEmpty(),
          "unfavorite shortcut");
    check(trigger("Isecanje kadra", "4:3") && number("dwidth") == 240,
          "crop 4:3");
    check(trigger("Isecanje kadra", "Izvorni kadar") && number("dwidth") == 320,
          "crop reset");
    check(trigger("Poravnanje slike", "Gore") && number("video-align-y") == -1,
          "align");
    key(Qt::Key_X, Qt::ShiftModifier);
    check(number("video-align-y") == 0, "align reset");
    auto filter = [&] {
      auto text = mpv_get_property_string(h, "af");
      QString v = QString::fromUtf8(text);
      mpv_free(text);
      return v;
    };
    QTimer::singleShot(300, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!d) {
        check(false, "color dialog");
        return;
      }
      auto s = d->findChild<QSlider *>("tune-brightness");
      if (s)
        s->setValue(25);
      QTest::qWait(300);
      check(number("brightness") == 25, "color preview");
      d->reject();
    });
    key(Qt::Key_B, Qt::ControlModifier);
    check(number("brightness") == 0, "cancel preview");
    QTimer::singleShot(300, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!d) {
        check(false, "EQ dialog");
        return;
      }
      auto s = d->findChild<QSlider *>("tune-1000");
      if (s)
        s->setValue(-3);
      QTest::qWait(300);
      check(filter().contains("equalizer"), "equalizer");
      if (s)
        s->setValue(-6);
      QTest::qWait(300);
      check(filter().count("equalizer") == 1, "replace EQ");
      d->accept();
    });
    key(Qt::Key_E, Qt::ControlModifier);
    check(QSettings().value("tuning").toMap()["1000"].toInt() == -6,
          "saved EQ");
    check(trigger("Raspored zvuka", "Zameni levi i desni") &&
              filter().contains("bomi_route") && filter().contains("equalizer"),
          "channel swap with EQ");
    check(trigger("Raspored zvuka", "Spoji u mono") &&
              filter().count("bomi_route") == 1,
          "replace channel mapping");
    check(trigger("Raspored zvuka", "Izvorni") &&
              !filter().contains("bomi_route") &&
              filter().contains("equalizer"),
          "restore channel mapping without removing EQ");
    QTimer::singleShot(300, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!d)
        return;
      auto b = d->findChild<QDialogButtonBox *>();
      if (b)
        b->button(QDialogButtonBox::Reset)->click();
      d->accept();
    });
    key(Qt::Key_E, Qt::ControlModifier);
    check(!filter().contains("equalizer"), "remove EQ");
    auto volume = number("volume");
    QSettings().setValue("volumeStep", 2);
    key(Qt::Key_Up);
    check(number("volume") == volume + 2, "volume step");
    auto timeline = w.findChild<QSlider *>("timeline");
    auto pos = timeline->rect().center();
    QMouseEvent hover(QEvent::MouseMove, pos, timeline->mapToGlobal(pos),
                      Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(timeline, &hover);
    auto preview = w.findChild<QLabel *>("timelinePreview");
    check(preview && preview->isVisible() && !preview->text().isEmpty(),
          "timeline hover time");
    check(QTest::qWaitFor(
              [&] {
                return preview && preview->isVisible() &&
                       !preview->pixmap().isNull();
              },
              3000),
          "timeline thumbnail");
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(timeline, &leave);
    check(preview && !preview->isVisible(), "timeline leave");
    key(Qt::Key_M, Qt::ControlModifier);
    check(!QSettings().allKeys().filter("bookmarks/").isEmpty(), "bookmark");
    QSettings().setValue("frameFolder", tmp.path());
    key(Qt::Key_S, Qt::ControlModifier);
    QTest::qWait(400);
    auto files = QDir(tmp.path()).entryList({"*.png"}, QDir::Files);
    check(files.size() == 1 &&
              QImage(tmp.filePath(files.first())).size() == QSize(320, 180),
          "PNG screenshot");
    QSettings().setValue("frameFormat", "jpg");
    key(Qt::Key_S, Qt::ControlModifier);
    QTest::qWait(400);
    files = QDir(tmp.path()).entryList({"*.jpg"}, QDir::Files);
    check(files.size() == 1 && !QImage(tmp.filePath(files.first())).isNull(),
          "JPEG screenshot");
    QTimer::singleShot(1200, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      auto label = d ? d->findChild<QLabel *>("frameImage") : nullptr;
      check(label && label->pixmap().size() == QSize(320, 180),
            "snapshot viewer");
      if (d)
        d->reject();
    });
    key(Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
    QTest::qWait(1300);
    auto exported = captions::shifted(
        "1\n00:00:01,500 --> 00:00:02,000\nTest\n\n2\n00:00:03,000 --> "
        "00:00:04,000\nProba\n",
        -2100);
    check(exported == "1\n00:00:00,900 --> 00:00:01,900\nProba\n\n",
          "subtitle export");
    key(Qt::Key_D);
    check(number("sub-delay") > 0, "subtitle delay");
    QTimer::singleShot(550, &w, [&] {
      auto d = w.findChild<QDialog *>();
      auto items = d ? d->findChild<QListWidget *>() : nullptr;
      check(items && items->count() == 2, "subtitles");
      if (d) {
        auto sync = d->findChild<QDoubleSpinBox *>("syncDelay");
        check(sync && qAbs(sync->value() - 0.1) < 0.001, "subtitle sync");
        d->reject();
      }
    });
    key(Qt::Key_V, Qt::ShiftModifier);
    QTest::qWait(300);
    key(Qt::Key_B, Qt::AltModifier);
    check(qAbs(number("time-pos") - 9) < 0.2, "black frame");
    key(Qt::Key_Equal);
    check(number("speed") > 1, "speed");
    key(Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier);
    check(controls->isVisible() &&
              video->geometry().contains(controls->geometry().center()),
          "floating panel");
    if (qEnvironmentVariableIsSet("BOMI_TEST_PREVIEW"))
      w.grab().save("build/playing7.png");
    key(Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier);
    check(!video->geometry().intersects(controls->geometry()), "docked panel");
    key(Qt::Key_F);
    check(w.isFullScreen(), "fullscreen");
    auto fullSize = video->size();
    auto point = video->rect().center();
    QMouseEvent motion(QEvent::MouseMove, point, video->mapToGlobal(point),
                       Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(video, &motion);
    QTest::qWait(300);
    check(controls->isVisible() && video->size() == fullSize &&
              video->geometry().contains(controls->geometry().center()),
          "fullscreen stable video");
    auto fullBar = w.findChild<QWidget *>("fullBar");
    check(fullBar && fullBar->isVisible(), "fullscreen window controls");
    key(Qt::Key_Escape);
    check(!w.isFullScreen(), "escape");
    check(list->isVisible(), "restore playlist");
    auto oldSize = w.size();
    auto oldTime = number("time-pos");
    key(Qt::Key_P, Qt::ControlModifier);
    auto mini = w.findChild<QWidget *>("miniBar");
    auto mp = w.findChild<QPushButton *>("miniPlay");
    auto mm = w.findChild<QPushButton *>("miniMute");
    check(mini && mini->isVisible() && !controls->isVisible() &&
              !list->isVisible() && w.width() <= 480 &&
              w.windowFlags().testFlag(Qt::WindowStaysOnTopHint),
          "PiP compact window on top");
    check(qAbs(oldTime - number("time-pos")) < 0.1 &&
              number("playlist-pos") == 0,
          "PiP preserves position and episode");
    if (mp && mm) {
      mp->click();
      QTest::qWait(270);
      mp->click();
      QTest::qWait(200);
      mpv_get_property(h, "pause", MPV_FORMAT_FLAG, &paused);
      check(paused && number("time-pos") > oldTime, "PiP play and pause");
      mm->click();
      QTest::qWait(200);
      int silent = 0;
      mpv_get_property(h, "mute", MPV_FORMAT_FLAG, &silent);
      check(silent, "PiP mute");
      mm->click();
    }
    w.resize(425, 248);
    w.move(95, 115);
    QTest::qWait(220);
    auto savedSize = w.size();
    auto savedPoint = w.pos();
    key(Qt::Key_Escape);
    check(w.size() == oldSize && list->isVisible() && controls->isVisible() &&
              !w.windowFlags().testFlag(Qt::WindowStaysOnTopHint),
          "restore normal window after PiP");
    key(Qt::Key_P, Qt::ControlModifier);
    check(w.size() == savedSize &&
              (w.pos() - savedPoint).manhattanLength() < 12,
          "remember PiP size and location");
    key(Qt::Key_F);
    check(w.isFullScreen() && !mini->isVisible(), "PiP to fullscreen");
    key(Qt::Key_P, Qt::ControlModifier);
    check(!w.isFullScreen() && mini->isVisible(), "fullscreen to PiP");
    w.findChild<QPushButton *>("miniBack")->click();
    QTest::qWait(300);
    check(list->isVisible() && !mini->isVisible(),
          "return playlist from PiP toolbar");
    check(w.size() == oldSize, "return from PiP toolbar");
    list->setCurrentRow(1);
    key(Qt::Key_Delete);
    check(list->count() == 1, "remove");
    const auto results = subtitles::parse(
        QJsonDocument::fromJson(
            R"({"data":[{"attributes":{"language":"sr","files":[{"file_id":7,"file_name":"Bomi.srt"}]}}]})")
            .object());
    check(results.size() == 1 && results.first().id == 7, "subtitle results");
    check(subtitles::searchUrl("A & B", "sr")
              .toEncoded()
              .endsWith("languages=sr&query=a+%26+b"),
          "search encoding");
    check(subtitles::valid(
              "\xef\xbb\xbf"
              "1\r\n00:00:01,000 --> 00:00:02,000\r\n<i>Tekst</i>\r\n") &&
              !subtitles::valid("00:00:01,000 --> 00:00:02,000") &&
              !subtitles::valid("00:00:02,000 --> 00:00:01,000\nTekst") &&
              !subtitles::valid("<html>00:00:01,000 --> 00:00:02,000</html>"),
          "subtitle validation");
    for (QString theme : {"simple", "modern", "GaN", "Standard"}) {
      for (auto a : w.findChildren<QAction *>())
        if (a->text() == theme)
          a->trigger();
      QTest::qWait(350);
      if (theme == "modern") {
        QPointer<QQuickWidget> old = w.findChild<QQuickWidget *>();
        key(Qt::Key_R, Qt::ControlModifier);
        check(!old && w.findChild<QQuickWidget *>(), "reload QML skin");
      }
      auto quick = w.findChild<QQuickWidget *>();
      bool ready = quick && quick->status() == QQuickWidget::Ready;
      if (ready && theme != "Standard") {
        auto panel = quick->rootObject();
        ready = quick->isVisible() && panel->property("theme") == theme &&
                panel->property("progress").toReal() > 0 &&
                quick->height() >= 32;
        auto item = panel->findChild<QQuickItem *>("toggle");
        if (item) {
          auto pt = item->mapToScene(item->boundingRect().center()).toPoint();
          QTest::mouseClick(quick, Qt::LeftButton, {}, pt);
          QTest::qWait(160);
          int flag = 1;
          mpv_get_property(h, "pause", MPV_FORMAT_FLAG, &flag);
          check(!flag, "QML play");
          QTest::mouseClick(quick, Qt::LeftButton, {}, pt);
          QTest::qWait(160);
        } else
          ready = false;
      } else if (ready)
        ready = !quick->isVisible();
      check(ready, qPrintable(theme));
    }
    QTimer::singleShot(350, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      auto tabs = d ? d->findChild<QTabWidget *>() : nullptr;
      check(tabs && tabs->count() == 7, "settings tabs");
      if (!d)
        return;
      auto preset = d->findChild<QPushButton *>("qualityPreset");
      if (preset)
        preset->click();
      auto mapping = d->findChild<QComboBox *>("tone-mapping");
      if (mapping)
        mapping->setCurrentText("bt.2390");
      auto target = d->findChild<QComboBox *>("hdrTarget");
      if (target)
        target->setCurrentIndex(1);
      auto edits = d->findChildren<QKeySequenceEdit *>();
      check(edits.size() > 40, "shortcut editor");
      for (auto edit : edits)
        if (edit->keySequence() == QKeySequence("T"))
          edit->setKeySequence(QKeySequence("F8"));
      auto buttons = d->findChild<QDialogButtonBox *>();
      if (buttons)
        buttons->button(QDialogButtonBox::Ok)->click();
      else
        d->reject();
    });
    key(Qt::Key_P);
    QTest::qWait(350);
    key(Qt::Key_F8);
    check(number("brightness") == 2, "custom shortcut");
    QTimer::singleShot(200, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      auto rows = d ? d->findChild<QTreeWidget *>() : nullptr;
      auto search = d ? d->findChild<QLineEdit *>() : nullptr;
      if (search)
        search->setText("F8");
      int shown = 0;
      if (rows)
        for (int i = 0; i < rows->topLevelItemCount(); ++i)
          if (!rows->topLevelItem(i)->isHidden())
            ++shown;
      check(shown == 1, "shortcut help finds custom key");
      if (d)
        d->reject();
    });
    key(Qt::Key_F1);
    QTimer::singleShot(300, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      check(d && d->windowTitle().contains("OpenSubtitles"), "online dialog");
      if (d)
        d->reject();
    });
    key(Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
    auto before = number("time-pos");
    w.close();
    QTest::qWait(150);
    check(!QSettings().value("recent").toStringList().isEmpty(), "history");
    w.show();
    w.load({argv[1]});
    QTest::qWait(1100);
    check(before > 3 && number("time-pos") >= before - 0.25, "resume");
    key(Qt::Key_M, Qt::ControlModifier | Qt::AltModifier);
    QTest::qWait(450);
    mpv_get_property(h, "pause", MPV_FORMAT_FLAG, &paused);
    check(paused, "pause minimized");
    w.showNormal();
    QTest::qWait(400);
    mpv_get_property(h, "pause", MPV_FORMAT_FLAG, &paused);
    check(!paused, "resume restored");
    check(sessions::series(QFileInfo("Film 2.mp4")).isEmpty() &&
              sessions::series(QFileInfo("Film 2.mp4"), true) == "film",
          "strict and loose episode grouping");
    auto dir = tmp.path() + "/Show";
    QDir().mkpath(dir);
    for (QString name : {"Show.S01E01", "Show.S01E02", "Show.S01E10",
                         "Show.S02E01", "Other.S01E02"})
      QFile::copy(argv[1], dir + "/" + name + ".mp4");
    w.load({dir + "/Show.S01E02.mp4"});
    QTest::qWait(850);
    check(list->count() == 3 && list->item(2)->text() == "Show.S01E10.mp4",
          "season sorting");
    check(number("playlist-pos") == 1 && list->currentRow() == 1,
          "selected episode");
    check(qAbs(number("sub-delay")) < 0.001, "isolated subtitle delay");
    auto msg = QDBusMessage::createMethodCall(
        "org.bomi.Player", "/org/bomi/Player", "org.bomi.Player", "Open");
    msg << QStringList{argv[2]} << true;
    auto reply = QDBusConnection::sessionBus().call(msg);
    QTest::qWait(400);
    check(reply.type() == QDBusMessage::ReplyMessage && list->count() == 4 &&
              number("playlist-pos") == 1,
          "enqueue in first window");
    w.load({argv[1]});
    QTest::qWait(850);
    check(qAbs(number("sub-delay") - 0.1) < 0.001, "restore subtitle delay");
    // All network fixtures are served on loopback. No public streams are
    // needed.
    QTcpServer server;
    check(server.listen(QHostAddress::LocalHost, 0), "local streaming server");
    auto base = QString("http://127.0.0.1:%1/").arg(server.serverPort());
    QByteArray m3u = "#EXTM3U\r\n#EXTINF:-1 group-title=\"TV\" "
                     "tvg-name=\"Example, TV\",Local TV\r\nmovie.mp4\r\n"
                     "#EXTINF:-1 radio=\"true\",Local "
                     "Radio\nradio.wav\nmovie.mp4\nfile:///tmp/example.mp4\n";
    auto parsed = streams::parse(m3u, QUrl(base + "list.m3u"));
    check(parsed.channels.size() == 2 &&
              parsed.channels.first().name == "Local TV" &&
              parsed.channels.last().group == "Radio" &&
              parsed.channels.last().url == base + "radio.wav",
          "M3U names, groups and relative URLs");
    check(streams::parse("#EXTM3U\n#EXT-X-TARGETDURATION:4\n#EXTINF:4,\n1.ts",
                         QUrl(base))
              .hls,
          "HLS detection");
    check(streams::youtube("www.youtube.com") && streams::youtube("youtu.be") &&
              !streams::youtube("notyoutube.com") &&
              streams::format("720").contains("height<=720"),
          "YouTube URL and quality");
    check(get("scale") == "ewa_lanczossharp" && get("dscale") == "spline36" &&
              get("cscale") == "spline36",
          "quality preset applied");
    check(get("tone-mapping") == "bt.2390" && get("target-trc") == "bt.1886" &&
              get("target-prim") == "bt.709",
          "SDR output applied");
    check(get("ytdl") == "yes", "mpv ytdl hook option");
    QFile fixture(argv[1]);
    check(fixture.open(QIODevice::ReadOnly), "HTTP fixture");
    auto movie = fixture.readAll();
    QByteArray radio;
    QDataStream wav(&radio, QIODevice::WriteOnly);
    wav.setByteOrder(QDataStream::LittleEndian);
    wav.writeRawData("RIFF", 4);
    wav << quint32(160000 + 36);
    wav.writeRawData("WAVEfmt ", 8);
    wav << quint32(16) << quint16(1) << quint16(1) << quint32(8000)
        << quint32(16000) << quint16(2) << quint16(16);
    wav.writeRawData("data", 4);
    wav << quint32(160000);
    radio.append(QByteArray(160000, '\0'));
    network.port = server.serverPort();
    QByteArray srt = "1\n00:00:01,000 --> 00:00:05,000\nTest\n";
    QByteArray hits =
        R"({"data":[{"attributes":{"language":"sr","files":[{"file_id":10}]}},{"attributes":{"language":"sr","moviehash_match":true,"files":[{"file_id":42}]}}]})";
    check(subtitles::exactMatch(hits, "sr") == 42 &&
              !subtitles::exactMatch(hits, "en"),
          "exact match and language");
    QPointer<QTcpSocket> held;
    bool hold = false;
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
      auto client = server.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, client, [&, client] {
        if (!client->peek(8192).contains("\r\n\r\n"))
          return;
        auto request = client->readAll();
        auto path = request.split(' ').value(1);
        bool isRadio = path == "/radio.wav", isList = path == "/list.m3u";
        auto data = isList ? m3u : isRadio ? radio : movie;
        auto type = isList    ? "audio/x-mpegurl"
                    : isRadio ? "audio/wav"
                              : "video/mp4";
        if (path.startsWith("/api/v1/subtitles?")) {
          if (hold) {
            held = client;
            return;
          }
          data = hits;
        } else if (path == "/api/v1/download")
          data = R"({"link":"https://example.invalid/test.srt"})";
        else if (path == "/test.srt")
          data = srt;
        auto range =
            QRegularExpression("Range: bytes=(\\d+)-",
                               QRegularExpression::CaseInsensitiveOption)
                .match(QString::fromLatin1(request));
        QByteArray reply = "HTTP/1.1 ";
        if (range.hasMatch()) {
          auto start = range.captured(1).toInt();
          reply += "206 Partial Content\r\nContent-Range: bytes " +
                   QByteArray::number(start) + "-" +
                   QByteArray::number(data.size() - 1) + "/" +
                   QByteArray::number(data.size()) + "\r\n";
          data = data.mid(start);
        } else
          reply += "200 OK\r\n";
        reply += "Connection: close\r\nAccept-Ranges: bytes\r\nContent-Type: " +
                 QByteArray(type) +
                 "\r\nContent-Length: " + QByteArray::number(data.size()) +
                 "\r\n\r\n";
        client->write(reply + data);
        client->disconnectFromHost();
      });
    });
    check(network.calls.isEmpty(), "automatic lookup off by default");
    QSettings().setValue("auto-download", true);
    auto openCopy = [&](QString name) {
      auto path = tmp.filePath(name + ".mp4");
      QFile::copy(argv[1], path);
      w.load({path});
    };
    QDir(tmp.path()).mkdir("Subs");
    QFile side(tmp.filePath("Subs/Local.srp.srt"));
    check(side.open(QIODevice::WriteOnly), "create subtitle fixture");
    side.write(srt);
    side.close();
    openCopy("Local");
    bool localLoaded = QTest::qWaitFor(
        [&] {
          return get("current-tracks/sub/external-filename") == side.fileName();
        },
        3500);
    check(localLoaded && network.calls.isEmpty(),
          "local subtitles before network");
    QTest::qWait(400);
    mpv_set_property_string(h, "sid", "no");
    QTest::qWait(450);
    w.load({argv[1]});
    check(QTest::qWaitFor(
              [&] { return get("path") == argv[1] && get("time-pos") != ""; },
              3500),
          "switch after subtitle opt-out");
    check(side.rename(tmp.filePath("Moved.srt")), "move subtitle fixture");
    openCopy("Local");
    check(QTest::qWaitFor(
              [&] {
                return get("path") == tmp.filePath("Local.mp4") &&
                       number("time-pos") > 1;
              },
              4000) &&
              network.calls.isEmpty() && get("sid") == "no",
          "subtitle opt-out prevents network fallback");
    QSettings().setValue("auto-download", false);
    openCopy("Later");
    check(QTest::qWaitFor(
              [&] {
                return get("path") == tmp.filePath("Later.mp4") &&
                       number("time-pos") > 0.6;
              },
              3500),
          "initial playback without subtitles");
    w.load({argv[1]});
    QTest::qWait(750);
    auto later = tmp.filePath("Subs/Later.sr.srt");
    check(side.copy(later), "add later subtitle fixture");
    openCopy("Later");
    check(QTest::qWaitFor(
              [&] {
                return get("current-tracks/sub/external-filename") == later;
              },
              3500),
          "new subtitle after previous playback without tracks");
    QSettings().setValue("auto-download", true);
    hold = true;
    openCopy("Delayed");
    bool received = QTest::qWaitFor([&] { return !held.isNull(); }, 3500);
    w.load({argv[1]});
    check(QTest::qWaitFor(
              [&] { return get("path") == argv[1] && number("time-pos") >= 0; },
              3500),
          "switch media before delayed reply");
    if (held) {
      held->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                  QByteArray::number(hits.size()) + "\r\n\r\n" + hits);
      held->disconnectFromHost();
    }
    QTest::qWait(150);
    check(received && network.calls.size() == 1 &&
              !QFileInfo::exists(tmp.filePath("Delayed.sr.srt")),
          "skip stale lookup");
    hold = false;
    network.calls.clear();
    openCopy("Download");
    QFile saved(tmp.filePath("Download.sr.srt"));
    auto selected = [&] {
      return get("current-tracks/sub/external-filename") == saved.fileName();
    };
    bool loaded = QTest::qWaitFor(selected, 3500);
    check(saved.open(QIODevice::ReadOnly) && saved.readAll() == srt,
          "automatic SRT download");
    check(loaded, "automatic SRT playback");
    check(network.calls.size() == 3 &&
              network.calls.first().url().query() ==
                  "languages=sr&moviehash=" +
                      subtitles::movieHash(tmp.filePath("Download.mp4")) &&
              network.calls.at(1).rawHeader("Api-Key") == "fixture" &&
              !network.calls.last().hasRawHeader("Api-Key"),
          "hash query and private API key");
    QSettings().setValue("auto-download", false);
    auto recent = QSettings().value("recent");
    QTimer::singleShot(250, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!d) {
        check(false, "network dialog");
        return;
      }
      auto rows = d->findChild<QTreeWidget *>("stations");
      d->findChild<QLineEdit *>("streamUrl")->setText(base + "list.m3u");
      d->findChild<QPushButton *>("loadRemote")->click();
      check(
          QTest::qWaitFor([&] { return rows->topLevelItemCount() == 2; }, 3500),
          "remote M3U import");
      d->findChild<QComboBox *>("streamGroups")->setCurrentText("Radio");
      d->findChild<QLineEdit *>("streamSearch")->setText("local");
      check(rows->currentItem() &&
                rows->currentItem()->text(0) == "Local Radio",
            "channel search");
      if (!rows->currentItem()) {
        d->reject();
        return;
      }
      QTimer::singleShot(150, d, [&] {
        auto prompt =
            qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        if (prompt)
          prompt->accept();
      });
      d->findChild<QPushButton *>("favoriteChannel")->click();
      check(QSettings().value("stations").toList().size() == 1,
            "favorite radio");
      check(rows->currentItem() &&
                rows->currentItem()->text(0).contains("Local Radio") &&
                d->findChild<QComboBox *>("streamGroups")->currentText() ==
                    "Radio",
            "preserve station after favorite");
      d->findChild<QPushButton *>("playChannel")->click();
    });
    key(Qt::Key_U, Qt::ControlModifier);
    check(QTest::qWaitFor(
              [&] {
                return get("path") == base + "radio.wav" &&
                       number("time-pos") > 0.1 &&
                       w.windowTitle().contains("Local Radio");
              },
              4000),
          "HTTP radio playback");
    w.load({base + "movie.mp4"});
    check(QTest::qWaitFor(
              [&] {
                return get("path") == base + "movie.mp4" &&
                       number("dwidth") == 320 && number("time-pos") > 0.1;
              },
              4000),
          "HTTP video playback");
    check(get("cache") == "yes" &&
              number("demuxer-max-bytes") == 32 * 1024 * 1024,
          "network cache overrides local cache");
    check(QSettings().value("recent") == recent,
          "exclude streams from history");
    if (argc == 4) {
      w.load({argv[3]});
      check(QTest::qWaitFor(
                [&] {
                  return number("video-params/w") == 3840 &&
                         number("video-params/h") == 2160 &&
                         number("time-pos") > 0.15;
                },
                6000),
            "4K HEVC playback");
      qInfo() << "4K" << get("hwdec-current") << get("video-params/pixelformat")
              << get("video-params/gamma") << get("video-params/primaries");
      check(get("video-params/gamma") == "pq" &&
                get("video-params/primaries") == "bt.2020",
            "PQ BT.2020 input");
      QTimer::singleShot(200, &w, [&] {
        auto box =
            qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        check(box && box->text().contains("HDR PQ"),
              "HDR playback information");
        if (box)
          box->accept();
      });
      key(Qt::Key_Tab);
    }
    auto nested = dir + "/Films";
    QDir().mkpath(nested);
    QFile::copy(argv[1], nested + "/Movie.mp4");
    QImage cover(100, 150, QImage::Format_RGB32);
    cover.fill(Qt::blue);
    check(cover.save(nested + "/Movie.png"), "library cover fixture");
    QSettings().setValue("libraryFolders", QStringList{dir, nested});
    auto episode = dir + "/Show.S01E02.mp4";
    auto posKey =
        "positions/" +
        QCryptographicHash::hash(episode.toUtf8(), QCryptographicHash::Sha256)
            .toHex();
    QSettings().setValue(posKey, 5);
    QTimer::singleShot(200, &w, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      auto tree = d ? d->findChild<QTreeWidget *>() : nullptr;
      auto filter = d ? d->findChild<QComboBox *>("libraryFilter") : nullptr;
      auto order = d ? d->findChild<QComboBox *>("libraryOrder") : nullptr;
      auto search = d ? d->findChild<QLineEdit *>() : nullptr;
      bool ready = tree && filter && order && search &&
                   QTest::qWaitFor([&] { return tree->isEnabled(); }, 4000);
      check(ready, "library scan");
      if (!ready) {
        if (d)
          d->reject();
        return;
      }
      check(tree->topLevelItemCount() == 4, "movie and three season groups");
      search->setText("movie");
      auto poster = d->findChild<QLabel *>("libraryPoster");
      check(tree->topLevelItemCount() == 1 && poster &&
                !poster->pixmap().isNull(),
            "recursive scan, deduplication and local poster");
      auto favorite = d->findChild<QPushButton *>("libraryFavorite");
      favorite->click();
      search->clear();
      filter->setCurrentIndex(4);
      check(tree->topLevelItemCount() == 1 && tree->currentItem() &&
                tree->currentItem()->text(0) == "Movie",
            "library favorites");
      favorite->click();
      check(tree->topLevelItemCount() == 0 && !favorite->isEnabled(),
            "remove library favorite");
      filter->setCurrentIndex(0);
      search->setText("movie");
      d->findChild<QPushButton *>("libraryMark")->click();
      search->clear();
      filter->setCurrentIndex(2);
      check(tree->topLevelItemCount() == 1 && tree->currentItem() &&
                tree->currentItem()->text(0) == "Movie",
            "watched filter");
      filter->setCurrentIndex(0);
      search->setText("Show.S01");
      order->setCurrentIndex(1);
      auto group = tree->topLevelItem(0);
      check(group && group->childCount() == 3 &&
                group->child(0)->text(0) == "Show.S01E10",
            "library search and numeric descending sort");
      filter->setCurrentIndex(1);
      check(tree->currentItem() &&
                tree->currentItem()->text(0) == "Show.S01E02",
            "continue filter");
      auto play = d->findChild<QPushButton *>("libraryPlay");
      if (play && play->isEnabled())
        play->click();
      else
        d->reject();
    });
    key(Qt::Key_L, Qt::ControlModifier);
    check(QTest::qWaitFor(
              [&] { return get("path") == episode && number("time-pos") >= 5; },
              4000),
          "resume from library");
    check(number("demuxer-max-bytes") == 16 * 1024 * 1024,
          "local cache restored after HTTP");
    auto first = tmp.filePath("First.srt"), second = tmp.filePath("Second.srt");
    check(QFile::copy(side.fileName(), first) &&
              QFile::copy(side.fileName(), second),
          "batch subtitle fixtures");
    auto beforeTracks = number("track-list/count");
    w.load({first, second});
    check(QTest::qWaitFor(
              [&] {
                return number("track-list/count") == beforeTracks + 2 &&
                       get("current-tracks/sub/external-filename") == first;
              },
              3000),
          "add two subtitles and select first");
    auto mainDelay = number("sub-delay");
    auto secondId =
        get(("track-list/" + QByteArray::number(int(beforeTracks) + 1) + "/id")
                .constData())
            .toUtf8();
    check(!secondId.isEmpty() &&
              mpv_set_property_string(h, "secondary-sid",
                                      secondId.constData()) >= 0 &&
              trigger("Podešavanje drugog titla", "Kašnjenje 100 ms +") &&
              qAbs(number("secondary-sub-delay") - 0.1) < 0.001 &&
              number("sub-delay") == mainDelay,
          "independent secondary subtitle timing");
    check(trigger("Titl", "Ponovo učitaj sve spoljne titlove") &&
              number("track-list/count") == beforeTracks + 2,
          "reload external subtitles");
    check(trigger("Titl", "Ukloni sve spoljne titlove") &&
              number("track-list/count") == beforeTracks &&
              QFileInfo::exists(first) && QFileInfo::exists(second),
          "unload external tracks without deleting files");
    check(trigger("Alatke", "Zatvori posle poslednjeg fajla"),
          "enable playlist auto-exit");
    auto part1 = tmp.filePath("Prvi deo.mp4"),
         part2 = tmp.filePath("Drugi deo.mp4");
    QFile::copy(argv[2], part1);
    QFile::copy(argv[2], part2);
    w.load({part1, part2});
    check(QTest::qWaitFor(
              [&] { return get("path") == part1 && number("time-pos") > 0; },
              3500),
          "first item starts");
    check(QTest::qWaitFor(
              [&] { return get("path") == part2 && number("time-pos") > 0; },
              5000) &&
              w.isVisible(),
          "keep window open between playlist items");
    check(QTest::qWaitFor([&] { return !w.isVisible(); }, 5000),
          "close after final item");
    auto finalId =
        QCryptographicHash::hash(part2.toUtf8(), QCryptographicHash::Sha256)
            .toHex();
    check(QSettings().value("watched/" + finalId).toBool() &&
              !QSettings().contains("positions/" + finalId),
          "save completion before closing");
    w.close();
  }
  mpv_terminate_destroy(h);
  return errors;
}
