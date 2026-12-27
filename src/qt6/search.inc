// SPDX-License-Identifier: GPL-2.0-or-later
// Use a separate decoder so scanning never blocks the libmpv rendering thread.
void Player::blackFrame() {
  auto file = value("path");
  if (!QFileInfo(file).isFile()) {
    title->setText("Pretraga kadrova zahteva lokalni fajl");
    return;
  }
  double from = number("time-pos") + 0.1;
  QProgressDialog progress("Tražim sledeći crni kadar…", "Prekini", 0, 0, this);
  progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(0);
  QProcess proc;
  double found = -1;
  auto read = [&] {
    while (proc.canReadLine()) {
      auto line = proc.readLine();
      if (!line.contains("pts_time:"))
        continue;
      bool ok = false;
      auto offset = line.split(':').last().trimmed().toDouble(&ok);
      if (ok) {
        found = from + offset;
        progress.accept();
        return;
      }
    }
  };
  connect(&proc, &QProcess::readyReadStandardOutput, &progress, read);
  connect(&proc, &QProcess::finished, &progress, [&] {
    if (found < 0)
      read();
    progress.accept();
  });
  connect(&proc, &QProcess::errorOccurred, &progress,
          [&] { progress.reject(); });
  proc.start("/usr/bin/ffmpeg",
             {"-v", "error", "-nostdin", "-ss", QString::number(from, 'f', 3),
              "-protocol_whitelist", "file", "-i", file, "-an", "-sn", "-vf",
              "scale=96:-2,blackframe=amount=97:threshold=32,metadata=mode="
              "print:key=lavfi.blackframe.pblack:file=-:direct=1",
              "-f", "null", "-"});
  progress.exec();
  if (proc.state() != QProcess::NotRunning) {
    proc.kill();
    proc.waitForFinished(1000);
  }
  if (file != value("path") || progress.wasCanceled())
    return;
  if (found >= 0)
    command({"seek", QByteArray::number(found), "absolute+exact"});
  else
    title->setText("Crni kadar nije pronađen");
}

namespace captions {
static qint64 millis(const QString &text) {
  auto parts = text.split(QRegularExpression("[:,]"));
  return ((parts[0].toLongLong() * 60 + parts[1].toInt()) * 60 +
          parts[2].toInt()) *
             1000 +
         parts[3].toInt();
}
static QString time(qint64 ms) {
  return QString("%1:%2:%3,%4")
      .arg(ms / 3600000, 2, 10, QChar('0'))
      .arg(ms / 60000 % 60, 2, 10, QChar('0'))
      .arg(ms / 1000 % 60, 2, 10, QChar('0'))
      .arg(ms % 1000, 3, 10, QChar('0'));
}
static QByteArray shifted(const QString &text, qint64 offset) {
  static const QRegularExpression timing(
      R"((\d+:\d\d:\d\d,\d{3}) --> (\d+:\d\d:\d\d,\d{3}))");
  QString result;
  int index = 0;
  for (const auto &block : text.split("\n\n", Qt::SkipEmptyParts)) {
    auto match = timing.match(block);
    if (!match.hasMatch())
      continue;
    auto start = qMax<qint64>(0, millis(match.captured(1)) + offset);
    auto end = millis(match.captured(2)) + offset;
    if (end <= start)
      continue;
    result += QString::number(++index) + "\n" + time(start) + " --> " +
              time(end) + "\n" + block.section('\n', 2).trimmed() + "\n\n";
  }
  return result.toUtf8();
}
} // namespace captions
void Player::subtitleView() {
  const auto movie = value("path");
  const auto selected = value("sid");
  QString text;

  auto file = value("path");
  QString stream;
  for (int i = 0; i < number("track-list/count"); i++) {
    auto key = "track-list/" + QByteArray::number(i) + "/";
    if (value(key + "type") != "sub" || value(key + "id") != value("sid"))
      continue;
    auto external = value(key + "external-filename");
    if (!external.isEmpty()) {
      file = external;
      stream = "0:s:0";
    } else
      stream = "0:" + value(key + "ff-index");
    break;
  }
  if (!QFileInfo(file).isFile() || stream.isEmpty()) {
    title->setText("Izaberi tekstualni titl lokalnog fajla");
    return;
  }
  QDialog dialog(this);
  dialog.setWindowTitle("Pregled titla");
  dialog.resize(670, 480);
  QVBoxLayout layout(&dialog);
  QLineEdit search;
  search.setPlaceholderText("Pretraži titl • dvoklik za skok na repliku");
  QListWidget lines;
  layout.addWidget(&search);
  layout.addWidget(&lines);
  QHBoxLayout controls;
  QDoubleSpinBox delay;
  delay.setObjectName("syncDelay");
  delay.setDecimals(3);
  delay.setRange(-36000, 36000);
  delay.setSingleStep(0.1);
  delay.setSuffix(" s");
  delay.setValue(number("sub-delay"));
  QPushButton sync("Replika počinje sada"), save("Izvezi SRT…");
  sync.setAutoDefault(false);
  save.setAutoDefault(false);
  controls.addWidget(new QLabel("Kašnjenje"));
  controls.addWidget(&delay);
  controls.addWidget(&sync);
  controls.addWidget(&save);
  layout.addLayout(&controls);
  save.setEnabled(false);
  connect(&delay, &QDoubleSpinBox::valueChanged, &dialog, [&](double seconds) {
    if (movie == value("path") && selected == value("sid"))
      command({"set", "sub-delay", QByteArray::number(seconds, 'f', 3)});
  });
  connect(&sync, &QPushButton::clicked, &dialog, [&] {
    if (auto item = lines.currentItem())
      delay.setValue(number("time-pos") - item->data(Qt::UserRole).toDouble());
  });
  connect(&save, &QPushButton::clicked, &dialog, [&] {
    auto output = captions::shifted(text, qRound64(delay.value() * 1000));
    if (output.isEmpty()) {
      QMessageBox::warning(&dialog, "Izvoz",
                           "Sa ovim pomakom nema replika za izvoz.");
      return;
    }
    QFileInfo media(movie);
    auto path = QFileDialog::getSaveFileName(
        &dialog, "Izvezi pomereni titl",
        media.absolutePath() + "/" + media.completeBaseName() + ".sync.srt",
        "SubRip (*.srt)");
    if (path.isEmpty())
      return;
    if (!path.endsWith(".srt", Qt::CaseInsensitive) ||
        QFileInfo::exists(path)) {
      QMessageBox::warning(&dialog, "Izvoz",
                           "Izaberi novo ime sa nastavkom .srt. Postojeći "
                           "fajlovi ostaju nepromenjeni.");
      return;
    }
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
      QMessageBox::warning(&dialog, "Izvoz", out.errorString());
      return;
    }
    if (out.write(output) != output.size() || !out.flush()) {
      out.remove();
      QMessageBox::warning(&dialog, "Izvoz", "Upis nije uspeo.");
      return;
    }
    title->setText("Sačuvan titl • " + path);
  });
  QTimer guard;
  connect(&guard, &QTimer::timeout, &dialog, [&] {
    if (movie != value("path") || selected != value("sid"))
      dialog.reject();
  });
  guard.start(300);
  connect(&search, &QLineEdit::textChanged, &dialog, [&](QString s) {
    for (int i = 0; i < lines.count(); i++)
      lines.item(i)->setHidden(
          !lines.item(i)->text().contains(s, Qt::CaseInsensitive));
  });
  connect(&lines, &QListWidget::itemActivated, &dialog,
          [&](QListWidgetItem *item) {
            command({"seek",
                     QByteArray::number(item->data(Qt::UserRole).toDouble() +
                                        number("sub-delay")),
                     "absolute+exact"});
            dialog.accept();
          });
  QProcess proc;
  connect(&proc, &QProcess::finished, &dialog, [&] {
    text = QString::fromUtf8(proc.readAllStandardOutput()).replace("\r", "");
    QRegularExpression time("(\\d+):(\\d+):(\\d+),(\\d+) -->");
    int active = 0;
    double now = number("time-pos") - number("sub-delay");
    for (auto block : text.split("\n\n", Qt::SkipEmptyParts)) {
      auto m = time.match(block);
      if (!m.hasMatch())
        continue;
      double t = m.captured(1).toInt() * 3600 + m.captured(2).toInt() * 60 +
                 m.captured(3).toInt() + m.captured(4).toInt() / 1000.;
      auto item = new QListWidgetItem(
          stamp(t) + "   " + block.section('\n', 2).simplified(), &lines);
      item->setData(Qt::UserRole, t);
      if (t <= now)
        active = lines.count() - 1;
    }
    save.setEnabled(lines.count() > 0);
    if (lines.count())
      lines.setCurrentRow(active);
    else
      search.setPlaceholderText(
          "Nije moguće pročitati titl. Potreban je tekstualni zapis.");
  });
  proc.start("/usr/bin/ffmpeg",
             {"-v", "error", "-nostdin", "-protocol_whitelist", "file", "-i",
              file, "-map", stream, "-f", "srt", "-"});
  dialog.exec();
  if (proc.state() != QProcess::NotRunning) {
    proc.kill();
    proc.waitForFinished(1000);
  }
}
