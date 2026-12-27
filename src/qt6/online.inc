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
  return !bytes.contains('\0') &&
         QString::fromUtf8(bytes).contains(QRegularExpression(
             R"(\d+:\d\d:\d\d[,.]\d+\s*-->\s*\d+:\d\d:\d\d)"));
}
} // namespace subtitles

void Player::online() {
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
  for (QString code :
       {"sr", "hr", "bs", "en", "sl", "mk", "de", "fr", "es", "it", "ru"})
    lang.addItem(code);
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
    QNetworkRequest req(url);
    req.setTransferTimeout(20000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::SameOriginRedirectPolicy);
    req.setRawHeader("User-Agent", "BomiQt v0.9.0");
    if (api) {
      req.setRawHeader("Api-Key", apiKey.toUtf8());
      req.setRawHeader("Accept", "application/json");
    }
    if (!body.isEmpty())
      req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto reply = body.isEmpty() ? net.get(req) : net.post(req, body);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
      if (reply->bytesAvailable() > 8 * 1024 * 1024)
        reply->abort();
    });
    connect(reply, &QNetworkReply::finished, &dialog, [&, reply, done] {
      reply->deleteLater();
      busy(false);
      int code =
          reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      if (reply->error() != QNetworkReply::NoError || code != 200) {
        status.setText(code == 401 || code == 403
                           ? "Proveri API ključ i dozvole."
                       : code == 406 || code == 429
                           ? "Dostignuto je ograničenje servisa."
                           : QString("Zahtev nije uspeo (HTTP %1).").arg(code));
        return;
      }
      done(reply->readAll());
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
