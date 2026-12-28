// SPDX-License-Identifier: GPL-2.0-or-later
void Player::syncList() {
  // Read one consistent snapshot even if mpv is appending a whole season.
  mpv_node playlist{};
  if (mpv_get_property(h, "playlist", MPV_FORMAT_NODE, &playlist) < 0)
    return;
  QList<qint64> ids;
  list->clear();
  playing = -1;
  if (playlist.format == MPV_FORMAT_NODE_ARRAY) {
    for (int i = 0; i < playlist.u.list->num; ++i) {
      auto &node = playlist.u.list->values[i];
      if (node.format != MPV_FORMAT_NODE_MAP)
        continue;
      QString path, name;
      qint64 id = 0;
      for (int j = 0; j < node.u.list->num; ++j) {
        auto &v = node.u.list->values[j];
        if (v.format == MPV_FORMAT_INT64 &&
            QByteArrayView(node.u.list->keys[j]) == "id")
          id = v.u.int64;
        if (v.format != MPV_FORMAT_STRING)
          continue;
        QByteArray key = node.u.list->keys[j];
        if (key == "filename")
          path = QString::fromUtf8(v.u.string);
        if (key == "title")
          name = QString::fromUtf8(v.u.string);
      }
      ids.append(id);
      QUrl url(path);
      if (streams::valid(url))
        name = streamNames.value(
            path, name.isEmpty() || name.contains("://") ? url.host() : name);
      if (name.isEmpty())
        name = QFileInfo(path).fileName();
      auto item = new QListWidgetItem(name.isEmpty() ? path : name, list);
      item->setData(Qt::UserRole, path);
      item->setToolTip(streams::valid(url) ? url.host() : path);
    }
  }
  mpv_free_node_contents(&playlist);
  // mpv's shuffle option does not track playlist-shuffle commands.
  // Stable entry IDs distinguish a permutation from a replacement.
  if (ids.size() < 2 || playlistIds.isEmpty()) {
    shuffled = false;
    unshuffledIds.clear();
  } else if (ids != playlistIds) {
    QSet<qint64> old(playlistIds.begin(), playlistIds.end());
    qsizetype retained = 0;
    for (auto id : ids)
      if (old.contains(id))
        ++retained;
    if (!retained) {
      shuffled = false;
      unshuffledIds.clear();
    } else if (!pendingOrderChanges && retained == ids.size() &&
               retained == playlistIds.size()) {
      if (!shuffled)
        unshuffledIds = playlistIds;
      shuffled = ids != unshuffledIds;
      if (!shuffled)
        unshuffledIds.clear();
    }
  }
  playlistIds = std::move(ids);
}
void Player::remember(bool finished) {
  if (current.isEmpty())
    return;
  if (prefs.value("rememberTracks", true).toBool() && !tracksState.isEmpty())
    prefs.setValue(trackKey(current), tracksState);
  if (finished) {
    prefs.setValue(watchedKey(current), true);
    prefs.remove(positionKey(current));
  } else if (lastPosition > 0)
    prefs.setValue(positionKey(current), lastPosition);
}
void Player::history() {
  QDialog dialog(this);
  dialog.setWindowTitle("Istorija reprodukcije");
  dialog.resize(620, 400);
  QVBoxLayout layout(&dialog);
  QLineEdit search;
  search.setPlaceholderText("Pretraži istoriju");
  QListWidget items;
  auto paths = prefs.value("recent").toStringList();
  for (auto path : paths)
    items.addItem(stamp(prefs.value(positionKey(path)).toInt()) + "   " + path);
  connect(&search, &QLineEdit::textChanged, &dialog, [&](QString s) {
    for (int i = 0; i < items.count(); i++)
      items.item(i)->setHidden(!paths[i].contains(s, Qt::CaseInsensitive));
  });
  connect(&items, &QListWidget::itemActivated, &dialog,
          [&] { dialog.accept(); });
  QPushButton clear("Obriši istoriju, pozicije i oznake gledanja");
  connect(&clear, &QPushButton::clicked, &dialog, [&] {
    prefs.remove("recent");
    prefs.remove("positions");
    prefs.remove("mediaIdentity");
    prefs.remove("watched");
    prefs.remove("tracks");
    current.clear();
    dialog.reject();
  });
  clear.setAutoDefault(false);
  layout.addWidget(&search);
  layout.addWidget(&items);
  layout.addWidget(&clear);
  if (dialog.exec() && items.currentRow() >= 0)
    load({paths[items.currentRow()]});
}
void Player::openFolder() {
  auto folder = QFileDialog::getExistingDirectory(this, "Otvori fasciklu");
  if (folder.isEmpty())
    return;
  load({folder});
}
void Player::showInfo() {
  QString text;
  if (number("video-params/w") > 0) {
    auto gamma = value("video-params/gamma");
    auto hw = value("hwdec-current");
    auto mode = gamma == "pq" ? "HDR PQ" : gamma == "hlg" ? "HDR HLG" : "Video";
    text = QString("%1 × %2 • %3 • %4\nDekodiranje • %5\n")
               .arg(value("video-params/w"), value("video-params/h"), mode,
                    value("video-params/primaries"),
                    hw.isEmpty() || hw == "no" ? "CPU" : hw);
  }
  for (auto k : {"media-title",
                 "path",
                 "file-format",
                 "duration",
                 "video-codec",
                 "video-params/pixelformat",
                 "video-params/hw-pixelformat",
                 "video-params/gamma",
                 "container-fps",
                 "hwdec",
                 "hwdec-current",
                 "tone-mapping",
                 "target-trc",
                 "target-peak",
                 "scale",
                 "dscale",
                 "cache",
                 "demuxer-max-bytes",
                 "demuxer-cache-duration",
                 "current-edition",
                 "decoder-frame-drop-count",
                 "audio-codec",
                 "audio-params/samplerate",
                 "audio-params/channels",
                 "current-ao",
                 "frame-drop-count",
                 "mpv-version",
                 "ffmpeg-version"}) {
    auto v = value(k);
    if (!v.isEmpty())
      text += QString(k) + "   " + v + "\n";
  }
  QMessageBox box(QMessageBox::Information, "Podaci o reprodukciji", text,
                  QMessageBox::Ok, this);
  box.setTextFormat(Qt::PlainText);
  box.setTextInteractionFlags(Qt::TextSelectableByMouse);
  box.exec();
}
void Player::applySettings() {
  bool classic = prefs.value("classic", true).toBool();
  icons = ":/" + prefs.value("icons", "classic").toString() + "/";
  applyTheme();
  for (auto b : {prev, play, next, mute}) {
    b->setIconSize(QSize(28, 28));
    b->setText("");
    b->setIcon({});
  }
  if (classic) {
    prev->setIcon(QIcon(icons + "previous.png"));
    next->setIcon(QIcon(icons + "next.png"));
  } else {
    prev->setText("⏮");
    next->setText("⏭");
  }
  for (auto opt : {"hwdec",
                   "sub-auto",
                   "sub-codepage",
                   "sub-font",
                   "sub-font-size",
                   "sub-color",
                   "alang",
                   "slang",
                   "audio-device",
                   "sub-outline-size",
                   "sub-outline-color",
                   "sub-shadow-offset",
                   "sub-bold",
                   "sub-italic",
                   "sub-border-style",
                   "sub-ass-override",
                   "audio-channels",
                   "audio-pitch-correction",
                   "audio-normalize-downmix",
                   "tone-mapping",
                   "target-peak",
                   "target-prim",
                   "target-trc",
                   "scale",
                   "dscale",
                   "cscale",
                   "dither-depth",
                   "dither",
                   "sigmoid-upscaling",
                   "correct-downscaling",
                   "deinterlace",
                   "video-unscaled",
                   "osd-align-x",
                   "osd-duration",
                   "osd-font-size"}) {
    if (prefs.contains(opt))
      command({"set", opt, prefs.value(opt).toByteArray()});
  }
  routeAudio(prefs.value("leftSource", "Levi").toString(),
             prefs.value("rightSource", "Desni").toString());
  setTray();
  switchPanel(prefs.value("panel", "Standard").toString());
  layoutPanel();
  if (!prefs.value("history", true).toBool())
    current.clear();
  refresh();
}
static QList<QKeySequence> bindings(QAction *action, QKeySequence seq) {
  if (seq == action->property("defaultKey").value<QKeySequence>())
    return action->property("defaults").value<QList<QKeySequence>>();
  return seq.isEmpty() ? QList<QKeySequence>{} : QList<QKeySequence>{seq};
}
void Player::settings() {
  QDialog dialog(this);
  dialog.setWindowTitle("Podešavanja");
  dialog.resize(640, 550);
  QVBoxLayout layout(&dialog);
  QTabWidget tabs;
  layout.addWidget(&tabs);
  auto page = [&](QString label) {
    auto widget = new QWidget;
    auto form = new QFormLayout(widget);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(widget);
    tabs.addTab(scroll, label);
    return form;
  };
  auto form = page("Opšte");
  QList<std::function<void()>> save;
  auto flag = [&](QString k, QString label, bool initial = true) {
    auto box = new QCheckBox(label);
    box->setChecked(prefs.value(k, initial).toBool());
    form->addRow(box);
    save << [this, k, box] { prefs.setValue(k, box->isChecked()); };
  };
  flag("reuseWindow", "Otvori fajlove u postojećem prozoru");
  flag("tray", "Ikona u sistemskoj traci");
  flag("pauseMinimized", "Pauziraj video kad je prozor minimizovan");
  flag("rememberTracks", "Pamti izbor zvuka, titla i sinhronizaciju po fajlu");
  flag("classic", "Koristi originalne ikone na standardnoj traci");
  flag("animations", "Animiraj plutajuću traku");
  flag("history", "Pamti istoriju lokalnih fajlova");
  flag("resume", "Nastavi od sačuvane pozicije");
  auto field = [&](QString k, QString label, QStringList options,
                   bool edit = false) {
    auto c = new QComboBox;
    c->setObjectName(k);
    c->setEditable(edit);
    c->addItems(options);
    c->setCurrentText(prefs.value(k, options.first()).toString());
    form->addRow(label, c);
    save << [this, c, k] { prefs.setValue(k, c->currentText()); };
    return c;
  };
  field("autoList", "Automatska lista",
        {"Epizode", "Epizode i brojevi", "Fascikla", "Isključeno"});
  field("panel", "Traka za reprodukciju",
        {"Standard", "simple", "modern", "GaN"});
  field("theme", "Tema prozora", {"Ponoć", "Grafit", "Šuma", "Sumrak"});
  field("icons", "Originalne ikone",
        {"classic", "Breeze", "Breeze Dark", "Faenza-Zukitwo"});
  const QStringList cacheSizes = {"Automatski", "Isključeno", "16",  "32",
                                  "64",         "128",        "256", "512"};
  field("cacheLocal", "Keš lokalnih fajlova (MiB)", cacheSizes);
  field("cacheNetwork", "Keš mrežnih izvora (MiB)", cacheSizes);
  field("cacheDisc", "Keš diskova (MiB)", cacheSizes);
  flag("discMenu", "Otvori DVD i Blu-ray u meniju diska", false);
  auto cacheHint =
      new QLabel("Keš i režim diska primenjuju se od sledećeg otvaranja. Za "
                 "Blu-ray navigaciju uključi meni pre otvaranja.");
  cacheHint->setWordWrap(true);
  form->addRow(cacheHint);
  form = page("Video");
  field("hwdec", "Hardversko dekodiranje",
        {"auto-safe", "auto-copy", "vaapi", "vaapi-copy", "nvdec", "nvdec-copy",
         "no"});
  auto profiles = new QHBoxLayout;
  form->addRow("Skaliranje", profiles);
  auto up =
      field("scale", "Uvećanje slike",
            {"lanczos", "bilinear", "bicubic", "ewa_lanczossharp", "spline36"});
  auto down = field(
      "dscale", "Smanjenje slike",
      {"hermite", "bilinear", "bicubic", "lanczos", "mitchell", "spline36"});
  auto chroma = field("cscale", "Uvećanje hrome",
                      {"bilinear", "bicubic", "lanczos", "spline36"});
  auto preset = [&](QString name, QString u, QString d, QString c) {
    auto button = new QPushButton(name);
    button->setAutoDefault(false);
    profiles->addWidget(button);
    connect(button, &QPushButton::clicked, &dialog, [=] {
      up->setCurrentText(u);
      down->setCurrentText(d);
      chroma->setCurrentText(c);
    });
    return button;
  };
  preset("Brzo", "bilinear", "bilinear", "bilinear");
  preset("Uravnoteženo", "lanczos", "hermite", "bilinear");
  preset("Kvalitet", "ewa_lanczossharp", "spline36", "spline36")
      ->setObjectName("qualityPreset");
  auto target = new QComboBox;
  target->setObjectName("hdrTarget");
  target->addItems({"Automatski (mpv)", "SDR • BT.709 / BT.1886"});
  target->setCurrentIndex(prefs.value("target-trc") == "bt.1886" ? 1 : 0);
  form->addRow("Prikaz HDR videa", target);
  save << [this, target] {
    bool sdr = target->currentIndex() == 1;
    prefs.setValue("target-trc", sdr ? "bt.1886" : "auto");
    prefs.setValue("target-prim", sdr ? "bt.709" : "auto");
  };
  field("tone-mapping", "Mapiranje tonova",
        {"auto", "bt.2390", "mobius", "reinhard", "hable", "clip"});
  field("target-peak", "Vršna svetlina ekrana (nit)",
        {"auto", "100", "150", "203", "250", "300", "400", "600", "1000"});
  auto note = new QLabel(
      "Za 4K počni sa auto-safe. Taster Tab prikazuje aktivni dekoder. SDR "
      "izlaz važi za sve snimke i ne uključuje HDR režim monitora.");
  note->setWordWrap(true);
  form->addRow(note);
  field("dither", "Raspoređivanje šuma (dithering)",
        {"fruit", "ordered", "no"});
  field("sigmoid-upscaling", "Kvalitetnije uvećanje", {"yes", "no"});
  field("correct-downscaling", "Kvalitetnije smanjenje", {"yes", "no"});
  field("dither-depth", "Dubina boje", {"auto", "no", "8", "10", "12", "16"});
  field("deinterlace", "Uklanjanje preplitanja", {"no", "auto", "yes"});
  field("video-unscaled", "Prirodna veličina", {"no", "yes", "downscale-big"});
  form = page("Titl");
  field("sub-auto", "Automatski titlovi", {"exact", "fuzzy", "all", "no"});
  field("auto-language", "Jezik za automatsku pretragu", subtitles::languages);
  flag("auto-download", "OpenSubtitles • preuzmi samo tačno podudaranje",
       false);
  auto keyInput = new QLineEdit(apiKey);
  keyInput->setEchoMode(QLineEdit::Password);
  form->addRow("API ključ za ovu sesiju", keyInput);
  auto hint = new QLabel(
      "Od sledećeg videa bez titlova šalje se otisak fajla i jezik. "
      "Preuzimanje koristi kvotu. Opcija „no” isključuje i ovu pretragu.");
  hint->setWordWrap(true);
  form->addRow(hint);
  save << [this, keyInput] {
    apiKey = keyInput->text().trimmed();
    ++subtitleGeneration;
  };
  field("sub-codepage", "Kodiranje titla",
        {"auto", "utf-8", "cp1250", "iso-8859-2", "cp1251"}, true);
  field("sub-font", "Font titla",
        QStringList{"sans-serif"} + QFontDatabase::families(), true);
  field("sub-font-size", "Veličina titla",
        {"55", "28", "36", "42", "48", "64", "72", "80"});
  field("sub-color", "Boja titla", {"#FFFFFF", "#FFFF00", "#00FFFF", "#C0FFC0"},
        true);
  field("sub-outline-size", "Debljina ivice",
        {"1.65", "0", "1", "2", "3", "4", "6"});
  field("sub-outline-color", "Boja ivice", {"#000000", "#FFFFFF", "#333333"},
        true);
  field("sub-shadow-offset", "Senka", {"0", "1", "2", "3", "4"});
  field("sub-bold", "Podebljana slova", {"no", "yes"});
  field("sub-italic", "Kurziv", {"no", "yes"});
  field("sub-border-style", "Pozadina",
        {"outline-and-shadow", "opaque-box", "background-box"});
  field("sub-ass-override", "Stil ASS titlova",
        {"scale", "yes", "force", "strip", "no"});
  field("slang", "Jezici titla", {"", "sr,hr,bs,en", "en"}, true);
  form = page("Zvuk");
  field("alang", "Jezici zvuka", {"", "sr,hr,bs,en", "en"}, true);
  field("audio-channels", "Kanali",
        {"auto-safe", "auto", "stereo", "mono", "5.1", "7.1"});
  const QStringList sources = {"Levi", "Desni", "Oba", "Tišina"};
  field("leftSource", "Levi izlaz • izvor", sources);
  field("rightSource", "Desni izlaz • izvor", sources);
  auto channelHint = new QLabel(
      "Levi i Desni čuvaju originalni raspored. Svaka druga kombinacija prvo "
      "meša zvuk u stereo. Oba daje jednak udeo levog i desnog kanala.");
  channelHint->setWordWrap(true);
  form->addRow(channelHint);
  field("audio-pitch-correction", "Korekcija visine tona", {"yes", "no"});
  field("audio-normalize-downmix", "Normalizuj mešanje kanala", {"no", "yes"});
  QStringList devices{"auto"};
  for (int i = 0; i < number("audio-device-list/count"); i++) {
    auto device = value("audio-device-list/" + QByteArray::number(i) + "/name");
    if (!device.isEmpty() && !devices.contains(device))
      devices << device;
  }
  field("audio-device", "Audio izlaz", devices);
  form = page("Kontrole");
  flag("osd", "Prikaži promene preko slike");
  field("osd-duration", "Trajanje poruke (ms)",
        {"1200", "500", "800", "2000", "3000"});
  field("osd-font-size", "Veličina poruke",
        {"30", "22", "26", "36", "42", "48"});
  field("osd-align-x", "Položaj poruke", {"left", "center", "right"});
  field("wheel", "Točkić miša",
        {"Jačina zvuka", "Premotavanje", "Uvećanje", "Isključeno"});
  field("wheelDirection", "Smer točkića", {"Normalan", "Obrnut"});
  field("wheelCtrl", "Ctrl + točkić",
        {"Uvećanje", "Jačina zvuka", "Premotavanje", "Isključeno"});
  field("wheelShift", "Shift + točkić",
        {"Premotavanje", "Jačina zvuka", "Uvećanje", "Isključeno"});
  auto mouse = [&](QString key, QString label, QString initial) {
    QStringList modes = {"Pauza", "Bez zvuka", "Ceo ekran",
                         "PiP",   "Prethodni", "Sledeći",
                         "Nazad", "Napred",    "Isključeno"};
    modes.removeAll(initial);
    modes.prepend(initial);
    field(key, label, modes);
  };
  mouse("middle", "Srednji klik", "Pauza");
  mouse("doubleClick", "Dvoklik", "Ceo ekran");
  mouse("backButton", "Bočni taster nazad", "Nazad");
  mouse("forwardButton", "Bočni taster napred", "Napred");
  field("volumeStep", "Korak zvuka (%)", {"5", "1", "2", "3", "10"});
  field("jump5", "Strelice (s)", {"5", "1", "2", "3", "10", "15", "30"});
  field("jump30", "Page Up / Down (s)",
        {"30", "5", "10", "15", "20", "45", "60", "90"});
  field("jump60", "Home / End (s)",
        {"60", "30", "90", "120", "180", "300", "600"});
  field("cursorDelay", "Sakrivanje kontrola (ms)",
        {"2200", "1000", "1500", "3000", "5000"});
  form = page("Kadrovi");
  flag("thumbnails", "Pregled videa iznad vremenske trake");
  auto folder =
      new QLineEdit(prefs.value("frameFolder", frames::pictures()).toString());
  folder->setObjectName("frameFolder");
  form->addRow("Fascikla za kadrove", folder);
  auto browse = new QPushButton("Izaberi fasciklu…");
  form->addRow(browse);
  connect(browse, &QPushButton::clicked, &dialog, [&] {
    auto path = QFileDialog::getExistingDirectory(
        &dialog, "Fascikla za kadrove", folder->text());
    if (!path.isEmpty())
      folder->setText(path);
  });
  save << [this, folder] {
    prefs.setValue("frameFolder", QDir::isAbsolutePath(folder->text())
                                      ? folder->text()
                                      : frames::pictures());
  };
  field("frameFormat", "Format", {"png", "jpg"});
  field("frameQuality", "JPEG kvalitet",
        {"92", "100", "95", "90", "85", "80", "70"});
  auto keys = page("Prečice");
  QList<QKeySequenceEdit *> edits;
  auto defaults = new QPushButton("Vrati podrazumevane prečice");
  keys->addRow(defaults);
  for (auto a : actions()) {
    auto editor = new QKeySequenceEdit(a->shortcut());
    editor->setClearButtonEnabled(true);
    editor->setMaximumSequenceLength(1);
    edits << editor;
    auto group = qobject_cast<QMenu *>(a->parent());
    keys->addRow((group ? group->title() + " • " : "") + a->text(), editor);
    connect(defaults, &QPushButton::clicked, editor, [a, editor] {
      editor->setKeySequence(a->property("defaultKey").value<QKeySequence>());
    });
    save << [this, a, editor] {
      auto seq = editor->keySequence();
      auto k = a->property("settingKey").toString();
      if (seq == a->property("defaultKey").value<QKeySequence>())
        prefs.remove(k);
      else
        prefs.setValue(k, seq.toString(QKeySequence::PortableText));
      a->setShortcuts(bindings(a, seq));
    };
  }
  QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  connect(&buttons, &QDialogButtonBox::accepted, &dialog, [&] {
    QMap<QString, QString> used;
    for (int i = 0; i < edits.size(); i++) {
      auto a = actions()[i];
      for (auto seq : bindings(a, edits[i]->keySequence())) {
        if (seq.isEmpty())
          continue;
        auto key = seq.toString();
        if (used.contains(key)) {
          tabs.setCurrentIndex(tabs.count() - 1);
          edits[i]->setFocus();
          QMessageBox::warning(&dialog, "Prečice",
                               key + " je dodeljena dvema komandama. " +
                                   used[key] + " i " + a->text());
          return;
        }
        used[key] = a->text();
      }
    }
    dialog.accept();
  });
  connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout.addWidget(&buttons);
  if (dialog.exec()) {
    for (auto fn : save)
      fn();
    applySettings();
  }
}
void Player::tracks(QMenu *menu, QString type, QByteArray prop) {
  connect(menu, &QMenu::aboutToShow, this, [=, this] {
    menu->clear();
    auto add = [&](QString text, QByteArray id) {
      auto action = menu->addAction(text, this, [=, this] {
        if (prop == "sid") {
          ++subtitleGeneration;
          subtitleOff = id == "no";
        }
        command({"set", prop, id});
      });
      action->setCheckable(true);
      action->setChecked(value(prop) == id);
    };
    add("Isključeno", "no");
    for (int i = 0; i < number("track-list/count"); i++) {
      auto p = "track-list/" + QByteArray::number(i) + "/";
      if (value(p + "type") != type)
        continue;
      auto id = value(p + "id");
      add((id + "   " + value(p + "lang") + "   " + value(p + "title") + "   " +
           value(p + "codec"))
              .simplified(),
          id.toUtf8());
    }
  });
}
void Player::contextMenuEvent(QContextMenuEvent *e) {
  QMenu menu(this);
  menu.addActions(bar->actions());
  menu.exec(e->globalPos());
}
bool Player::eventFilter(QObject *o, QEvent *e) {
  if (o == seek) {
    if (e->type() == QEvent::MouseMove) {
      auto m = static_cast<QMouseEvent *>(e);
      hoverTimeline(m->position().x() / qMax(1, seek->width()),
                    m->globalPosition().toPoint());
    } else if (e->type() == QEvent::Leave || e->type() == QEvent::Hide)
      hoverTimeline(-1, {});
  }
  if ((o == seek || o == miniSeek) && e->type() == QEvent::MouseButtonPress) {
    auto slider = static_cast<QSlider *>(o);
    auto m = static_cast<QMouseEvent *>(e);
    if (m->button() == Qt::LeftButton) {
      int pos = QStyle::sliderValueFromPosition(
          0, slider->maximum(), m->position().x(), slider->width());
      if (qAbs(pos - slider->value()) > slider->maximum() * 0.009) {
        command({"seek", QByteArray::number(pos), "absolute"});
        return true;
      }
    }
  }
  if (o == footer && floating && e->type() == QEvent::Leave && !idle)
    hideControls.start(prefs.value("cursorDelay", 2200).toInt());
  if (o == video) {
    if (e->type() == QEvent::Resize || e->type() == QEvent::Move) {
      welcome->setGeometry(video->rect());
      positionPanel();
    }
    if (e->type() == QEvent::MouseButtonDblClick &&
        static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) {
      mouseAction(prefs.value("doubleClick", "Ceo ekran").toString());
      return true;
    }
    if (e->type() == QEvent::MouseMove && floating) {
      video->unsetCursor();
      showPanel(true);
      hideControls.start(prefs.value("cursorDelay", 2200).toInt());
    }
    if (e->type() == QEvent::MouseButtonPress) {
      auto button = static_cast<QMouseEvent *>(e)->button();
      if (button == Qt::MiddleButton || button == Qt::BackButton ||
          button == Qt::ForwardButton) {
        auto action =
            button == Qt::MiddleButton ? prefs.value("middle", "Pauza")
            : button == Qt::BackButton ? prefs.value("backButton", "Nazad")
                                       : prefs.value("forwardButton", "Napred");
        mouseAction(action.toString());
        return true;
      }
    }
    if (e->type() == QEvent::Wheel) {
      auto wheel = static_cast<QWheelEvent *>(e);
      auto mode = prefs.value("wheel", "Jačina zvuka").toString();
      if (wheel->modifiers().testFlag(Qt::ControlModifier))
        mode = prefs.value("wheelCtrl", "Uvećanje").toString();
      if (wheel->modifiers().testFlag(Qt::ShiftModifier))
        mode = prefs.value("wheelShift", "Premotavanje").toString();
      auto delta = wheel->angleDelta().y() / 120.;
      if (prefs.value("wheelDirection") == "Obrnut")
        delta = -delta;
      if (mode == "Jačina zvuka")
        volume->setValue(volume->value() + qRound(delta * volumeStep()));
      else if (mode == "Premotavanje")
        command({"seek",
                 QByteArray::number(delta * prefs.value("jump5", 5).toInt())});
      else if (mode == "Uvećanje")
        edit({"add", "video-zoom", QByteArray::number(delta * 0.1)});
      return true;
    }
  }
  return QWidget::eventFilter(o, e);
}
void Player::changeEvent(QEvent *e) {
  QWidget::changeEvent(e);
  if (e->type() != QEvent::WindowStateChange)
    return;
  if (isMinimized() && !idle && !pausedByWindow &&
      prefs.value("pauseMinimized", true).toBool() && value("pause") == "no" &&
      value("current-tracks/video/albumart") != "yes" && number("dwidth") > 0) {
    pausedByWindow = true;
    command({"set", "pause", "yes"});
  } else if (!isMinimized() && pausedByWindow) {
    pausedByWindow = false;
    command({"set", "pause", "no"});
  }
  if (mini)
    return;
  bar->setVisible(!isFullScreen());
  header->setVisible(!isFullScreen());
  bool wasFull = static_cast<QWindowStateChangeEvent *>(e)->oldState().testFlag(
      Qt::WindowFullScreen);
  if (isFullScreen() && !wasFull) {
    listBeforeFull = !list->isHidden();
    list->hide();
  }
  if (!isFullScreen() && wasFull)
    list->setVisible(listBeforeFull);
  layoutPanel();
}
void Player::menus() {
  auto action = [this](QMenu *menu, QString name, QString key, auto fn) {
    auto a = menu->addAction(name, this, fn);
    if (!key.isEmpty()) {
      a->setShortcut(QKeySequence(key));
      addAction(a);
    }
    return a;
  };
  auto cmd = [&](QMenu *menu, QString name, QString key,
                 QList<QByteArray> args) {
    return action(menu, name, key, [this, args] { edit(args); });
  };
  auto choices = [&](QMenu *menu, QString name, QByteArray prop,
                     QList<QByteArray> options) {
    auto group = menu->addMenu(name);
    for (auto option : options)
      cmd(group, option, {}, {"set", prop, option});
  };
  auto step = [&](QMenu *menu, QString label, QByteArray prop,
                  QByteArray amount, QString plus, QString minus) {
    cmd(menu, label + " +", plus, {"add", prop, amount});
    cmd(menu, label + " −", minus, {"add", prop, "-" + amount});
  };
  auto open = bar->addMenu("Otvori");
  action(open, "Fajlovi…", "Ctrl+F", [this] {
    choose();
  })->setShortcuts({QKeySequence("Ctrl+F"), QKeySequence("Ctrl+O")});
  action(open, "Fascikla…", "Ctrl+G", [this] { openFolder(); });
  action(open, "Internet • YouTube, IPTV i radio…", "Ctrl+U",
         [this] { networkDialog(); });
  for (QString disc : {"dvd", "bd", "cdda"}) {
    action(open, disc == "bd" ? "Blu-ray…" : disc.toUpper() + "…", "",
           [this, disc] {
             auto path = QInputDialog::getText(this, "Otvori disk",
                                               "Uređaj, ISO ili fascikla",
                                               QLineEdit::Normal, "/dev/sr0");
             if (!path.isEmpty())
               load({disc + "://" + (disc == "cdda" ? "" : "/") + path});
           });
  }
  auto recent = open->addMenu("Nedavno otvoreno");
  connect(recent, &QMenu::aboutToShow, this, [this, recent] {
    recent->clear();
    for (auto path : prefs.value("recent").toStringList().mid(0, 12))
      recent->addAction(path, this, [this, path] { load({path}); });
    recent->addAction("Sva istorija…", this, &Player::history);
  });
  action(open, "Novi prozor", "Ctrl+N", [] {
    QProcess::startDetached(QApplication::applicationFilePath(),
                            {"--new-window"});
  });
  action(open, "Izlaz", "Ctrl+Q", [this] { close(); });
  auto p = bar->addMenu("Reprodukcija");
  action(p, "Pokreni / pauziraj", "Space", [this] { toggle(); });
  cmd(p, "Zaustavi", "Ctrl+.", {"stop", "keep-playlist"});
  cmd(p, "Prethodni", "Ctrl+Left", {"playlist-prev"});
  cmd(p, "Sledeći", "Ctrl+Right", {"playlist-next"});
  auto rate = p->addMenu("Brzina");
  action(rate, "Ubrzaj", "+", [this] {
    command(
        {"set", "speed", QByteArray::number(qMin(10., number("speed") + 0.1))});
  })->setShortcuts({QKeySequence("+"), QKeySequence("=")});
  action(rate, "Uspori", "-", [this] {
    command(
        {"set", "speed", QByteArray::number(qMax(0.1, number("speed") - 0.1))});
  });
  cmd(rate, "Normalna", "Backspace", {"set", "speed", "1"});
  auto jump = p->addMenu("Premotavanje");
  for (auto [sec, left, right] : {std::tuple{5, "Left", "Right"},
                                  {30, "PgUp", "PgDown"},
                                  {60, "Home", "End"}}) {
    for (int direction : {-1, 1}) {
      auto k = "jump" + QString::number(sec);
      auto text = [this, k, sec, direction] {
        return QString(direction < 0 ? "Nazad %1 s" : "Napred %1 s")
            .arg(prefs.value(k, sec).toInt());
      };
      auto a = action(
          jump, text(), direction < 0 ? left : right,
          [this, k, sec, direction] {
            command({"seek", QByteArray::number(direction *
                                                prefs.value(k, sec).toInt())});
          });
      connect(jump, &QMenu::aboutToShow, a, [a, text] { a->setText(text()); });
    }
  }
  cmd(jump, "Prethodni kadar", "Alt+Left", {"frame-back-step"});
  cmd(jump, "Sledeći kadar", "Alt+Right", {"frame-step"});
  action(jump, "Sledeći crni kadar", "Alt+B", [this] { blackFrame(); });
  cmd(jump, "Prethodni titl", ",", {"sub-seek", "-1"});
  cmd(jump, "Početak titla", ".", {"sub-seek", "0"});
  cmd(jump, "Sledeći titl", "/", {"sub-seek", "1"});
  action(jump, "Idi na vreme…", "Ctrl+T", [this] {
    bool ok;
    auto n = QInputDialog::getDouble(this, "Idi na vreme", "Sekunde",
                                     number("time-pos"), 0,
                                     number("duration", 999999), 2, &ok);
    if (ok)
      command({"seek", QByteArray::number(n), "absolute+exact"});
  });
  action(p, "Obeleži mesto", "Ctrl+M", [this] { mark(); });
  auto marks = p->addMenu("Obeleživači");
  connect(marks, &QMenu::aboutToShow, this,
          [this, marks] { bookmarkMenu(marks); });
  discMenus(p);
  auto chapters = p->addMenu("Poglavlja");
  connect(chapters, &QMenu::aboutToShow, this, [this, chapters] {
    chapters->clear();
    for (int i = 0; i < number("chapters"); i++) {
      auto id = QByteArray::number(i), base = "chapter-list/" + id + "/";
      chapters->addAction(stamp(number((base + "time").constData())) + "  " +
                              value(base + "title"),
                          this,
                          [this, id] { command({"set", "chapter", id}); });
    }
  });
  cmd(p, "Prethodno poglavlje", "Ctrl+PgUp", {"add", "chapter", "-1"});
  cmd(p, "Sledeće poglavlje", "Ctrl+PgDown", {"add", "chapter", "1"});
  auto repeat = p->addMenu("Ponavljanje");
  cmd(repeat, "Označi A / B / poništi", "R", {"ab-loop"});
  action(repeat, "Ponavljaj trenutni titl", "E", [this] {
    auto a = number("sub-start", -1), b = number("sub-end", -1);
    if (a >= 0 && b > a) {
      command({"set", "ab-loop-a", QByteArray::number(a)});
      command({"set", "ab-loop-b", QByteArray::number(b)});
      command({"seek", QByteArray::number(a), "absolute+exact"});
    }
  });
  action(repeat, "Prekini A–B ili izađi iz celog ekrana", "Esc", [this] {
    if (mini) {
      setMini(false);
      return;
    }
    command({"set", "ab-loop-a", "no"});
    command({"set", "ab-loop-b", "no"});
    if (isFullScreen())
      showNormal();
  });
  cmd(repeat, "Ponavljaj fajl", "", {"cycle-values", "loop-file", "inf", "no"})
      ->setCheckable(true);
  auto sub = bar->addMenu("Titl");
  action(sub, "Pronađi titl na internetu…", "Ctrl+Shift+F",
         [this] { online(); });
  tracks(sub->addMenu("Zapis"), "sub", "sid");
  tracks(sub->addMenu("Drugi titl"), "sub", "secondary-sid");
  action(sub, "Dodaj titlove…", "Shift+F", [this] { chooseSubtitles(); });
  action(sub, "Ponovo učitaj sve spoljne titlove", "Ctrl+Shift+R",
         [this] { externalSubtitles(false); });
  action(sub, "Ukloni sve spoljne titlove", "",
         [this] { externalSubtitles(true); });
  auto second = sub->addMenu("Podešavanje drugog titla");
  step(second, "Kašnjenje 100 ms", "secondary-sub-delay", "0.1", "", "");
  cmd(second, "Vrati sinhronizaciju", "", {"set", "secondary-sub-delay", "0"});
  cmd(second, "Sakrij / prikaži", "", {"cycle", "secondary-sub-visibility"});
  cmd(sub, "Ponovo učitaj", "Shift+R", {"sub-reload"});
  cmd(sub, "Ukloni spoljni titl", "", {"sub-remove"});
  cmd(sub, "Sledeći zapis", "Shift+N", {"cycle", "sid"});
  cmd(sub, "Sakrij / prikaži", "Shift+H", {"cycle", "sub-visibility"});
  choices(sub, "Poravnanje", "sub-align-y", {"top", "center", "bottom"});
  step(sub, "Položaj", "sub-pos", "2", "W", "S");
  step(sub, "Veličina", "sub-scale", "0.1", "Ctrl++", "Ctrl+-");
  step(sub, "Kašnjenje 100 ms", "sub-delay", "0.1", "D", "A");
  cmd(sub, "Vrati sinhronizaciju", "Q", {"set", "sub-delay", "0"});
  auto v = bar->addMenu("Video");
  tracks(v->addMenu("Zapis"), "video", "vid");
  action(v, "Snimi kadar", "Ctrl+S", [this] { snapshot(false, true); });
  action(v, "Snimi bez titla", "", [this] { snapshot(false, false); });
  action(v, "Pregled i čuvanje kadra…", "Ctrl+Shift+S",
         [this] { snapshot(true, true); });
  choices(v, "Odnos stranica", "video-aspect-override",
          {"-1", "4:3", "16:9", "16:10", "1:1", "2.35:1"});
  action(v, "Podešavanje slike…", "Ctrl+B", [this] { tuningDialog(false); });
  auto cropping = v->addMenu("Isecanje kadra");
  for (auto [name, aspect] : {std::pair{"Izvorni kadar", -1.},
                              {"Prema prozoru", 0.},
                              {"4:3", 4. / 3},
                              {"16:10", 1.6},
                              {"16:9", 16. / 9},
                              {"1.85:1", 1.85},
                              {"2.35:1", 2.35},
                              {"1:1", 1.}}) {
    action(cropping, name, "", [this, aspect] { crop(aspect); });
  }
  auto align = v->addMenu("Poravnanje slike");
  for (auto [name, axis, amount] : {std::tuple{"Levo", "video-align-x", "-1"},
                                    {"Sredina vodoravno", "video-align-x", "0"},
                                    {"Desno", "video-align-x", "1"},
                                    {"Gore", "video-align-y", "-1"},
                                    {"Sredina uspravno", "video-align-y", "0"},
                                    {"Dole", "video-align-y", "1"}})
    cmd(align, name, "", {"set", axis, amount});
  cmd(v, "Promeni dubinu boje", "Ctrl+Alt+T",
      {"cycle-values", "dither-depth", "auto", "8", "10", "no"});
  auto quality = v->addMenu("Kvalitet skaliranja");
  for (auto [label, opt] :
       {std::pair{"Kvalitetnije uvećanje", "sigmoid-upscaling"},
        {"Kvalitetnije smanjenje", "correct-downscaling"}}) {
    auto a = quality->addAction(label, this, [this, opt](bool on) {
      auto setting = on ? "yes" : "no";
      prefs.setValue(opt, setting);
      command({"set", opt, setting});
    });
    a->setCheckable(true);
    connect(quality, &QMenu::aboutToShow, a,
            [this, a, opt] { a->setChecked(value(opt) == "yes"); });
  }
  action(v, "Promeni dithering", "Ctrl+Shift+T", [this] {
    QStringList modes{"fruit", "ordered", "no"};
    auto next = modes[(modes.indexOf(value("dither")) + 1) % modes.size()];
    prefs.setValue("dither", next);
    command({"set", "dither", next.toUtf8()});
  });
  choices(v, "Rotacija", "video-rotate", {"0", "90", "180", "270"});
  choices(v, "Interpolacija", "scale",
          {"bilinear", "bicubic", "lanczos", "ewa_lanczossharp", "spline36"});
  choices(v, "Interpolacija boje", "cscale",
          {"bilinear", "bicubic", "lanczos", "spline36"});
  cmd(v, "Promeni interpolaciju", "Ctrl+I",
      {"cycle-values", "scale", "bilinear", "lanczos", "spline36"});
  cmd(v, "Uklanjanje preplitanja", "Ctrl+D",
      {"cycle-values", "deinterlace", "yes", "no", "auto"});
  auto move = v->addMenu("Položaj i uvećanje");
  step(move, "Zum", "video-zoom", "0.1", "Alt+Up", "Alt+Down");
  step(move, "Pomeranje desno", "video-pan-x", "0.05", "Shift+D", "Shift+A");
  step(move, "Pomeranje dole", "video-pan-y", "0.05", "Shift+S", "Shift+W");
  cmd(move, "Popuni ekran", "", {"cycle-values", "panscan", "1", "0"});
  action(move, "Vrati položaj", "Shift+X", [this] {
    for (auto k : {"video-pan-x", "video-pan-y", "video-zoom", "panscan",
                   "video-align-x", "video-align-y"})
      command({"set", k, "0"});
  });
  auto colors = v->addMenu("Boje");
  step(colors, "Svetlina", "brightness", "2", "T", "G");
  step(colors, "Kontrast", "contrast", "2", "Y", "H");
  step(colors, "Zasićenost", "saturation", "2", "U", "J");
  step(colors, "Nijansa", "hue", "2", "I", "K");
  step(colors, "Gama", "gamma", "2", "", "");
  action(colors, "Vrati boje", "O", [this] {
    for (auto k : {"brightness", "contrast", "saturation", "hue", "gamma"})
      command({"set", k, "0"});
  });
  auto filters = v->addMenu("Filteri");
  QList<QAction *> effects;
  for (auto [name, filter] : {std::pair{"Ogledalo", "hflip"},
                              {"Vertikalno okretanje", "vflip"},
                              {"Negativ", "negate"},
                              {"Crno-belo", "format=fmt=gray"},
                              {"Oštrenje", "unsharp"},
                              {"Uklanjanje šuma", "hqdn3d"}}) {
    QByteArray tag = "@bomi_" + QByteArray(filter).split('=').first();
    auto a = filters->addAction(name, this, [this, tag, filter](bool on) {
      if (on)
        command({"vf", "add", tag + ":" + filter});
      else
        command({"vf", "remove", tag});
    });
    a->setCheckable(true);
    a->setData(tag);
    effects << a;
  }
  auto syncEffects = [this, effects] {
    auto chain = value("vf");
    for (auto a : effects)
      a->setChecked(chain.contains(a->data().toString() + ":"));
  };
  connect(filters, &QMenu::aboutToShow, this, syncEffects);
  filters->addSeparator();
  filters->addAction("Isključi sve filtere slike", this,
                     [effects, syncEffects] {
                       syncEffects();
                       for (auto a : effects)
                         if (a->isChecked())
                           a->trigger();
                     });
  auto audio = bar->addMenu("Zvuk");
  action(audio, "Ekvilajzer…", "Ctrl+E", [this] { tuningDialog(true); });
  tracks(audio->addMenu("Zapis"), "audio", "aid");
  auto channels = audio->addMenu("Raspored zvuka");
  for (auto [label, left, right] : {std::tuple{"Izvorni", "Levi", "Desni"},
                                    {"Zameni levi i desni", "Desni", "Levi"},
                                    {"Samo levi", "Levi", "Levi"},
                                    {"Samo desni", "Desni", "Desni"},
                                    {"Spoji u mono", "Oba", "Oba"}})
    channels->addAction(label, this, [this, left, right] {
      prefs.setValue("leftSource", left);
      prefs.setValue("rightSource", right);
      routeAudio(left, right);
    });
  action(audio, "Dodaj audio fajl…", "", [this] {
    auto path = QFileDialog::getOpenFileName(this, "Audio zapis");
    if (!path.isEmpty())
      command({"audio-add", path.toUtf8(), "select"});
  });
  cmd(audio, "Sledeći zapis", "Ctrl+A", {"cycle", "aid"})
      ->setShortcuts({QKeySequence("Ctrl+A"), QKeySequence("#")});
  action(audio, "Pojačaj", "Up",
         [this] { volume->setValue(volume->value() + volumeStep()); });
  action(audio, "Utišaj", "Down",
         [this] { volume->setValue(volume->value() - volumeStep()); });
  cmd(audio, "Isključi / uključi", "M", {"cycle", "mute"});
  step(audio, "Pojačanje 1 dB", "volume-gain", "1", "Ctrl+Up", "Ctrl+Down");
  cmd(audio, "Normalizacija", "N", {"af", "toggle", "dynaudnorm"})
      ->setCheckable(true);
  cmd(audio, "Korekcija visine tona", "Z", {"cycle", "audio-pitch-correction"});
  cmd(audio, "Promeni kanale", "Alt+C",
      {"cycle-values", "audio-channels", "stereo", "mono", "auto-safe"});
  step(audio, "Kašnjenje 100 ms", "audio-delay", "0.1", "]", "[");
  cmd(audio, "Vrati sinhronizaciju", "\\", {"set", "audio-delay", "0"});
  auto queue = bar->addMenu("Lista");
  action(queue, "Prikaži / sakrij", "L", [this] {
    if (mini)
      setMini(false);
    else
      list->setVisible(!list->isVisible());
  });
  action(queue, "Otvori listu…", "", [this] {
    auto path = QFileDialog::getOpenFileName(this, "Lista", {},
                                             "Liste (*.m3u *.m3u8 *.pls)");
    if (!path.isEmpty()) {
      command({"loadlist", path.toUtf8(), "replace"});
      setPlaylistVisible(true);
    }
  });
  action(queue, "Sačuvaj listu…", "", [this] {
    auto path = QFileDialog::getSaveFileName(this, "Sačuvaj listu", "Bomi.m3u8",
                                             "M3U8 (*.m3u8)");
    if (path.isEmpty())
      return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
      title->setText(file.errorString());
      return;
    }
    file.write("#EXTM3U\n");
    for (int i = 0; i < list->count(); i++)
      file.write(list->item(i)->data(Qt::UserRole).toByteArray() + "\n");
    if (!file.commit())
      title->setText(file.errorString());
  });
  action(queue, "Dodaj fajlove…", "Ctrl+Shift+O", [this] {
    auto paths = QFileDialog::getOpenFileNames(this, "Dodaj fajlove");
    for (auto path : paths)
      command({"loadfile", path.toUtf8(), "append-play"});
    setPlaylistVisible(true);
  });
  action(queue, "Dodaj adresu…", "", [this] {
    auto path = QInputDialog::getText(this, "Dodaj URL", "Adresa").trimmed();
    if (!path.isEmpty()) {
      command({"loadfile", path.toUtf8(), "append-play"});
      setPlaylistVisible(true);
    }
  });
  action(queue, "Ukloni izabrano", "Delete", [this] {
    if (list->currentRow() >= 0)
      command({"playlist-remove", QByteArray::number(list->currentRow())});
  });
  action(queue, "Pomeri nagore", "Alt+PgUp", [this] {
    int i = list->currentRow();
    if (i > 0)
      command(
          {"playlist-move", QByteArray::number(i), QByteArray::number(i - 1)});
  });
  action(queue, "Pomeri nadole", "Alt+PgDown", [this] {
    int i = list->currentRow();
    if (i >= 0 && i + 1 < list->count())
      command(
          {"playlist-move", QByteArray::number(i), QByteArray::number(i + 2)});
  });
  cmd(queue, "Izmešaj", "", {"playlist-shuffle"});
  cmd(queue, "Vrati redosled", "", {"playlist-unshuffle"});
  cmd(queue, "Ponavljaj listu", "",
      {"cycle-values", "loop-playlist", "inf", "no"})
      ->setCheckable(true);
  cmd(queue, "Isprazni", "", {"stop"});
  auto tools = bar->addMenu("Alatke");
  action(tools, "Poništi izmenu", "Ctrl+Z", [this] { restore(undo, redo); });
  action(tools, "Ponovi izmenu", "Ctrl+Shift+Z",
         [this] { restore(redo, undo); });
  action(tools, "Pregled titla…", "Shift+V", [this] { subtitleView(); });
  action(tools, "Biblioteka…", "Ctrl+L", [this] { library(); });
  auto favorites = tools->addMenu("Omiljeni fajlovi");
  connect(favorites, &QMenu::aboutToShow, this,
          [this, favorites] { favoriteMenu(favorites); });
  action(tools, "Dodaj ili ukloni iz omiljenih", "Ctrl+Shift+B", [this] {
    if (!idle)
      toggleFavorite(value("path"));
  });
  action(tools, "Ponovo učitaj izgled", "Ctrl+R", [this] { reloadPanel(); });
  action(tools, "Istorija…", "C", [this] { history(); });
  action(tools, "Podaci o reprodukciji…", "Tab", [this] { showInfo(); });
  action(tools, "Podešavanja…", "P", [this] { settings(); });
  action(tools, "Zatvori posle poslednjeg fajla", "", [this](bool checked) {
    autoExit = checked;
    waitingForIdle = false;
  })->setCheckable(true);
  auto window = bar->addMenu("Prozor");
  auto overlay = action(window, "Plutajuće kontrole", "Ctrl+Shift+L",
                        [this](bool checked) {
                          prefs.setValue("floating", checked);
                          layoutPanel();
                        });
  overlay->setCheckable(true);
  overlay->setChecked(prefs.value("floating", false).toBool());
  auto palette = window->addMenu("Tema prozora");
  for (QString theme : {"Ponoć", "Grafit", "Šuma", "Sumrak"}) {
    auto a = palette->addAction(theme, this, [this, theme] {
      prefs.setValue("theme", theme);
      applyTheme();
    });
    a->setCheckable(true);
    connect(palette, &QMenu::aboutToShow, a, [this, a, theme] {
      a->setChecked(prefs.value("theme", "Ponoć") == theme);
    });
  }
  auto themes = window->addMenu("Traka za reprodukciju");
  for (QString name : {"Standard", "simple", "modern", "GaN"}) {
    auto a = themes->addAction(name, this, [this, name] {
      prefs.setValue("panel", name);
      switchPanel(name);
      layoutPanel();
      refresh();
    });
    a->setCheckable(true);
    connect(themes, &QMenu::aboutToShow, this, [this, a, name] {
      a->setChecked(prefs.value("panel", "Standard") == name);
    });
  }
  action(window, "Ceo ekran", "F", [this] { fullScreen(!isFullScreen()); })
      ->setShortcuts(
          {QKeySequence("F"), QKeySequence("Return"), QKeySequence("Enter")});
  miniAction = action(window, "Slika u slici (PiP)", "Ctrl+P",
                      [this] { setMini(!mini); });
  miniAction->setCheckable(true);
  topAction = action(window, "Uvek na vrhu", "", [this](bool on) {
    setWindowFlag(Qt::WindowStaysOnTopHint, on);
    show();
  });
  topAction->setCheckable(true);
  action(window, "Prilagodi veličinu", "`", [this] { resizeVideo(0); });
  for (int i = 1; i <= 4; ++i)
    action(window, QString("%1%").arg(i * 100), QString::number(i),
           [this, i] { resizeVideo(i); });
  action(window, "Minimizuj", "Ctrl+Alt+M", [this] { showMinimized(); });
  action(window, "Maksimizuj ili vrati", "", [this] {
    if (mini)
      setMini(false);
    if (isFullScreen())
      fullScreen(false);
    isMaximized() ? showNormal() : showMaximized();
  });
  action(window, "Zatvori", "Ctrl+W", [this] { close(); });
  auto help = bar->addMenu("Pomoć");
  action(help, "Prečice…", "F1", [this] { shortcutHelp(); });
  action(help, "O programu Bomi…", "", [this] {
    QMessageBox::about(
        this, "O programu Bomi",
        QString("Bomi " BOMI_VERSION
                " • Qt 6\n\n%1\nFFmpeg %2\nQt %3\n\nGNU GPL v2 ili novija")
            .arg(value("mpv-version"), value("ffmpeg-version"), qVersion()));
  });
  for (auto a : actions()) {
    auto key = "shortcuts/" +
               QString::fromLatin1(a->shortcut()
                                       .toString(QKeySequence::PortableText)
                                       .toUtf8()
                                       .toHex());
    a->setProperty("settingKey", key);
    a->setProperty("defaultKey", a->shortcut());
    a->setProperty("defaults", QVariant::fromValue(a->shortcuts()));
    if (prefs.contains(key))
      a->setShortcuts(
          bindings(a, QKeySequence::fromString(prefs.value(key).toString(),
                                               QKeySequence::PortableText)));
  }
}
