// SPDX-License-Identifier: GPL-2.0-or-later
QString Player::mediaName() {
  auto path = value("path"), name = value("media-title");
  QUrl url(path);
  if (!streams::valid(url))
    return name;
  if (streamNames.contains(path)) {
    auto station = streamNames.value(path);
    auto song = value("metadata/icy-title");
    if (song.isEmpty())
      song = value("metadata/title");
    return song.isEmpty() || song == station ? station
                                             : station + "  •  " + song;
  }
  if (name.isEmpty() || name == path || name.contains("://") ||
      name.contains('?') || name == url.fileName())
    return url.host();
  return name;
}
void Player::networkDialog() {
  QDialog dialog(this);
  dialog.setWindowTitle("Internet • YouTube, IPTV i radio");
  dialog.resize(790, 550);
  QVBoxLayout layout(&dialog);
  QLineEdit input;
  input.setObjectName("streamUrl");
  input.setPlaceholderText(
      "Adresa videa, radio-stanice, IPTV kanala ili M3U liste");
  layout.addWidget(&input);
  QHBoxLayout controls;
  QComboBox quality;
  quality.addItem("YouTube • automatski", "");
  for (QString height : {"360", "480", "720", "1080", "1440", "2160"})
    quality.addItem("YouTube • " + height + "p", height);
  quality.addItem("YouTube • samo zvuk", "audio");
  quality.setCurrentIndex(
      qMax(0, quality.findData(prefs.value("webQuality", "").toString())));
  QPushButton playUrl("Otvori adresu"), fetch("Učitaj M3U adresu"),
      local("M3U fajl…");
  fetch.setObjectName("loadRemote");
  playUrl.setObjectName("start");
  controls.addWidget(&quality);
  controls.addStretch();
  controls.addWidget(&local);
  controls.addWidget(&fetch);
  controls.addWidget(&playUrl);
  layout.addLayout(&controls);
  QHBoxLayout filters;
  QComboBox groups;
  groups.setObjectName("streamGroups");
  QLineEdit search;
  search.setPlaceholderText("Pretraži kanale i stanice");
  search.setClearButtonEnabled(true);
  search.setObjectName("streamSearch");
  QCheckBox stars("Samo omiljeni");
  filters.addWidget(&search, 1);
  filters.addWidget(&groups);
  filters.addWidget(&stars);
  layout.addLayout(&filters);
  QTreeWidget rows;
  rows.setObjectName("stations");
  rows.setColumnCount(3);
  rows.setHeaderLabels({"Kanal ili stanica", "Grupa", "Izvor"});
  rows.setRootIsDecorated(false);
  rows.setUniformRowHeights(true);
  rows.header()->setSectionResizeMode(0, QHeaderView::Stretch);
  rows.setColumnWidth(1, 155);
  rows.setColumnWidth(2, 170);
  layout.addWidget(&rows);
  QLabel status;
  status.setTextFormat(Qt::PlainText);
  status.setWordWrap(true);
  layout.addWidget(&status);
  QHBoxLayout actions;
  QPushButton star("☆ Omiljeni"), add("Dodaj na listu"), play("Pokreni kanal"),
      close("Zatvori");
  play.setObjectName("playChannel");
  star.setObjectName("favoriteChannel");
  actions.addWidget(&star);
  actions.addStretch();
  actions.addWidget(&add);
  actions.addWidget(&play);
  actions.addWidget(&close);
  layout.addLayout(&actions);
  for (auto b : {&playUrl, &fetch, &local, &star, &add, &play, &close})
    b->setAutoDefault(false);
  QMap<QString, streams::Channel> favorites;
  for (auto item : prefs.value("stations").toList()) {
    auto ch = streams::Channel::from(item);
    if (streams::valid(QUrl(ch.url)))
      favorites.insert(ch.url, ch);
  }
  auto chosen = [&]() -> streams::Channel {
    auto item = rows.currentItem();
    if (item && !item->isHidden())
      return streams::Channel::from(item->data(0, Qt::UserRole));
    return {};
  };
  auto update = [&] {
    auto ch = chosen();
    star.setEnabled(!ch.url.isEmpty());
    add.setEnabled(!ch.url.isEmpty());
    play.setEnabled(!ch.url.isEmpty());
    star.setText(favorites.contains(ch.url) ? "★ Ukloni iz omiljenih"
                                            : "☆ Dodaj u omiljene");
  };
  auto filter = [&] {
    int count = 0;
    QTreeWidgetItem *first = nullptr;
    for (int i = 0; i < rows.topLevelItemCount(); i++) {
      auto item = rows.topLevelItem(i);
      bool show = (groups.currentIndex() <= 0 ||
                   groups.currentText() == item->text(1)) &&
                  (item->text(0) + " " + item->text(1) + " " + item->text(2))
                      .contains(search.text().trimmed(), Qt::CaseInsensitive);
      item->setHidden(!show);
      if (show) {
        ++count;
        if (!first)
          first = item;
      }
    }
    rows.setCurrentItem(first);
    update();
    status.setText(count ? QString("Prikazano kanala i stanica • %1").arg(count)
                         : "Otvori adresu, učitaj listu ili promeni pretragu.");
  };
  auto populate = [&] {
    auto group = groups.currentText();
    auto address = chosen().url;
    QTreeWidgetItem *restore = nullptr;
    QSignalBlocker block(groups);
    groups.clear();
    groups.addItem("Sve grupe");
    rows.setUpdatesEnabled(false);
    rows.clear();
    QSet<QString> names;
    auto channels = stars.isChecked() || catalogue.isEmpty()
                        ? favorites.values()
                        : catalogue;
    for (const auto &ch : channels) {
      auto item = new QTreeWidgetItem(
          &rows, {(favorites.contains(ch.url) ? "★ " : "") + ch.name, ch.group,
                  QUrl(ch.url).host()});
      item->setData(0, Qt::UserRole, ch.data());
      if (ch.url == address)
        restore = item;
      if (!ch.group.isEmpty())
        names.insert(ch.group);
    }
    auto sorted = names.values();
    sorted.sort(Qt::CaseInsensitive);
    groups.addItems(sorted);
    groups.setCurrentText(group);
    rows.setUpdatesEnabled(true);
    filter();
    if (restore && !restore->isHidden())
      rows.setCurrentItem(restore);
  };
  auto direct = [&] {
    auto url = QUrl::fromUserInput(input.text().trimmed());
    return streams::valid(url)
               ? streams::Channel{url.host(), "",
                                  url.toString(QUrl::FullyEncoded)}
               : streams::Channel{};
  };
  auto startStream = [&](streams::Channel ch, bool enqueue) {
    if (ch.url.isEmpty()) {
      status.setText("Unesi ispravnu HTTP, HTTPS, RTSP ili RTMP adresu.");
      return;
    }
    if (streams::youtube(QUrl(ch.url).host()) &&
        QStandardPaths::findExecutable("yt-dlp").isEmpty()) {
      status.setText("Za YouTube instaliraj paket yt-dlp.");
      return;
    }
    auto choice = quality.currentData().toString();
    prefs.setValue("webQuality", choice);
    mpv_set_property_string(h, "ytdl-format",
                            streams::format(choice).constData());
    if (ch.name != QUrl(ch.url).host())
      streamNames.insert(ch.url, ch.name);
    if (enqueue && list->count()) {
      command({"loadfile", ch.url.toUtf8(), "append"});
      setPlaylistVisible(true);
    } else {
      title->setText("Povezivanje • " + ch.name);
      load({ch.url});
    }
    dialog.accept();
  };
  auto importList = [&](QByteArray data, QUrl url) {
    auto parsed = streams::parse(data, url);
    if (parsed.hls) {
      if (url.isLocalFile()) {
        load({url.toLocalFile()});
        dialog.accept();
      } else
        startStream({url.host(), "", url.toString(QUrl::FullyEncoded)}, false);
      return;
    }
    if (parsed.channels.isEmpty()) {
      status.setText("Nema mrežnih kanala u listi. Za lokalne pesme koristi "
                     "Lista → Otvori listu.");
      return;
    }
    catalogue = parsed.channels;
    stars.setChecked(false);
    search.clear();
    populate();
  };
  connect(&playUrl, &QPushButton::clicked, &dialog,
          [&] { startStream(direct(), false); });
  connect(&input, &QLineEdit::returnPressed, &playUrl, &QPushButton::click);
  connect(&groups, &QComboBox::currentIndexChanged, &dialog, filter);
  connect(&search, &QLineEdit::textChanged, &dialog, filter);
  connect(&stars, &QCheckBox::toggled, &dialog, populate);
  connect(&rows, &QTreeWidget::currentItemChanged, &dialog, update);
  connect(&rows, &QTreeWidget::itemActivated, &dialog,
          [&] { startStream(chosen(), false); });
  connect(&play, &QPushButton::clicked, &dialog,
          [&] { startStream(chosen(), false); });
  connect(&add, &QPushButton::clicked, &dialog,
          [&] { startStream(chosen(), true); });
  connect(&close, &QPushButton::clicked, &dialog, &QDialog::reject);
  auto favorite = [&](streams::Channel ch) {
    if (ch.url.isEmpty()) {
      status.setText("Izaberi kanal ili unesi adresu.");
      return;
    }
    if (favorites.contains(ch.url))
      favorites.remove(ch.url);
    else {
      bool ok = false;
      auto name = QInputDialog::getText(
                      &dialog, "Omiljeni",
                      "Naziv • cela adresa se čuva lokalno bez šifrovanja",
                      QLineEdit::Normal, ch.name, &ok)
                      .trimmed();
      if (!ok || name.isEmpty())
        return;
      ch.name = name;
      favorites.insert(ch.url, ch);
    }
    QVariantList data;
    for (auto ch : favorites)
      data << ch.data();
    prefs.setValue("stations", data);
    populate();
  };
  connect(&star, &QPushButton::clicked, &dialog, [&] { favorite(chosen()); });
  auto bookmark =
      input.addAction(style()->standardIcon(QStyle::SP_DialogSaveButton),
                      QLineEdit::TrailingPosition);
  bookmark->setToolTip("Sačuvaj upisanu adresu u omiljenim stanicama");
  connect(bookmark, &QAction::triggered, &dialog, [&] {
    auto ch = direct();
    if (favorites.contains(ch.url)) {
      status.setText("Adresa je već u omiljenim stanicama.");
      return;
    }
    favorite(ch);
  });
  constexpr int limit = 12 * 1024 * 1024;
  connect(&local, &QPushButton::clicked, &dialog, [&] {
    auto path =
        QFileDialog::getOpenFileName(&dialog, "Učitaj IPTV ili radio listu", {},
                                     "M3U (*.m3u *.m3u8);;Svi fajlovi (*)");
    if (path.isEmpty())
      return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > limit) {
      status.setText("Lista nije čitljiva ili je veća od 12 MiB.");
      return;
    }
    importList(file.read(limit), QUrl::fromLocalFile(path));
  });
  QNetworkAccessManager net;
  connect(&fetch, &QPushButton::clicked, &dialog, [&] {
    auto url = QUrl(direct().url);
    if (url.scheme() != "https" && url.scheme() != "http") {
      status.setText("Unesi HTTP ili HTTPS adresu liste.");
      return;
    }
    QNetworkRequest req(url);
    req.setTransferTimeout(15000);
    req.setRawHeader("User-Agent", "BomiQt/0.9");
    auto reply = net.get(req);
    fetch.setEnabled(false);
    local.setEnabled(false);
    status.setText("Učitavam listu…");
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
      if (reply->bytesAvailable() > limit)
        reply->abort();
    });
    connect(reply, &QNetworkReply::finished, &dialog, [&, reply] {
      fetch.setEnabled(true);
      local.setEnabled(true);
      reply->deleteLater();
      if (reply->bytesAvailable() > limit) {
        status.setText("Lista je veća od 12 MiB.");
        return;
      }
      if (reply->error() != QNetworkReply::NoError) {
        status.setText(
            "Učitavanje nije uspelo. Proveri adresu i pristup listi.");
        return;
      }
      importList(reply->readAll(), reply->url());
    });
  });
  populate();
  input.setFocus();
  dialog.exec();
}
