// SPDX-License-Identifier: GPL-2.0-or-later
namespace sessions {
QString series(const QFileInfo &file, bool allowNumbered) {
  // Keep the season, ignore episode title and release tags.
  auto name = file.completeBaseName().toCaseFolded();
  name.replace(QRegularExpression("[._ -]+"), " ");
  static const QRegularExpression tagged(
      R"(^(.*?)\b(?:s(\d{1,2})\s*e\s*|([0-9]{1,2})x|ep(?:isode|izoda)?\s*|e)(\d{1,4})\b)");
  auto match = tagged.match(name);
  if (match.hasMatch())
    return match.captured(1).trimmed() + "#" +
           QString::number((match.captured(2) + match.captured(3)).toInt());
  if (!allowNumbered)
    return {};
  static const QRegularExpression numbered(R"(^(.+?)\s+(\d{1,3})$)");
  match = numbered.match(name);
  return match.hasMatch() ? match.captured(1) : QString();
}
QStringList folder(const QDir &dir, QString group, QString type,
                   bool allowNumbered) {
  QStringList paths;
  QMimeDatabase db;
  for (auto file :
       dir.entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort)) {
    if (!group.isEmpty() && series(file, allowNumbered) != group)
      continue;
    auto mime = db.mimeTypeForFile(file, QMimeDatabase::MatchExtension).name();
    if (!mime.startsWith("audio/") && !mime.startsWith("video/"))
      continue;
    if (!type.isEmpty() && !mime.startsWith(type))
      continue;
    if (QStringList{"m3u", "m3u8", "pls"}.contains(file.suffix().toLower()))
      continue;
    paths << file.absoluteFilePath();
  }
  QCollator order{QLocale(QLocale::English)};
  order.setNumericMode(true);
  order.setCaseSensitivity(Qt::CaseInsensitive);
  std::sort(paths.begin(), paths.end(), order);
  return paths;
}
QStringList normalize(QStringList paths) {
  for (auto &path : paths) {
    if (path.startsWith("file:"))
      path = QUrl(path).toLocalFile();
    if (QFileInfo::exists(path))
      path = QFileInfo(path).absoluteFilePath();
  }
  return paths;
}
static bool forward(WindowRequest &request, const QStringList &paths,
                    bool append) {
  auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected())
    return false;
  QString service = "org.bomi.Player", object = "/org/bomi/Player";
  if (bus.registerService(service)) {
    if (!bus.registerObject(object, &request, QDBusConnection::ExportAllSlots))
      bus.unregisterService(service);
    return false;
  }
  auto msg = QDBusMessage::createMethodCall(service, object, service, "Open");
  msg << paths << append;
  return bus.call(msg, QDBus::Block, 4000).type() == QDBusMessage::ReplyMessage;
}
} // namespace sessions

void Player::openRequest(QStringList paths, bool append) {
  if (!isVisible() || isMinimized())
    showNormal();
  raise();
  activateWindow();
  if (paths.isEmpty())
    return;
  if (append && list->count()) {
    for (auto path : paths)
      command({"loadfile", path.toUtf8(), "append"});
    setPlaylistVisible(true);
  } else
    load(paths);
}

bool Player::hasSubtitleTrack() {
  for (int i = 0; i < number("track-list/count"); ++i)
    if (value("track-list/" + QByteArray::number(i) + "/type") == "sub")
      return true;
  return false;
}
void Player::restoreSession() {
  QFileInfo file(current);
  const QString identity =
      QString::number(file.size()) + "/" +
      QString::number(file.lastModified().toMSecsSinceEpoch());
  const auto key = identityKey(current);
  if (prefs.contains(key) && prefs.value(key).toString() != identity) {
    prefs.remove(positionKey(current));
    prefs.remove(trackKey(current));
    prefs.remove(watchedKey(current));
  }
  prefs.setValue(key, identity);
  hadSubtitles = hasSubtitleTrack();
  restoreTracks();
  if (prefs.value("resume", true).toBool())
    pendingResume = prefs.value(positionKey(current)).toDouble();
}
void Player::tryResume() {
  if (!(pendingResume > 0) || value("path") != current)
    return;
  double duration = number("duration");
  if (duration <= 0 && number("time-pos") < 1)
    return;
  double saved = std::exchange(pendingResume, 0.);
  // Do not jump late on unseekable media or after the user has moved on.
  if (duration <= 0 || number("time-pos") >= 1)
    return;
  if (saved >= duration) {
    prefs.remove(positionKey(current));
    return;
  }
  if (value("seekable") == "yes")
    command({"seek", QByteArray::number(saved), "absolute+exact"});
}
void Player::restoreTracks() {
  if (current.isEmpty() || !prefs.value("rememberTracks", true).toBool())
    return;
  auto data = prefs.value(trackKey(current)).toMap();
  subtitleOff = data.value("subtitleOff").toBool();
  for (auto k : {"audio-delay", "sub-delay", "sub-visibility"}) {
    if (data.contains(k))
      command({"set", k, data.value(k).toByteArray()});
  }
  for (auto k : {"aid", "sid"}) {
    auto id = data.value(k).toString();
    if (id.isEmpty())
      continue;
    QString type = QString(k) == "aid" ? "audio" : "sub";
    auto external = data.value(type).toString();
    if (id == "no") {
      if (type == "sub" && !subtitleOff && !hadSubtitles)
        continue;
      command({"set", k, "no"});
      continue;
    }
    bool found = false;
    for (int i = 0; i < number("track-list/count"); ++i) {
      auto p = "track-list/" + QByteArray::number(i) + "/";
      if (value(p + "type") != type)
        continue;
      if (!external.isEmpty() ? value(p + "external-filename") == external
                              : value(p + "id") == id) {
        command({"set", k, value(p + "id").toUtf8()});
        found = true;
        break;
      }
    }
    if (!found && !external.isEmpty() && QFileInfo(external).isFile())
      command({type == "sub" ? "sub-add" : "audio-add", external.toUtf8(),
               "select"});
  }
}
void Player::captureTracks() {
  if (current.isEmpty() || !prefs.value("rememberTracks", true).toBool() ||
      value("path") != current)
    return;
  for (auto k : {"audio-delay", "sub-delay", "sub-visibility", "aid", "sid"}) {
    auto v = value(k);
    if (QString(k) == "sid") {
      if (v.toInt() > 0) {
        hadSubtitles = true;
        subtitleOff = false;
      } else if (v == "no" && hadSubtitles)
        subtitleOff = true;
      tracksState["subtitleOff"] = subtitleOff;
      if (!subtitleOff && v == "no") {
        tracksState.remove(k);
        continue;
      }
    }
    if (!v.isEmpty())
      tracksState[k] = v;
  }
  for (auto type : {"audio", "sub"}) {
    auto path =
        value(QByteArray("current-tracks/") + type + "/external-filename");
    if (QFileInfo(path).isFile())
      tracksState[type] = QFileInfo(path).absoluteFilePath();
    else
      tracksState.remove(type);
  }
}
void Player::setTray() {
  if (!tray) {
    tray = new QSystemTrayIcon(windowIcon(), this);
    auto menu = new QMenu(this);
    menu->addAction("Prikaži Bomi", this, [this] { openRequest({}, false); });
    menu->addAction("Pokreni / pauziraj", this, [this] { toggle(); });
    menu->addAction("Prethodni", this, [this] { command({"playlist-prev"}); });
    menu->addAction("Sledeći", this, [this] { command({"playlist-next"}); });
    menu->addSeparator();
    menu->addAction("Izlaz", this, [this] { close(); });
    tray->setContextMenu(menu);
    connect(tray, &QSystemTrayIcon::activated, this, [this](auto reason) {
      if (reason == QSystemTrayIcon::Trigger) {
        if (isVisible() && !isMinimized())
          hide();
        else
          openRequest({}, false);
      } else if (reason == QSystemTrayIcon::MiddleClick)
        toggle();
    });
  }
  tray->setToolTip(windowTitle());
  tray->setVisible(prefs.value("tray", true).toBool() &&
                   QSystemTrayIcon::isSystemTrayAvailable());
}
