// SPDX-License-Identifier: GPL-2.0-or-later
#define main bomiMain
#include "main.cpp"
#undef main
#include <QtTest/QTest>
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  std::setlocale(LC_NUMERIC, "C");
  QTemporaryDir tmp;
  if (!tmp.isValid() || argc != 3)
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
      "audio-delay,sub-delay,aid,sid,sub-visibility,video-crop");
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
    Player w(h);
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
    key(Qt::Key_Escape);
    check(!w.isFullScreen(), "escape");
    check(list->isVisible(), "restore playlist");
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
    check(subtitles::valid("00:00:01,000 --> 00:00:02,000") &&
              !subtitles::valid("<html>"),
          "subtitle validation");
    for (QString theme : {"simple", "modern", "GaN", "Standard"}) {
      for (auto a : w.findChildren<QAction *>())
        if (a->text() == theme)
          a->trigger();
      QTest::qWait(350);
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
    w.showMinimized();
    QTest::qWait(450);
    mpv_get_property(h, "pause", MPV_FORMAT_FLAG, &paused);
    check(paused, "pause minimized");
    w.showNormal();
    QTest::qWait(400);
    mpv_get_property(h, "pause", MPV_FORMAT_FLAG, &paused);
    check(!paused, "resume restored");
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
    w.close();
  }
  mpv_terminate_destroy(h);
  return errors;
}
