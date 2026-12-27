// SPDX-License-Identifier: GPL-2.0-or-later
namespace frames {
static QString pictures() {
  auto dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
  return dir.isEmpty() ? QDir::homePath() : dir;
}
// mpv releases the event's byte array on the next mpv_wait_event call.
static QImage image(const mpv_node &node) {
  if (node.format != MPV_FORMAT_NODE_MAP)
    return {};
  int w = 0, h = 0, stride = 0;
  mpv_byte_array *bytes = nullptr;
  for (int i = 0; i < node.u.list->num; ++i) {
    auto &v = node.u.list->values[i];
    QByteArray key = node.u.list->keys[i];
    if (v.format == MPV_FORMAT_INT64) {
      if (key == "w")
        w = v.u.int64;
      if (key == "h")
        h = v.u.int64;
      if (key == "stride")
        stride = v.u.int64;
    }
    if (key == "data" && v.format == MPV_FORMAT_BYTE_ARRAY)
      bytes = v.u.ba;
  }
  if (!bytes || !bytes->data || w <= 0 || h <= 0 || stride < 4LL * w ||
      size_t(h - 1) * stride + 4ULL * w > bytes->size)
    return {};
  return QImage(static_cast<const uchar *>(bytes->data), w, h, stride,
                QImage::Format_RGBA8888)
      .copy();
}
} // namespace frames

void Player::capture(bool subs, std::function<void(QImage)> done) {
  const char *args[] = {"screenshot-raw", subs ? "subtitles" : "video", "rgba",
                        nullptr};
  auto id = ++frameId;
  if (mpv_command_async(h, id, args) < 0) {
    done({});
    return;
  }
  captures.insert(id, std::move(done));
}
void Player::snapshot(bool ask, bool subs) {
  if (idle || number("dwidth") <= 0) {
    title->setText("Najpre otvori video.");
    return;
  }
  if (!captures.isEmpty())
    return;
  QString folder = prefs.value("frameFolder", frames::pictures()).toString();
  QString ext = prefs.value("frameFormat", "png").toString();
  auto name = QDir(folder).filePath(
      "Bomi-" + QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss-zzz") +
      "." + ext);
  if (!ask) {
    capture(subs,
            [this, name](QImage image) { saveFrame(image, name, false); });
    return;
  }
  bool resume = value("pause") == "no";
  auto path = value("path");
  if (resume)
    command({"set", "pause", "yes"});
  capture(false, [this, name, path, resume](QImage raw) {
    capture(true, [this, name, path, resume, raw](QImage text) {
      if (value("path") != path)
        return;
      if (resume)
        command({"set", "pause", "no"});
      if (raw.isNull()) {
        title->setText("Snimanje kadra nije uspelo.");
        return;
      }
      QTimer::singleShot(
          0, this, [this, name, raw, text] { frameViewer(name, raw, text); });
    });
  });
}
bool Player::saveFrame(const QImage &image, const QString &path, bool replace) {
  if (image.isNull()) {
    title->setText("Snimanje kadra nije uspelo.");
    return false;
  }
  auto info = QFileInfo(path);
  if (!QDir().mkpath(info.absolutePath()) || (!replace && info.exists())) {
    title->setText("Ne mogu da napravim fajl • " + path);
    return false;
  }
  auto ext = info.suffix().toLower().toLatin1();
  QSaveFile out(path);
  if (!out.open(QIODevice::WriteOnly) ||
      !image.save(&out, ext.constData(),
                  ext == "png" ? -1
                               : prefs.value("frameQuality", 92).toInt()) ||
      !out.commit()) {
    title->setText("Greška pri čuvanju • " + path);
    return false;
  }
  title->setText("Sačuvan kadar • " + path);
  if (prefs.value("osd", true).toBool())
    command({"show-text", "Kadar je sačuvan", "1300"});
  return true;
}
void Player::frameViewer(QString name, QImage raw, QImage text) {
  QDialog dialog(this);
  dialog.setWindowTitle("Pregled kadra");
  dialog.resize(
      QSize(830, 550).boundedTo(screen()->availableGeometry().size()));
  QVBoxLayout layout(&dialog);
  QScrollArea area;
  area.setAlignment(Qt::AlignCenter);
  auto label = new QLabel;
  label->setObjectName("frameImage");
  area.setWidget(label);
  layout.addWidget(&area);
  QHBoxLayout tools;
  layout.addLayout(&tools);
  QCheckBox captions("Titl");
  captions.setEnabled(!text.isNull());
  captions.setChecked(!text.isNull());
  QPushButton minus("−"), plus("+"), original("100%"), fit("Uklopi"),
      copy("Kopiraj"), save("Sačuvaj…"), close("Zatvori");
  QLabel size;
  for (auto b : {&minus, &plus, &original, &fit})
    tools.addWidget(b);
  tools.addWidget(&size);
  tools.addStretch();
  tools.addWidget(&captions);
  for (auto b : {&copy, &save, &close})
    tools.addWidget(b);
  auto frame = [&]() -> const QImage & {
    return captions.isChecked() ? text : raw;
  };
  double zoom = 1;
  auto draw = [&] {
    zoom =
        qBound(0.02, zoom, qMax(1., 8192. / qMax(raw.width(), raw.height())));
    label->setScaledContents(true);
    label->setPixmap(QPixmap::fromImage(frame()));
    label->resize(frame().size() * zoom);
    size.setText(QString("%1 × %2   %3%")
                     .arg(frame().width())
                     .arg(frame().height())
                     .arg(qRound(zoom * 100)));
  };
  auto fitImage = [&] {
    zoom = qMin(1., qMin(double(area.viewport()->width()) / frame().width(),
                         double(area.viewport()->height()) / frame().height()));
    draw();
  };
  connect(&minus, &QPushButton::clicked, &dialog, [&] {
    zoom /= 1.25;
    draw();
  });
  connect(&plus, &QPushButton::clicked, &dialog, [&] {
    zoom *= 1.25;
    draw();
  });
  connect(&fit, &QPushButton::clicked, &dialog, fitImage);
  connect(&original, &QPushButton::clicked, &dialog, [&] {
    zoom = 1;
    draw();
  });
  connect(&captions, &QCheckBox::toggled, &dialog, draw);
  connect(&copy, &QPushButton::clicked, &dialog, [&] {
    QApplication::clipboard()->setImage(frame());
    copy.setText("Kopirano");
  });
  connect(&save, &QPushButton::clicked, &dialog, [&] {
    QFileDialog picker(&dialog, "Sačuvaj kadar",
                       QFileInfo(name).absolutePath());
    picker.setAcceptMode(QFileDialog::AcceptSave);
    picker.setNameFilters({"PNG (*.png)", "JPEG (*.jpg *.jpeg)"});
    picker.selectNameFilter(
        picker.nameFilters().at(name.endsWith(".png") ? 0 : 1));
    picker.selectFile(QFileInfo(name).fileName());
    picker.setDefaultSuffix(QFileInfo(name).suffix());
    connect(&picker, &QFileDialog::filterSelected, &picker, [&](QString f) {
      picker.setDefaultSuffix(f.startsWith("PNG") ? "png" : "jpg");
    });
    if (!picker.exec())
      return;
    auto path = picker.selectedFiles().first();
    if (!QStringList{"png", "jpeg", "jpg"}.contains(
            QFileInfo(path).suffix().toLower())) {
      QMessageBox::warning(&dialog, "Snimanje", "Izaberi PNG ili JPEG.");
      return;
    }
    if (saveFrame(frame(), path, true))
      dialog.accept();
    else
      QMessageBox::warning(&dialog, "Snimanje", title->text());
  });
  connect(&close, &QPushButton::clicked, &dialog, &QDialog::reject);
  QTimer::singleShot(0, &dialog, fitImage);
  dialog.exec();
}
