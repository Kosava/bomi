// SPDX-License-Identifier: GPL-2.0-or-later
// The D-Bus interfaces are shared with the original Bomi player.
namespace mpris {
static const QString path = "/org/mpris/MediaPlayer2";
static const QString iface = "org.mpris.MediaPlayer2.Player";
RootObject::RootObject(QObject *parent) : QObject(parent) {
  auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected())
    return;
  m_mp2 = new MediaPlayer2(this);
  m_player = new Player(this);
  if (!bus.registerObject(path, this, QDBusConnection::ExportAdaptors))
    return;
  m_name = "org.mpris.MediaPlayer2.bomi";
  if (!bus.registerService(m_name)) {
    m_name += ".instance" + QString::number(QCoreApplication::applicationPid());
    if (!bus.registerService(m_name))
      m_name.clear();
  }
}
RootObject::~RootObject() {
  auto bus = QDBusConnection::sessionBus();
  if (!m_name.isEmpty())
    bus.unregisterService(m_name);
  bus.unregisterObject(path);
}
struct MediaPlayer2::Data {
  QWidget *w;
};
MediaPlayer2::MediaPlayer2(QObject *root)
    : QDBusAbstractAdaptor(root),
      d(new Data{static_cast<QWidget *>(root->parent())}) {}
MediaPlayer2::~MediaPlayer2() { delete d; }
bool MediaPlayer2::isFullScreen() const { return d->w->isFullScreen(); }
void MediaPlayer2::setFullScreen(bool on) {
  on ? d->w->showFullScreen() : d->w->showNormal();
}
QStringList MediaPlayer2::supportedUriSchemes() const {
  return {"file", "http", "https"};
}
QStringList MediaPlayer2::supportedMimeTypes() const {
  return {"audio/mpeg", "audio/flac",       "audio/ogg",
          "video/mp4",  "video/x-matroska", "video/webm"};
}
void MediaPlayer2::Raise() {
  if (d->w->isMinimized())
    d->w->showNormal();
  d->w->raise();
  d->w->activateWindow();
}
void MediaPlayer2::Quit() { d->w->close(); }
struct Player::Data {
  ::Player *w;
  QVariantMap last;
};
Player::Player(QObject *root)
    : QDBusAbstractAdaptor(root),
      d(new Data{static_cast<::Player *>(root->parent()), {}}) {
  d->w->media = this;
  connect(&d->w->timer, &QTimer::timeout, this, [this] {
    QVariantMap props{{"PlaybackStatus", playbackStatus()},
                      {"Rate", rate()},
                      {"Metadata", metaData()},
                      {"Volume", volume()},
                      {"LoopStatus", loopStatus()},
                      {"Shuffle", isShuffled()},
                      {"CanGoNext", hasNext()},
                      {"CanGoPrevious", hasPrevious()},
                      {"CanSeek", isSeekable()}};
    QVariantMap changed;
    for (auto it = props.cbegin(); it != props.cend(); ++it)
      if (it.value() != d->last.value(it.key()))
        changed.insert(it.key(), it.value());
    if (changed.isEmpty())
      return;
    d->last = props;
    auto msg = QDBusMessage::createSignal(
        path, "org.freedesktop.DBus.Properties", "PropertiesChanged");
    msg << iface << changed << QStringList{};
    QDBusConnection::sessionBus().send(msg);
  });
}
Player::~Player() { delete d; }
QString Player::playbackStatus() const {
  return d->w->idle                      ? "Stopped"
         : d->w->value("pause") == "yes" ? "Paused"
                                         : "Playing";
}
QString Player::loopStatus() const {
  return d->w->value("loop-file") == "inf"       ? "Track"
         : d->w->value("loop-playlist") == "inf" ? "Playlist"
                                                 : "None";
}
void Player::setLoopStatus(const QString &s) {
  d->w->command({"set", "loop-file", s == "Track" ? "inf" : "no"});
  d->w->command({"set", "loop-playlist", s == "Playlist" ? "inf" : "no"});
}
double Player::rate() const { return d->w->number("speed", 1); }
void Player::setRate(double s) {
  if (s == 0)
    Pause();
  else if (s >= minRate() && s <= maxRate())
    d->w->command({"set", "speed", QByteArray::number(s)});
}
bool Player::isShuffled() const { return d->w->shuffled; }
void Player::setShuffled(bool s) {
  if (s != isShuffled())
    d->w->command({s ? "playlist-shuffle" : "playlist-unshuffle"});
}
QVariantMap Player::metaData() const {
  if (d->w->idle)
    return {};
  auto id = d->w->value("playlist/" + QByteArray::number(d->w->playing) + "/id")
                .toLongLong();
  return {{"mpris:trackid", QVariant::fromValue(QDBusObjectPath(
                                "/bomi/track/" + QString::number(id)))},
          {"mpris:length", qint64(d->w->number("duration") * 1000000)},
          {"xesam:title", d->w->value("media-title")}};
}
double Player::volume() const { return d->w->volume->value() / 100.; }
void Player::setVolume(double v) {
  if (std::isfinite(v))
    d->w->volume->setValue(qRound(qBound(0., v, 1.) * 100));
}
qint64 Player::time() const { return d->w->number("time-pos") * 1000000; }
bool Player::hasNext() const { return d->w->playing + 1 < d->w->list->count(); }
bool Player::hasPrevious() const { return d->w->playing > 0; }
bool Player::isPlayable() const { return d->w->list->count() > 0; }
bool Player::isPausable() const { return !d->w->idle; }
bool Player::isSeekable() const { return d->w->value("seekable") == "yes"; }
void Player::Next() { d->w->command({"playlist-next"}); }
void Player::Previous() { d->w->command({"playlist-prev"}); }
void Player::Pause() {
  if (isPausable())
    d->w->command({"set", "pause", "yes"});
}
void Player::PlayPause() {
  if (isPlayable())
    d->w->toggle();
}
void Player::Stop() { d->w->command({"stop", "keep-playlist"}); }
void Player::Play() {
  if (d->w->idle) {
    if (isPlayable())
      d->w->toggle();
  } else
    d->w->command({"set", "pause", "no"});
}
void Player::Seek(qint64 offset) {
  if (isSeekable())
    d->w->command({"seek", QByteArray::number(offset / 1e6), "relative+exact"});
}
void Player::SetPosition(const QDBusObjectPath &track, qint64 pos) {
  if (isSeekable() &&
      track == metaData().value("mpris:trackid").value<QDBusObjectPath>() &&
      pos >= 0 && pos / 1e6 <= d->w->number("duration"))
    d->w->command({"seek", QByteArray::number(pos / 1e6), "absolute+exact"});
}
void Player::OpenUri(const QString &uri) {
  QUrl u(uri);
  if (u.isLocalFile() || u.scheme() == "https" || u.scheme() == "http")
    d->w->load({uri});
}
} // namespace mpris
