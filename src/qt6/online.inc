// SPDX-License-Identifier: GPL-2.0-or-later
namespace subtitles {
struct Match {
  int id;
  QString name;
};
static QList<Match> parse(const QJsonObject &json) {
  QList<Match> matches;
  for (const auto &record : json["data"].toArray()) {
    auto attr = record.toObject()["attributes"].toObject();
    for (const auto &entry : attr["files"].toArray()) {
      auto f = entry.toObject();
      int id = f["file_id"].toInt();
      if (id > 0)
        matches.append(
            {id, QString("%1  •  %2  •  %3 ↓")
                     .arg(attr["language"].toString(),
                          f["file_name"].toString(attr["release"].toString()))
                     .arg(attr["download_count"].toInt())});
    }
  }
  return matches;
}
static QUrl searchUrl(QString name, QString language) {
  auto query =
      QUrl::toPercentEncoding(name.simplified().toLower()).replace("%20", "+");
  return QUrl::fromEncoded(
      "https://api.opensubtitles.com/api/v1/subtitles?languages=" +
      QUrl::toPercentEncoding(language) + "&query=" + query);
}
static bool valid(const QByteArray &bytes) {
  if (bytes.isEmpty() || bytes.size() > 8 * 1024 * 1024 || bytes.contains('\0'))
    return false;
  auto text = QString::fromUtf8(bytes);
  if (text.startsWith(QChar(0xfeff)))
    text.remove(0, 1);
  text.replace("\r\n", "\n").replace('\r', '\n');
  static const QRegularExpression cue(
      R"(^\s*(?:\d+[ \t]*\n)?(\d{1,6}):([0-5]\d):([0-5]\d)[,.](\d{3})[ \t]*-->[ \t]*(\d{1,6}):([0-5]\d):([0-5]\d)[,.](\d{3})[ \t]*\n)");
  auto match = cue.match(text);
  if (!match.hasMatch())
    return false;
  auto time = [&](int i) {
    return ((match.captured(i).toLongLong() * 60 +
             match.captured(i + 1).toInt()) *
                60 +
            match.captured(i + 2).toInt()) *
               1000 +
           match.captured(i + 3).toInt();
  };
  if (time(5) <= time(1))
    return false;
  auto line = text.mid(match.capturedEnd()).section('\n', 0, 0).trimmed();
  static const QRegularExpression markup(R"(<[^>]*>)");
  return !line.remove(markup).trimmed().isEmpty() && !line.contains("-->");
}
static void request(QNetworkAccessManager &net, QUrl url, QByteArray body,
                    QString apiKey, std::function<void(QByteArray)> done,
                    std::function<void(QString)> fail) {
  QNetworkRequest req(url);
  req.setTransferTimeout(20000);
  req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                   QNetworkRequest::SameOriginRedirectPolicy);
  req.setRawHeader("User-Agent", "BomiQt v0.9.0");
  if (!apiKey.isEmpty()) {
    req.setRawHeader("Api-Key", apiKey.toUtf8());
    req.setRawHeader("Accept", "application/json");
  }
  if (!body.isEmpty())
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  auto reply = body.isEmpty() ? net.get(req) : net.post(req, body);
  QObject::connect(reply, &QNetworkReply::readyRead, reply, [reply] {
    if (reply->bytesAvailable() > 8 * 1024 * 1024)
      reply->abort();
  });
  QObject::connect(reply, &QNetworkReply::finished, &net, [reply, done, fail] {
    reply->deleteLater();

    int code =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError || code != 200) {
      fail(code == 401 || code == 403 ? "Proveri API ključ i dozvole."
           : code == 406 || code == 429
               ? "Dostignuto je ograničenje servisa."
               : QString("Zahtev nije uspeo (HTTP %1).").arg(code));
      return;
    }
    done(reply->readAll());
  });
}
static QString movieHash(const QString &path) {
  QFile file(path);
  constexpr int block = 65536;
  if (!file.open(QIODevice::ReadOnly) || file.size() < 2 * block)
    return {};
  quint64 sum = file.size();
  for (qint64 offset : {qint64(0), file.size() - block}) {
    if (!file.seek(offset))
      return {};
    auto bytes = file.read(block);
    if (bytes.size() != block)
      return {};
    for (int i = 0; i < block; i += 8)
      sum += qFromLittleEndian<quint64>(bytes.constData() + i);
  }
  return QString::number(sum, 16).rightJustified(16, '0');
}
static int exactMatch(QByteArray bytes, QString language) {
  int best = 0, count = -1;
  for (auto record :
       QJsonDocument::fromJson(bytes).object()["data"].toArray()) {
    auto attr = record.toObject()["attributes"].toObject();
    auto files = attr["files"].toArray();
    if (!attr["moviehash_match"].toBool() ||
        attr["language"].toString() != language || files.size() != 1)
      continue;
    int id = files.first().toObject()["file_id"].toInt();
    int downloads = attr["download_count"].toInt();
    if (id > 0 && downloads > count) {
      best = id;
      count = downloads;
    }
  }
  return best;
}
static QString local(const QFileInfo &video, QString language) {
  const auto base = video.completeBaseName();
  const auto dir = video.absoluteDir();
  static const QMap<QString, QString> aliases = {
      {"sr", "srp"}, {"en", "eng"}, {"bs", "bos"}, {"hr", "hrv"},
      {"sl", "slv"}, {"mk", "mkd"}, {"de", "deu"}, {"fr", "fra"},
      {"es", "spa"}, {"it", "ita"}, {"ru", "rus"}};
  for (QString folder :
       {".", "Subs", "Subtitles", "Titlovi", "subs", "subtitles", "titlovi"}) {
    QDir sub(dir.filePath(folder));
    if (!sub.exists())
      continue;
    for (const auto &suffix :
         QStringList{"." + language, "." + aliases.value(language), ""})
      for (QString ext : {".srt", ".ass", ".ssa", ".vtt"}) {
        QFileInfo f(sub, base + suffix + ext);
        if (f.isFile() && f.isReadable() && f.size() > 0)
          return f.absoluteFilePath();
      }
  }
  return {};
}
} // namespace subtitles

bool Player::needsSubtitle() {
  if (idle || subtitleOff || value("sub-visibility") == "no" ||
      prefs.value("sub-auto", "exact") == "no")
    return false;
  bool video = false;
  for (int i = 0; i < number("track-list/count"); ++i) {
    auto p = "track-list/" + QByteArray::number(i) + "/";
    auto type = value(p + "type");
    if (type == "sub")
      return false;
    if (type == "video" && value(p + "albumart") != "yes" &&
        value(p + "image") != "yes")
      video = true;
  }
  return video;
}
void Player::autoSubtitle() {
  const auto path = value("path");
  QFileInfo video(path);
  if (!video.isFile() || !needsSubtitle())
    return;
  const auto language = prefs.value("auto-language", "sr").toString();
  if (!subtitles::languages.contains(language))
    return;
  auto local = subtitles::local(video, language);
  if (!local.isEmpty()) {
    subtitle(local);
    return;
  }
  if (!prefs.value("auto-download", false).toBool())
    return;
  if (apiKey.isEmpty()) {
    title->setText("OpenSubtitles • unesi API ključ u Podešavanja → Titl");
    return;
  }
  auto dest = video.absoluteDir().filePath(video.completeBaseName() + "." +
                                           language + ".srt");
  if (QFileInfo::exists(dest) || !QFileInfo(video.absolutePath()).isWritable())
    return;
  auto hash = subtitles::movieHash(path);
  if (hash.isEmpty())
    return;
  auto active = [this, generation = subtitleGeneration, path] {
    return generation == subtitleGeneration && value("path") == path &&
           needsSubtitle();
  };
  auto fail = [this, active](QString msg) {
    if (active())
      title->setText("OpenSubtitles • " + msg);
  };
  QUrl search("https://api.opensubtitles.com/api/v1/subtitles?languages=" +
              language + "&moviehash=" + hash);
  subtitles::request(
      *subtitleNet, search, {}, apiKey,
      [=, this](QByteArray data) {
        if (!active())
          return;
        int id = subtitles::exactMatch(data, language);
        if (!id) {
          fail("Nema tačnog podudaranja. Probaj Ctrl+Shift+F.");
          return;
        }
        QJsonObject params{{"file_id", id}, {"sub_format", "srt"}};
        subtitles::request(
            *subtitleNet, QUrl("https://api.opensubtitles.com/api/v1/download"),
            QJsonDocument(params).toJson(), apiKey,
            [=, this](QByteArray response) {
              if (!active())
                return;
              QUrl link(QJsonDocument::fromJson(response)
                            .object()["link"]
                            .toString());
              if (!link.isValid() || link.scheme() != "https" ||
                  link.host().isEmpty()) {
                fail("Neispravan link.");
                return;
              }
              subtitles::request(
                  *subtitleNet, link, {}, {},
                  [=, this](QByteArray bytes) {
                    if (!active())
                      return;
                    if (!subtitles::valid(bytes)) {
                      fail("Neispravan SRT titl.");
                      return;
                    }
                    QFile file(dest);
                    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
                      fail(file.errorString());
                      return;
                    }
                    if (file.write(bytes) != bytes.size() || !file.flush()) {
                      file.remove();
                      fail("Greška pri čuvanju titla.");
                      return;
                    }
                    file.close();
                    subtitle(dest);
                  },
                  fail);
            },
            fail);
      },
      fail);
}

void Player::online() {
  ++subtitleGeneration;
  QDialog dialog(this);
  dialog.resize(660, 430);
  dialog.setWindowTitle("OpenSubtitles • pronađi titl");
  QVBoxLayout layout(&dialog);
  auto original = value("path");
  QLineEdit query;
  if (QFileInfo(original).isFile())
    query.setText(
        QFileInfo(original).completeBaseName().replace('.', ' ').replace('_',
                                                                         ' '));
  query.setPlaceholderText("Naziv filma ili serije");
  QComboBox lang;
  lang.addItems(subtitles::languages);
  lang.setCurrentText(prefs.value("search-language", "sr").toString());
  QHBoxLayout row;
  row.addWidget(&query, 1);
  row.addWidget(&lang);
  layout.addLayout(&row);
  QLineEdit key;
  key.setEchoMode(QLineEdit::Password);
  key.setPlaceholderText(
      "API ključ za pretragu u plejeru • samo za ovu sesiju");
  key.setText(apiKey);
  layout.addWidget(&key);
  QPushButton find("Pretraži OpenSubtitles"), web("Pretraži preko Google-a"),
      save("Sačuvaj i učitaj titl…");
  QHBoxLayout buttons;
  buttons.addWidget(&find);
  buttons.addWidget(&web);
  layout.addLayout(&buttons);
  QListWidget results;
  layout.addWidget(&results);
  QLabel status(
      "Pretraga šalje upisani naslov i jezik. Možeš ih izmeniti pre slanja.");
  status.setTextFormat(Qt::PlainText);
  status.setWordWrap(true);
  layout.addWidget(&status);
  layout.addWidget(&save);
  save.setEnabled(false);
  QNetworkAccessManager net;
  auto busy = [&](bool yes) {
    for (QWidget *w :
         QList<QWidget *>{&query, &key, &lang, &find, &results, &web})
      w->setEnabled(!yes);
    save.setEnabled(!yes && results.currentItem());
  };
  connect(&results, &QListWidget::currentRowChanged, &dialog,
          [&](int i) { save.setEnabled(i >= 0); });
  connect(&web, &QPushButton::clicked, &dialog, [&] {
    if (query.text().trimmed().isEmpty())
      return;
    auto term = QString("site:opensubtitles.org %1 %2")
                    .arg(query.text(), lang.currentText());
    if (!QDesktopServices::openUrl(
            QUrl::fromEncoded("https://www.google.com/search?q=" +
                              QUrl::toPercentEncoding(term))))
      status.setText("Nije moguće otvoriti pregledač.");
  });
  auto request = [&](QUrl url, QByteArray body, bool api,
                     std::function<void(QByteArray)> done) {
    busy(true);
    subtitles::request(
        net, url, body, api ? apiKey : QString(),
        [&, done](QByteArray bytes) {
          busy(false);
          done(bytes);
        },
        [&](QString message) {
          busy(false);
          status.setText(message);
        });
  };
  connect(&find, &QPushButton::clicked, &dialog, [&] {
    if (query.text().trimmed().isEmpty()) {
      status.setText("Unesi naslov.");
      return;
    }
    apiKey = key.text().trimmed();
    if (apiKey.isEmpty()) {
      status.setText("Za direktnu pretragu unesi API ključ ili izaberi "
                     "pretragu u pregledaču.");
      return;
    }
    prefs.setValue("search-language", lang.currentText());
    results.clear();
    status.setText("Tražim titlove…");
    request(subtitles::searchUrl(query.text(), lang.currentText()), {}, true,
            [&](QByteArray bytes) {
              auto obj = QJsonDocument::fromJson(bytes).object();
              for (const auto &hit : subtitles::parse(obj)) {
                auto item = new QListWidgetItem(hit.name, &results);
                item->setData(Qt::UserRole, hit.id);
              }
              if (results.count())
                results.setCurrentRow(0);
              status.setText(
                  results.count() ? "Izaberi izdanje koje odgovara snimku."
                  : obj.contains("data")
                      ? "Nema rezultata. Probaj drugi naslov ili jezik."
                      : "Neispravan odgovor servisa.");
            });
  });
  connect(&save, &QPushButton::clicked, &dialog, [&] {
    if (!results.currentItem())
      return;
    auto info = QFileInfo(original);
    auto dest = info.isFile()
                    ? info.absolutePath() + "/" + info.completeBaseName()
                    : QDir::homePath() + "/Bomi";
    auto path = QFileDialog::getSaveFileName(
        &dialog, "Sačuvaj titl", dest + "." + lang.currentText() + ".srt",
        "SubRip (*.srt)");
    if (path.isEmpty())
      return;
    if (!path.endsWith(".srt", Qt::CaseInsensitive)) {
      status.setText("Izaberi ime sa nastavkom .srt");
      return;
    }
    QJsonObject params{
        {"file_id", results.currentItem()->data(Qt::UserRole).toInt()},
        {"sub_format", "srt"}};
    status.setText("Preuzimam titl…");
    request(QUrl("https://api.opensubtitles.com/api/v1/download"),
            QJsonDocument(params).toJson(), true, [&, path](QByteArray bytes) {
              QUrl link(
                  QJsonDocument::fromJson(bytes).object()["link"].toString());
              if (!link.isValid() || link.scheme() != "https" ||
                  link.host().isEmpty()) {
                status.setText("Neispravan link za preuzimanje.");
                return;
              }
              request(link, {}, false, [&, path](QByteArray data) {
                if (!subtitles::valid(data)) {
                  status.setText("Preuzeti fajl nije ispravan SRT titl.");
                  return;
                }
                QSaveFile file(path);
                if (!file.open(QIODevice::WriteOnly) ||
                    file.write(data) != data.size() || !file.commit()) {
                  status.setText(file.errorString());
                  return;
                }
                if (!idle && original == value("path"))
                  subtitle(path);
                title->setText("Sačuvan titl • " + path);
                dialog.accept();
              });
            });
  });
  dialog.exec();
}
