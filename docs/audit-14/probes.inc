// SPDX-License-Identifier: GPL-2.0-or-later
// Include inside test.cpp immediately after the "get" helper, in a scratch
// tree.
{
  auto p = tmp.filePath("Chosen.mp4");
  auto other = tmp.filePath("Other.mp4");
  auto sub = tmp.filePath("Subs/Chosen.sr.srt");
  QDir(tmp.path()).mkdir("Subs");
  check(QFile::copy(argv[1], p) && QFile::copy(argv[1], other) &&
            QFile::copy(QFileInfo(argv[1]).dir().filePath("scan.srt"), sub),
        "probe fixtures");
  auto loaded = [&](QString file) {
    w.load({file});
    return QTest::qWaitFor(
        [&] { return get("path") == file && number("time-pos") > 0.1; }, 4000);
  };
  check(loaded(p) && QTest::qWaitFor(
                         [&] {
                           return get("current-tracks/sub/external-filename") ==
                                  sub;
                         },
                         3500),
        "picked up Subs/ sidecar");
  mpv_set_property_string(h, "sid", "no");
  QTest::qWait(700);
  auto suffix =
      QCryptographicHash::hash(p.toUtf8(), QCryptographicHash::Sha256).toHex();
  check(loaded(other), "switch to other file");
  auto sid =
      QSettings().value("tracks/" + suffix).toMap().value("sid").toString();
  qInfo() << "persisted sid" << sid;
  check(loaded(p), "reopen first file");
  QTest::qWait(1200);
  qInfo() << "reopened sid" << get("sid")
          << get("current-tracks/sub/external-filename");
  check(sid == "no" && get("sid") == "no", "respect saved subtitle opt-out");
  QSettings().setValue("history", false);
  auto recent = QSettings().value("recent");
  auto priv = tmp.filePath("Private.mp4");
  QFile::copy(argv[1], priv);
  check(loaded(priv) && loaded(other) && QSettings().value("recent") == recent,
        "history disabled on next file");
  QSettings().setValue("history", true);
  auto stale = tmp.filePath("Stale.mp4");
  QFile::copy(argv[1], stale);
  auto k = "positions/" +
           QCryptographicHash::hash(stale.toUtf8(), QCryptographicHash::Sha256)
               .toHex();
  check(loaded(stale), "load longer original");
  mpv_command_string(h, "seek 8 absolute+exact");
  check(QTest::qWaitFor([&] { return number("time-pos") >= 8; }, 3000),
        "seek original");
  QTest::qWait(450);
  check(loaded(other) && QSettings().value(k).toDouble() > 2,
        "save long resume point");
  check(QFile::rename(stale, tmp.filePath("Old.mp4")) &&
            QFile::copy(argv[2], stale),
        "shorter replacement at same path");
  w.load({stale});
  QTest::qWait(1150);
  qInfo() << "stale resume" << get("path") << get("time-pos")
          << get("idle-active");
  check(get("path") == stale && number("time-pos") > 0 &&
            get("idle-active") == "no",
        "recover from resume beyond duration");
  check(!QSettings().value("watched/" + k.mid(10)).toBool(),
        "replacement not marked watched");
  check(!subtitles::valid("<html>00:00:01,000 --> 00:00:02,000</html>"),
        "reject HTML with timestamp");
  auto result =
      streams::parse("#EXTM3U\n#EXTINF:-1,First\n#EXTGRP:TV\nnews.ts\n",
                     QUrl("https://example.invalid/dir/index.m3u"));
  check(result.channels.size() == 1 &&
            result.channels.first().url ==
                "https://example.invalid/dir/news.ts",
        "resolve remote channel");
  check(sessions::series(QFileInfo("Show.S01E01.mkv")) ==
            sessions::series(QFileInfo("Show.1x02.mkv")),
        "series formats match");
  check(sessions::series(QFileInfo("Film 2.mp4")).isEmpty(),
        "no false grouping numbered movies");
  auto more = tmp.filePath("More.mp4");
  QFile::copy(argv[1], more);
  w.load({p, other, more});
  QTest::qWait(850);
  check(mpv_command_string(h, "playlist-shuffle") == 0, "mpv accepts shuffle");
  QTest::qWait(400);
  check(remote.property("Shuffle").toBool(), "reflect mpv shuffle outside UI");
  auto path = tmp.filePath("Test.m3u");
  QFile playlist(path);
  if (playlist.open(QIODevice::WriteOnly)) {
    playlist.write((other + "\n" + more + "\n").toUtf8());
    playlist.close();
  }
  remote.setProperty("Shuffle", true);
  QTest::qWait(400);
  check(remote.property("Shuffle").toBool(), "enable shuffle by MPRIS");
  QByteArray filename = path.toUtf8();
  const char *loadlist[] = {"loadlist", filename.constData(), "replace",
                            nullptr};
  check(mpv_command(h, loadlist) == 0, "mpv accepts loadlist");
  QTest::qWait(800);
  check(list->count() == 2, "new playlist contains two entries");
  check(!remote.property("Shuffle").toBool(),
        "clear shuffle on playlist replacement");
  auto large = tmp.filePath("Library");
  QDir().mkpath(large);
  for (int i = 0; i < 5000; i++) {
    QFile stub(large + QString("/Movie-%1.mp4").arg(i));
    if (!stub.open(QIODevice::WriteOnly))
      break;
  }
  QSettings().setValue("libraryFolders", QStringList{large});
  QTimer::singleShot(100, &w, [&] {
    auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
    auto tree = d ? d->findChild<QTreeWidget *>() : nullptr;
    auto input = d ? d->findChild<QLineEdit *>() : nullptr;
    bool ready = tree && input &&
                 QTest::qWaitFor([&] { return tree->isEnabled(); }, 15000);
    check(ready && tree->topLevelItemCount() == 5000, "5000 library items");
    if (ready) {
      for (auto term : QStringList{"M", "Mo", "Mov", "Movie-49", ""}) {
        QElapsedTimer clock;
        clock.start();
        input->setText(term);
        qInfo() << "query" << term << "ms" << clock.elapsed() << "shown"
                << tree->topLevelItemCount();
      }
    }
    if (d)
      d->reject();
  });
  key(Qt::Key_L, Qt::ControlModifier);
  w.close();
}
