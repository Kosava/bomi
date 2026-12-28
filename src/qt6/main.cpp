// SPDX-License-Identifier: GPL-2.0-or-later
#include "panel.hpp"
#include "streams.hpp"
#include <QOpenGLFunctions>
#include <QOpenGLWidget>
#include <QQuickItem>
#include <QQuickWidget>
#include <QtConcurrent/QtConcurrentRun>
#include <QtDBus>
#include <QtNetwork>
#include <QtWidgets>
#include <clocale>
#include <memory>
#include <mpv/client.h>
#include <mpv/render_gl.h>

#include "../bomi/player/mpris.hpp"

namespace subtitles {
static const QStringList languages = {"sr", "hr", "bs", "en", "sl", "mk",
                                      "de", "fr", "es", "it", "ru"};
}
class Video : public QOpenGLWidget {
  mpv_render_context *render = nullptr;
  static void redraw(void *data) {
    auto v = static_cast<Video *>(data);
    QMetaObject::invokeMethod(v, [v] { v->update(); }, Qt::QueuedConnection);
  }
  void cleanup() {
    if (!render)
      return;
    makeCurrent();
    mpv_render_context_set_update_callback(render, nullptr, nullptr);
    mpv_render_context_free(render);
    render = nullptr;
    doneCurrent();
  }

public:
  mpv_handle *player;
  explicit Video(mpv_handle *h) : player(h) { setMinimumSize(320, 180); }
  ~Video() override {
    if (context())
      disconnect(context(), nullptr, this, nullptr);
    cleanup();
  }
  void initializeGL() override {
    mpv_opengl_init_params gl{
        [](void *, const char *name) {
          return reinterpret_cast<void *>(
              QOpenGLContext::currentContext()->getProcAddress(name));
        },
        nullptr};
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, (void *)MPV_RENDER_API_TYPE_OPENGL},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
        {}};
    int rc = mpv_render_context_create(&render, player, params);
    if (rc < 0)
      qFatal("mpv OpenGL: %s", mpv_error_string(rc));
    connect(context(), &QOpenGLContext::aboutToBeDestroyed, this,
            &Video::cleanup);
    mpv_render_context_set_update_callback(render, redraw, this);
  }
  void paintGL() override {
    if (!render)
      return;
    QSize pixels = size() * devicePixelRatioF();
    mpv_opengl_fbo fbo{int(defaultFramebufferObject()), pixels.width(),
                       pixels.height(), 0};
    int flip = 1;
    mpv_render_param args[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
                               {MPV_RENDER_PARAM_FLIP_Y, &flip},
                               {}};
    mpv_render_context_render(render, args);
  }
};

QString stamp(int t) {
  return QString("%1:%2:%3")
      .arg(t / 3600)
      .arg(t / 60 % 60, 2, 10, QChar('0'))
      .arg(t % 60, 2, 10, QChar('0'));
}

namespace sessions {
QStringList normalize(QStringList);
QString series(const QFileInfo &, bool numbered = false);
QStringList folder(const QDir &, QString group = {}, QString type = {},
                   bool numbered = false);
} // namespace sessions
namespace frames {
static QImage image(const mpv_node &);
}
class Player : public QWidget {
  friend class mpris::Player;
  mpris::Player *media = nullptr;
  bool shuffled = false;
  QList<qint64> playlistIds, unshuffledIds;
  enum PlaylistReply : quint64 { Shuffle = 10, Unshuffle, Move };
  int pendingOrderChanges = 0;
  QString icons;
  mpv_handle *h;
  QListWidget *list = new QListWidget;
  QLabel *title = new QLabel("Otvori ili prevuci video ili muziku");
  QLabel *clock = new QLabel;
  QSlider *seek = new QSlider(Qt::Horizontal);
  QPushButton *play;
  QTimer timer;
  QSettings prefs;
  QMenuBar *bar = new QMenuBar;
  QWidget *header = new QWidget, *footer = new QWidget;
  Video *video;
  QSlider *volume = new QSlider(Qt::Horizontal);
  QComboBox *speed = new QComboBox;
  QPushButton *mute, *prev, *next;
  QString accent, current;
  QWidget *welcome = nullptr;
  QVariantAnimation slide;
  bool floating = false;
  bool listBeforeFull = false;
  bool mini = false, previousList = false, previousTop = false;
  QByteArray previousGeometry, beforeFullscreen;
  QWidget *miniBar = nullptr, *fullBar = nullptr;
  QPushButton *miniPlay = nullptr, *miniMute = nullptr;
  QSlider *miniSeek = nullptr;
  QAction *topAction = nullptr, *miniAction = nullptr;
  void setupMini();
  void setMini(bool on);
  void setPlaylistVisible(bool visible) {
    if (mini)
      previousList = visible;
    else if (isFullScreen() && !visible)
      listBeforeFull = false;
    else
      list->setVisible(visible);
  }
  double reveal = 1;
  void applyTheme();
  void setupWelcome();
  void setupPanel();
  void layoutPanel();
  void positionPanel();
  void showPanel(bool visible, bool animate = true);
  QTimer hideControls;
  int playing = -1;
  bool idle = true, autoExit = false, waitingForIdle = false;
  QStackedLayout *panels = new QStackedLayout;
  QQuickWidget *quick = nullptr;
  void switchPanel(QString theme);
  QString apiKey = qEnvironmentVariable("OPENSUBTITLES_API_KEY");
  void online();
  QNetworkAccessManager *subtitleNet;
  quint64 subtitleGeneration = 0;
  void autoSubtitle();
  bool needsSubtitle();
  QSystemTrayIcon *tray = nullptr;
  bool pausedByWindow = false;
  QVariantMap tracksState;
  void captureTracks();
  void restoreTracks();
  void setTray();
  QString trackKey(const QString &path) {
    return "tracks/" + positionKey(path).section('/', 1);
  }
  QByteArray activeGraph;
  void applyTuning(const QVariantMap &values);
  void tuningDialog(bool audio);
  void crop(double aspect);
  QTimer osdTimer;
  QString osdMessage;
  void notifyAction(const QList<QByteArray> &args);
  int volumeStep() { return prefs.value("volumeStep", 5).toInt(); }
  QList<streams::Channel> catalogue;
  QMap<QString, QString> streamNames;
  void networkDialog();
  QString mediaName();
  void menus();
  void configureSource();
  void discMenus(QMenu *menu);
  void routeAudio(QString left, QString right);
  QByteArray route;
  void chooseSubtitles();
  void addSubtitles(QStringList paths);
  void externalSubtitles(bool remove);
  void mouseAction(QString action);
  bool event(QEvent *e) override;
  void blackFrame();
  void subtitleView();
  using Edit = QPair<QByteArray, QByteArray>;
  QList<Edit> undo, redo;
  void restore(QList<Edit> &src, QList<Edit> &dest) {
    if (src.isEmpty())
      return;
    auto [key, v] = src.takeLast();
    dest.append({key, value(key).toUtf8()});
    command({"set", key, v});
  }
  void edit(QList<QByteArray> args) {
    if (args.size() >= 3 && (args.first() == "set" || args.first() == "add")) {
      auto old = value(args[1]).toUtf8();
      if (!old.isEmpty()) {
        undo.append({args[1], old});
        if (undo.size() > 100)
          undo.removeFirst();
        redo.clear();
      }
    }
    command(args);
  }
  void settings();
  void applySettings();
  void history();
  void shortcutHelp();
  void resizeVideo(int factor);
  void toggleFavorite(QString path);
  void favoriteMenu(QMenu *menu);
  void reloadPanel();
  void library();
  QString watchedKey(QString path) {
    return "watched/" + positionKey(path).section('/', 1);
  }
  QLabel *preview = nullptr;
  QTimer previewTimer;
  QCache<int, QPixmap> previewCache{48};
  QProcess decoder;
  QPoint previewPoint;
  int decoding = -1, previewSecond = -1;
  QString decodingPath;
  void setupTimeline();
  void drawPreview();
  void hoverTimeline(double, QPoint);
  QString bookmarkKey();
  void mark();
  void bookmarkMenu(QMenu *);
  quint64 frameId = 100;
  QHash<quint64, std::function<void(QImage)>> captures;
  void snapshot(bool ask, bool subs);
  void capture(bool subs, std::function<void(QImage)> done);
  bool saveFrame(const QImage &, const QString &, bool);
  void frameViewer(QString, QImage, QImage);
  void showInfo();
  void syncList();
  void remember(bool finished = false);
  void openFolder();
  void tracks(QMenu *, QString, QByteArray);
  void contextMenuEvent(QContextMenuEvent *e) override;
  bool eventFilter(QObject *, QEvent *) override;
  void changeEvent(QEvent *) override;
  void closeEvent(QCloseEvent *e) override {
    captureTracks();
    remember();
    if (mini)
      prefs.setValue("miniGeometry", saveGeometry());
    prefs.setValue("geometry", mini ? previousGeometry : saveGeometry());
    QWidget::closeEvent(e);
  }
  QString value(const QByteArray &key) {
    auto raw = mpv_get_property_string(h, key.constData());
    QString v = QString::fromUtf8(raw);
    mpv_free(raw);
    return v;
  }
  void command(QList<QByteArray> args) {
    quint64 reply = 0;
    if (args.first() == "playlist-shuffle")
      reply = Shuffle;
    else if (args.first() == "playlist-unshuffle")
      reply = Unshuffle;
    else if (args.first() == "playlist-move")
      reply = Move;
    QList<const char *> a;
    for (auto &arg : args)
      a << arg.constData();
    a << nullptr;
    int rc = mpv_command_async(h, reply, a.data());
    if (rc >= 0 && reply) {
      ++pendingOrderChanges;
      if (reply == Shuffle)
        unshuffledIds = playlistIds;
    }
    if (rc >= 0 && !idle && prefs.value("osd", true).toBool())
      notifyAction(args);
    if (rc < 0)
      title->setText(mpv_error_string(rc));
  }
  double number(const char *name, double fallback = 0) {
    double n;
    return mpv_get_property(h, name, MPV_FORMAT_DOUBLE, &n) < 0 ? fallback : n;
  }
  double lastPosition = 0, pendingResume = 0;
  bool subtitleOff = false, hadSubtitles = false;
  bool hasSubtitleTrack();
  void restoreSession();
  void tryResume();
  QString identityKey(QString path) {
    return "mediaIdentity/" + positionKey(path).section('/', 1);
  }
  QString positionKey(QString path) {
    return "positions/" +
           QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256)
               .toHex();
  }
  void refresh() {
    while (true) {
      auto e = mpv_wait_event(h, 0);
      if (e->event_id == MPV_EVENT_NONE)
        break;
      if (e->event_id == MPV_EVENT_HOOK) {
        auto hook = static_cast<mpv_event_hook *>(e->data);
        if (e->reply_userdata == 4)
          configureSource();
        mpv_hook_continue(h, hook->id);
        continue;
      }
      if (e->event_id == MPV_EVENT_SEEK && media)
        emit media->Seeked(qint64(number("time-pos") * 1e6));
      if (e->event_id == MPV_EVENT_PROPERTY_CHANGE) {
        if (e->reply_userdata == 1)
          syncList();
        else if (e->reply_userdata == 3 && !idle && !hadSubtitles)
          hadSubtitles = hasSubtitleTrack();
        else if (e->reply_userdata == 2 && !idle &&
                 streams::valid(QUrl(value("path")))) {
          auto text = mediaName();
          title->setText(text);
          setWindowTitle(text + " — Bomi");
          if (tray)
            tray->setToolTip(text);
        }
      }
      if (e->event_id == MPV_EVENT_COMMAND_REPLY &&
          captures.contains(e->reply_userdata)) {
        auto done = captures.take(e->reply_userdata);
        auto reply = static_cast<mpv_event_command *>(e->data);
        done(e->error < 0 || !reply ? QImage() : frames::image(reply->result));
        continue;
      }
      if (e->event_id == MPV_EVENT_COMMAND_REPLY &&
          e->reply_userdata >= Shuffle && e->reply_userdata <= Move) {
        syncList();
        --pendingOrderChanges;
        if (e->error >= 0 && e->reply_userdata != Move) {
          shuffled = e->reply_userdata == Shuffle && playlistIds.size() > 1;
          if (!shuffled)
            unshuffledIds.clear();
        }
      }
      if (e->event_id == MPV_EVENT_COMMAND_REPLY && e->error < 0)
        title->setText(QString("Komanda nije uspela • %1")
                           .arg(mpv_error_string(e->error)));

      if (e->event_id == MPV_EVENT_START_FILE)
        waitingForIdle = false;
      if (e->event_id == MPV_EVENT_START_FILE ||
          e->event_id == MPV_EVENT_END_FILE)
        ++subtitleGeneration;
      if (e->event_id == MPV_EVENT_FILE_LOADED) {
        QTimer::singleShot(350, this,
                           [this, generation = ++subtitleGeneration] {
                             if (generation == subtitleGeneration)
                               autoSubtitle();
                           });
        hoverTimeline(-1, {});
        previewCache.clear();
        idle = false;
        welcome->hide();
        if (floating)
          hideControls.start(prefs.value("cursorDelay", 2200).toInt());
        undo.clear();
        redo.clear();
        title->setText(mediaName());
        setWindowTitle(title->text() + " — Bomi");
        if (tray)
          tray->setToolTip(windowTitle());
        subtitleOff = false;
        hadSubtitles = false;
        pendingResume = 0;
        tracksState.clear();
        pausedByWindow = false;
        lastPosition = 0;
        current = value("path");
        if (!QFileInfo(current).isFile() ||
            !prefs.value("history", true).toBool())
          current.clear();
        if (!current.isEmpty()) {
          auto recent = prefs.value("recent").toStringList();
          recent.removeAll(current);
          recent.prepend(current);
          while (recent.size() > 100) {
            auto path = recent.takeLast();
            prefs.remove(identityKey(path));
            prefs.remove(trackKey(path));
            prefs.remove(positionKey(path));
          }
          prefs.setValue("recent", recent);
          restoreSession();
        }
      }
      if (e->event_id == MPV_EVENT_END_FILE) {
        auto end = static_cast<mpv_event_end_file *>(e->data);
        waitingForIdle = autoExit && end->reason == MPV_END_FILE_REASON_EOF;
        remember(end->reason == MPV_END_FILE_REASON_EOF);
        current.clear();
        idle = true;
        welcome->show();
        video->unsetCursor();
        if (floating)
          showPanel(true, false);
        hoverTimeline(-1, {});
        if (end->reason == MPV_END_FILE_REASON_ERROR)
          title->setText(QString("Greška pri otvaranju • %1")
                             .arg(mpv_error_string(end->error)));
      }
    }
    // mpv can become idle after END_FILE. Drain any following START_FILE first.
    if (waitingForIdle && autoExit && value("idle-active") == "yes") {
      waitingForIdle = false;
      close();
      return;
    }
    int pos = number("playlist-pos", -1);
    if (pos != playing) {
      if (auto item = list->item(playing))
        item->setIcon({});
      playing = pos;
      if (auto item = list->item(pos)) {
        item->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
        list->setCurrentRow(pos);
      }
    }
    if (!current.isEmpty()) {
      tryResume();
      lastPosition = number("time-pos", lastPosition);
      captureTracks();
    }
    int dur = number("duration"), t = number("time-pos");
    seek->setEnabled(dur > 0);
    if (!seek->isSliderDown()) {
      seek->setMaximum(dur);
      seek->setValue(t);
    }
    clock->setText(!idle && dur <= 0 && streams::valid(QUrl(value("path")))
                       ? "UŽIVO  " + stamp(t)
                       : stamp(t) + " / " + stamp(dur));
    int paused = 0;
    mpv_get_property(h, "pause", MPV_FORMAT_FLAG, &paused);
    bool classic = prefs.value("classic", true).toBool();
    bool silent = value("mute") == "yes";
    if (mini) {
      miniPlay->setText(idle || paused ? "▶" : "Ⅱ");
      miniMute->setIcon(
          QIcon(icons + (silent ? "speaker-off.png" : "speaker-on.png")));
      miniSeek->setEnabled(dur > 0);
      if (!miniSeek->isSliderDown()) {
        miniSeek->setMaximum(dur);
        miniSeek->setValue(t);
      }
    }
    if (classic) {
      play->setIcon(
          QIcon(idle || paused ? icons + "play.png" : icons + "pause.png"));
      mute->setIcon(
          QIcon(silent ? icons + "speaker-off.png" : icons + "speaker-on.png"));
    } else {
      play->setText(idle || paused ? "▶" : "Ⅱ");
      mute->setText(silent ? "Bez zvuka" : "Zvuk");
    }
    if (quick && panels->currentWidget() == quick && quick->rootObject()) {
      auto root = quick->rootObject();
      root->setProperty("playing", !idle && !paused);
      root->setProperty("muted", silent);
      root->setProperty(
          "progress",
          dur > 0 ? qBound(0., number("time-pos") / number("duration", dur), 1.)
                  : 0.);
      root->setProperty("loudness", volume->value() / 100.);
      root->setProperty("times", clock->text());
      root->setProperty("caption", title->text());
    }
    if (!speed->view()->isVisible()) {
      QSignalBlocker block(speed);
      speed->setCurrentText(QString::number(number("speed", 1), 'g', 3) + "×");
    }
  }
  void choose() { load(QFileDialog::getOpenFileNames(this, "Otvori medije")); }
  void toggle() {
    if (!list->count())
      choose();
    else if (idle)
      start(qMax(0, list->currentRow()));
    else
      command({"cycle", "pause"});
  }
  void start(int i) {
    command({"playlist-play-index", QByteArray::number(i)});
    command({"set", "pause", "no"});
  }
  void subtitle(QString path) {
    if (!path.isEmpty()) {
      ++subtitleGeneration;
      command({"sub-add", path.toUtf8(), "select"});
    }
  }
  void dragEnterEvent(QDragEnterEvent *e) override {
    if (e->mimeData()->hasUrls())
      e->acceptProposedAction();
  }
  void dropEvent(QDropEvent *e) override {
    QStringList paths;
    for (auto u : e->mimeData()->urls())
      paths << (u.isLocalFile() ? u.toLocalFile() : u.toString());
    load(paths);
    e->acceptProposedAction();
  }

public:
  void openRequest(QStringList paths, bool append);
  void fullScreen(bool on) {
    if (on == isFullScreen())
      return;
    if (on) {
      beforeFullscreen = mini ? previousGeometry : saveGeometry();
      if (mini)
        setMini(false);
      showFullScreen();
    } else
      showNormal();
  }
  void load(QStringList paths) {
    paths = sessions::normalize(paths);
    if (paths.isEmpty())
      return;
    if (!idle &&
        std::all_of(paths.cbegin(), paths.cend(), [](const auto &path) {
          return QStringList{"srt", "ass", "vtt", "ssa", "sub", "idx", "smi"}
                     .contains(QFileInfo(path).suffix().toLower()) &&
                 (QFileInfo(path).isFile() || streams::valid(QUrl(path)));
        })) {
      addSubtitles(paths);
      return;
    }
    int selected = 0;
    if (paths.size() == 1) {
      QFileInfo file(paths.first());
      QString mode = prefs.value("autoList", "Epizode").toString();
      if (file.isDir())
        paths = sessions::folder(QDir(file.absoluteFilePath()));
      else if (file.isFile() && mode != "Isključeno") {
        bool numbered = mode == "Epizode i brojevi";
        auto group =
            mode == "Fascikla" ? QString() : sessions::series(file, numbered);
        auto type = QMimeDatabase()
                        .mimeTypeForFile(file, QMimeDatabase::MatchExtension)
                        .name()
                        .section('/', 0, 0);
        if ((mode == "Fascikla" || (!group.isEmpty() && type == "video")) &&
            (type == "audio" || type == "video")) {
          auto candidates =
              sessions::folder(file.dir(), group, type + "/", numbered);
          int index = candidates.indexOf(file.absoluteFilePath());
          if (index >= 0) {
            selected = index;
            paths = candidates;
          }
        }
      }
    }
    if (paths.isEmpty()) {
      title->setText("Nema medijskih fajlova u fascikli");
      return;
    }
    captureTracks();
    remember();
    waitingForIdle = false;
    // Load the requested episode first to avoid playback of earlier episodes.
    command({"loadfile", paths[selected].toUtf8(), "replace"});
    for (int i = 0; i < paths.size(); ++i)
      if (i != selected)
        command({"loadfile", paths[i].toUtf8(), "append"});
    if (selected)
      command({"playlist-move", "0", QByteArray::number(selected + 1)});
    if (isFullScreen())
      listBeforeFull = paths.size() > 1;
    else
      setPlaylistVisible(paths.size() > 1);
    command({"set", "pause", "no"});
  }
  explicit Player(mpv_handle *handle, QNetworkAccessManager *network = nullptr)
      : h(handle) {
    subtitleNet = network ? network : new QNetworkAccessManager(this);
    setWindowTitle("Bomi");
    setWindowIcon(QIcon::fromTheme("bomi", QIcon(":/bomi128.png")));
    setAcceptDrops(true);
    resize(1000, 630);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(bar);
    auto top = new QHBoxLayout(header);
    layout->addWidget(header);
    auto button = [this](QHBoxLayout *row, QString name, QString hint,
                         auto fn) {
      auto b = new QPushButton(name);
      b->setToolTip(hint);
      b->setFocusPolicy(Qt::NoFocus);
      row->addWidget(b);
      connect(b, &QPushButton::clicked, this, fn);
      return b;
    };
    button(top, "Otvori", "Ctrl+O", [this] { choose(); });
    button(top, "Internet", "YouTube, IPTV i radio (Ctrl+U)",
           [this] { networkDialog(); });
    title->setTextFormat(Qt::PlainText);
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    top->addWidget(title, 1);
    button(top, "Titl", "Dodaj titlove", [this] { chooseSubtitles(); });
    button(top, "Lista", "Prikaži ili sakrij listu",
           [this] { list->setVisible(!list->isVisible()); });
    auto center = new QHBoxLayout;
    layout->addLayout(center, 1);
    video = new Video(h);
    center->addWidget(video, 1);
    video->setMouseTracking(true);
    setupWelcome();
    video->installEventFilter(this);
    list->setMaximumWidth(260);
    center->addWidget(list);
    list->hide();
    connect(list, &QListWidget::itemActivated, this,
            [this](auto item) { start(list->row(item)); });
    layout->addWidget(footer);
    footer->setLayout(panels);
    auto standard = new QWidget;
    panels->addWidget(standard);
    auto bottom = new QVBoxLayout(standard);
    connect(panels, &QStackedLayout::currentChanged, this, [this](int index) {
      auto item = panels->widget(index);
      footer->setFixedHeight(item == quick ? quick->height()
                                           : item->sizeHint().height());
    });
    bottom->addWidget(seek);
    seek->setFocusPolicy(Qt::NoFocus);
    setupTimeline();
    seek->installEventFilter(this);
    connect(seek, &QSlider::sliderReleased, this, [this] {
      command({"seek", QByteArray::number(seek->value()), "absolute"});
    });
    auto row = new QHBoxLayout;
    bottom->addLayout(row);
    prev =
        button(row, "⏮", "Prethodni", [this] { command({"playlist-prev"}); });
    play = button(row, "▶", "Reprodukcija ili pauza (Space)",
                  [this] { toggle(); });
    play->setObjectName("play");
    next = button(row, "⏭", "Sledeći", [this] { command({"playlist-next"}); });
    row->addWidget(clock);
    row->addStretch();
    speed->setEditable(true);
    speed->lineEdit()->setReadOnly(true);
    speed->setFocusPolicy(Qt::NoFocus);
    speed->setFixedWidth(103);
    speed->addItems({"0.5×", "0.75×", "1×", "1.25×", "1.5×", "2×"});
    speed->setCurrentIndex(2);
    row->addWidget(speed);
    connect(speed, &QComboBox::currentTextChanged, this, [this](QString s) {
      command({"set", "speed", s.chopped(1).toUtf8()});
    });
    mute = button(row, "Zvuk", "Uključi ili isključi zvuk (M)",
                  [this] { command({"cycle", "mute"}); });
    volume->setFocusPolicy(Qt::NoFocus);
    volume->setMaximumWidth(115);
    volume->setRange(0, 100);
    volume->setValue(QSettings().value("volume", 75).toInt());
    row->addWidget(volume);
    auto adjust = [this](int v) {
      command({"set", "volume", QByteArray::number(v)});
      QSettings().setValue("volume", v);
    };
    connect(volume, &QSlider::valueChanged, this, adjust);
    adjust(volume->value());
    auto full = [this] { fullScreen(!isFullScreen()); };
    button(row, "⛶", "Ceo ekran (F)", full);
    setupMini();
    setupPanel();
    restoreGeometry(prefs.value("geometry").toByteArray());
    mpv_hook_add(h, 4, "on_load", 10);
    mpv_observe_property(h, 1, "playlist", MPV_FORMAT_NONE);
    mpv_observe_property(h, 2, "metadata", MPV_FORMAT_NONE);
    mpv_observe_property(h, 3, "track-list", MPV_FORMAT_NONE);
    menus();
    applySettings();
    if (prefs.contains("tuning"))
      applyTuning(prefs.value("tuning").toMap());
    osdTimer.setSingleShot(true);
    connect(&osdTimer, &QTimer::timeout, this, [this] {
      if (idle || !prefs.value("osd", true).toBool())
        return;
      if (osdMessage.isEmpty())
        command({"show-progress"});
      else
        command({"expand-properties", "show-text", osdMessage.toUtf8(),
                 prefs.value("osd-duration", 1200).toByteArray()});
    });
    connect(&timer, &QTimer::timeout, this, &Player::refresh);
    timer.start(200);
  }
};

#include "appearance.inc"
#include "frames.inc"
#include "mini.inc"
#include "session.inc"
#include "streams.inc"

#include "classic.inc"
#include "controls.inc"
#include "library.inc"
#include "mpris.inc"
#include "online.inc"
#include "playback.inc"

#include "panel.inc"
#include "search.inc"
#include "timeline.inc"
#include "tuning.inc"

int main(int argc, char **argv) {
  if (argc == 2 &&
      (QByteArray(argv[1]) == "--help" || QByteArray(argv[1]) == "-h")) {
    puts("Bomi " BOMI_VERSION "\n"
         "Upotreba: bomi [opcije] [fajl, fascikla ili URL ...]\n"
         "  --open        Otvori medije\n"
         "  --enqueue     Dodaj na listu reprodukcije\n"
         "  --new-window  Pokreni zaseban prozor\n"
         "  --wake        Prikaži postojeći prozor\n"
         "  --version     Prikaži verzije programa i biblioteka\n"
         "  -h, --help    Prikaži ovu pomoć");
    return 0;
  }
  if (argc == 2 && QByteArray(argv[1]) == "--version")
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  std::setlocale(LC_NUMERIC, "C");
  app.setOrganizationName("bomi");
  app.setApplicationName("bomi");
  app.setApplicationVersion(BOMI_VERSION);
  app.setDesktopFileName("bomi");
  auto args = app.arguments().mid(1);
  bool test = args.value(0) == "--test-playback";
  bool version = args == QStringList{"--version"};
  bool separate = args.removeAll("--new-window") > 0;
  bool append = args.removeAll("--enqueue") > 0;
  bool wake = args.removeAll("--wake") > 0;
  args.removeAll("--open");
  if (test)
    args.removeFirst();
  args = sessions::normalize(args);
  WindowRequest request;
  if (!version && !test && !separate &&
      (wake || append || QSettings().value("reuseWindow", true).toBool()) &&
      sessions::forward(request, args, append))
    return 0;
  auto h = mpv_create();
  if (!h)
    return 1;
  mpv_set_option_string(h, "vo", "libmpv");
  mpv_set_option_string(h, "hwdec", "auto-safe");
  mpv_set_option_string(h, "idle", "yes");
  mpv_set_option_string(
      h, "reset-on-next-file",
      "audio-delay,sub-delay,aid,sid,sub-visibility,secondary-sid,secondary-"
      "sub-delay,secondary-sub-visibility,video-crop");
  std::unique_ptr<QTemporaryDir> testDir;
  if (test) {
    testDir = std::make_unique<QTemporaryDir>();
    if (!testDir->isValid()) {
      mpv_destroy(h);
      return 1;
    }
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                       testDir->path());
    mpv_set_option_string(h, "ao", "null");
  }
  streams::configure(h);
  if (mpv_initialize(h) < 0) {
    mpv_destroy(h);
    return 1;
  }

  int result = 0;
  if (version) {
    puts("Bomi " BOMI_VERSION);
    for (auto key : {"mpv-version", "ffmpeg-version"}) {
      auto s = mpv_get_property_string(h, key);
      printf("%s %s\n", key, s ? s : "?");
      mpv_free(s);
    }
    printf("Qt %s\n", qVersion());
  } else {

    Player w(h);
    QObject::connect(&request, &WindowRequest::received, &w,
                     &Player::openRequest);
    mpris::RootObject remote(&w);
    w.show();
    if (test) {

      QTimer::singleShot(1300, &w, [&] {
        double t = 0;
        mpv_get_property(h, "time-pos", MPV_FORMAT_DOUBLE, &t);
        auto frame =
            w.findChild<QOpenGLWidget *>()->grabFramebuffer().scaled(32, 18);
        QSet<QRgb> colors;
        for (int y = 0; y < frame.height(); ++y)
          for (int x = 0; x < frame.width(); ++x)
            colors.insert(frame.pixel(x, y));
        printf("Playback %.2fs, %lld colors\n", t, (long long)colors.size());
        app.exit(t > 0.1 && colors.size() > 8 ? 0 : 2);
      });
    }
    QTimer::singleShot(0, &w, [&] { w.load(args); });
    result = app.exec();
  }
  mpv_terminate_destroy(h);
  return result;
}
