// SPDX-License-Identifier: GPL-2.0-or-later
namespace playback {
static QString cacheKey(const QString &path) {
  auto scheme = QUrl(path).scheme().toLower();
  if (QStringList{"dvd", "dvdnav", "bd", "bluray", "cdda", "dvda"}.contains(
          scheme))
    return "cacheDisc";
  if (!scheme.isEmpty() && scheme != "file")
    return "cacheNetwork";
  return "cacheLocal";
}
static QByteArray channel(QString source) {
  if (source == "Oba")
    return "0.5*c0+0.5*c1";
  if (source == "Tišina")
    return "0*c0";
  return source == "Desni" ? "c1" : "c0";
}
static QByteArray stereoFilter(const QString &left, const QString &right) {
  if (left == "Levi" && right == "Desni")
    return {};
  return "aformat=channel_layouts=stereo,pan=stereo|c0=" + channel(left) +
         "|c1=" + channel(right);
}
static QByteArray navigation(int key) {
  switch (key) {
  case Qt::Key_Left:
    return "left";
  case Qt::Key_Right:
    return "right";
  case Qt::Key_Up:
    return "up";
  case Qt::Key_Down:
    return "down";
  case Qt::Key_Return:
  case Qt::Key_Enter:
    return "select";
  default:
    return {};
  }
}
} // namespace playback
void Player::configureSource() {
  // on_load runs for each playlist entry, including mpv's automatic advance.
  const auto key = playback::cacheKey(value("path"));
  auto local = [this](QByteArray name, QByteArray setting) {
    const int result = mpv_set_property_string(
        h, ("file-local-options/" + name).constData(), setting.constData());
    if (result < 0)
      qWarning() << "mpv" << name << mpv_error_string(result);
  };
  if (key == "cacheDisc" && prefs.value("discMenu", false).toBool())
    local("disc-menu", "yes");
  auto mode = prefs.value(key).toString();
  if (mode == "Isključeno")
    local("cache", "no");
  else if (QList<int>{16, 32, 64, 128, 256, 512}.contains(mode.toInt())) {
    local("demuxer-max-bytes", QByteArray::number(mode.toInt() * 1024 * 1024));
    local("cache", "yes");
  }
}

void Player::routeAudio(QString left, QString right) {
  const auto graph = playback::stereoFilter(left, right);
  if (route == graph)
    return;
  if (graph.isEmpty())
    command({"af", "remove", "@bomi_route"});
  else
    command({"af", "add", "@bomi_route:lavfi=[" + graph + "]"});
  route = graph;
}

void Player::mouseAction(QString action) {
  if (action == "Pauza")
    toggle();
  else if (action == "Bez zvuka")
    command({"cycle", "mute"});
  else if (action == "Ceo ekran")
    fullScreen(!isFullScreen());
  else if (action == "PiP")
    setMini(!mini);
  else if (action == "Prethodni")
    command({"playlist-prev"});
  else if (action == "Sledeći")
    command({"playlist-next"});
  else if (action == "Nazad" || action == "Napred")
    command({"seek",
             QByteArray::number((action == "Nazad" ? -1 : 1) *
                                prefs.value("jump5", 5).toInt()),
             "relative+exact"});
}

void Player::chooseSubtitles() {
  if (idle) {
    title->setText("Najpre otvori video.");
    return;
  }
  auto paths = QFileDialog::getOpenFileNames(
      this, "Otvori titlove", {},
      "Titlovi (*.srt *.ass *.ssa *.vtt *.sub *.idx *.smi);;Svi fajlovi (*)");
  addSubtitles(paths);
}
void Player::addSubtitles(QStringList paths) {
  if (paths.isEmpty() || idle)
    return;
  paths.removeDuplicates();
  subtitle(paths.takeFirst());
  for (auto path : paths)
    command({"sub-add", path.toUtf8(), "auto"});
}
void Player::externalSubtitles(bool remove) {
  QList<QByteArray> ids;
  for (int i = 0; i < number("track-list/count"); ++i) {
    auto prefix = "track-list/" + QByteArray::number(i) + "/";
    if (value(prefix + "type") == "sub" && value(prefix + "external") == "yes")
      ids.prepend(value(prefix + "id").toUtf8());
  }
  if (ids.isEmpty()) {
    title->setText("Nema spoljnih titlova.");
    return;
  }
  ++subtitleGeneration;
  for (auto id : ids)
    command({remove ? "sub-remove" : "sub-reload", id});
}

void Player::discMenus(QMenu *menu) {
  auto editions = menu->addMenu("Izdanja i naslovi");
  connect(editions, &QMenu::aboutToShow, this, [this, editions] {
    editions->clear();
    for (int i = 0; i < number("edition-list/count"); ++i) {
      auto prefix = "edition-list/" + QByteArray::number(i) + "/";
      auto id = value(prefix + "id");
      auto name = value(prefix + "title");
      if (id.isEmpty())
        id = QString::number(i);
      if (name.isEmpty())
        name = QString("Naslov %1").arg(i + 1);
      auto action =
          editions->addAction(name.replace("&", "&&"), this, [this, id] {
            command({"set", "edition", id.toUtf8()});
          });
      action->setCheckable(true);
      action->setChecked(value("current-edition") == id);
    }
    if (editions->isEmpty())
      editions->addAction("Nema dostupnih izdanja")->setEnabled(false);
  });
  auto nav = menu->addMenu("Navigacija diska");
  for (auto [name, op] : {std::pair{"Glavni meni", "menu"},
                          {"Meni naslova", "title-menu"},
                          {"Iskačući meni / poglavlja", "popup"},
                          {"DVD • zvuk", "audio-menu"},
                          {"DVD • titlovi", "sub-menu"},
                          {"DVD • ugao", "angle-menu"},
                          {"Gore", "up"},
                          {"Dole", "down"},
                          {"Levo", "left"},
                          {"Desno", "right"},
                          {"Potvrdi", "select"}})
    nav->addAction(name, this, [this, op] {
      if (idle || playback::cacheKey(value("path")) != "cacheDisc") {
        title->setText("Najpre otvori DVD ili Blu-ray.");
        return;
      }
      command({"discnav", op});
    });
}
bool Player::event(QEvent *e) {
  if (e->type() == QEvent::ShortcutOverride || e->type() == QEvent::KeyPress) {
    auto key = static_cast<QKeyEvent *>(e);
    auto op = playback::navigation(key->key());
    if (!op.isEmpty() && key->modifiers() == Qt::NoModifier && !idle &&
        value("disc-menu-active") == "yes") {
      e->accept();
      if (e->type() == QEvent::KeyPress)
        command({"discnav", op});
      return true;
    }
  }
  return QWidget::event(e);
}
