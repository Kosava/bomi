// SPDX-License-Identifier: GPL-2.0-or-later
void Player::setupTimeline() {
  preview = new QLabel(this, Qt::ToolTip | Qt::FramelessWindowHint);
  preview->setObjectName("timelinePreview");
  preview->setAttribute(Qt::WA_ShowWithoutActivating);
  preview->setAttribute(Qt::WA_TransparentForMouseEvents);
  preview->setAlignment(Qt::AlignCenter);
  preview->setStyleSheet(
      "background:#10151c;color:white;border:1px solid #637181;padding:5px;");
  seek->setMouseTracking(true);
  seek->setObjectName("timeline");
  previewTimer.setSingleShot(true);
  connect(&previewTimer, &QTimer::timeout, this, [this] {
    if (previewSecond < 0 || !preview->isVisible() ||
        !prefs.value("thumbnails", true).toBool())
      return;
    auto source = value("path");
    if (!QFileInfo(source).isFile() || number("dwidth") <= 0)
      return;
    if (decoder.state() != QProcess::NotRunning) {
      previewTimer.start(100);
      return;
    }
    decoding = previewSecond;
    decodingPath = source;
    decoder.start("/usr/bin/ffmpeg",
                  {"-v",
                   "error",
                   "-nostdin",
                   "-ss",
                   QString::number(decoding),
                   "-threads",
                   "2",
                   "-protocol_whitelist",
                   "file",
                   "-i",
                   source,
                   "-an",
                   "-sn",
                   "-frames:v",
                   "1",
                   "-vf",
                   "scale=208:117:force_original_aspect_ratio=decrease,pad=208:"
                   "118:(ow-iw)/2:(oh-ih)/2",
                   "-f",
                   "image2pipe",
                   "-vcodec",
                   "png",
                   "-"});
  });
  connect(&decoder, &QProcess::finished, this, [this](int status) {
    auto bytes = decoder.readAllStandardOutput();
    decoder.readAllStandardError();
    if (status || decodingPath != value("path") || !preview->isVisible() ||
        previewSecond != decoding)
      return;
    QPixmap pix;
    if (!pix.loadFromData(bytes, "PNG"))
      return;
    previewCache.insert(decoding, new QPixmap(pix));
    drawPreview();
  });
}
void Player::drawPreview() {
  if (previewSecond < 0)
    return;
  auto text = stamp(previewSecond);
  if (auto pix = previewCache.object(previewSecond)) {
    QPixmap result(pix->width(), pix->height() + 23);
    result.fill(QColor("#10151c"));
    QPainter p(&result);
    p.drawPixmap(0, 0, *pix);
    p.setPen(Qt::white);
    p.drawText(0, pix->height(), result.width(), 23, Qt::AlignCenter, text);
    p.end();
    preview->setPixmap(result);
  } else
    preview->setText(text);
  preview->adjustSize();
  auto area = screen()->availableGeometry();
  int x = qBound(area.left(), previewPoint.x() - preview->width() / 2,
                 qMax(area.left(), area.right() - preview->width()));
  preview->move(x, qMax(area.top(), previewPoint.y() - preview->height() - 20));
  preview->show();
}
void Player::hoverTimeline(double fraction, QPoint global) {
  if (fraction < 0 || idle || number("duration") <= 0) {
    previewTimer.stop();
    previewSecond = -1;
    preview->hide();
    return;
  }
  previewPoint = global;
  int time = qMax(
      0, int(qMin(fraction * number("duration"), number("duration") - 0.01)));
  if (time != previewSecond) {
    previewSecond = time;
    if (!previewCache.contains(time))
      previewTimer.start(180);
  }
  drawPreview();
}
QString Player::bookmarkKey() {
  auto path = value("path");
  if (!QFileInfo(path).isFile())
    return {};
  return "bookmarks/" + positionKey(path).section('/', 1);
}
void Player::mark() {
  auto k = bookmarkKey();
  if (k.isEmpty()) {
    title->setText("Obeleživači su dostupni za lokalne fajlove.");
    return;
  }
  auto time = number("time-pos", -1);
  if (time < 0)
    return;
  auto marks = prefs.value(k).toMap();
  auto id = QString::number(qRound64(time * 1000)).rightJustified(14, '0');
  marks[id] = stamp(int(time));
  prefs.setValue(k, marks);
  command({"show-text", ("Obeleženo  " + stamp(int(time))).toUtf8(), "1500"});
}
void Player::bookmarkMenu(QMenu *menu) {
  menu->clear();
  auto k = bookmarkKey();
  QVariantMap marks = k.isEmpty() ? QVariantMap{} : prefs.value(k).toMap();
  if (marks.isEmpty()) {
    menu->addAction("Nema obeleživača • Ctrl+M")->setEnabled(false);
    return;
  }
  for (auto it = marks.cbegin(); it != marks.cend(); ++it) {
    auto id = it.key();
    double seconds = id.toLongLong() / 1000.;
    auto m = menu->addMenu(it.value().toString().replace("&", "&&"));
    m->addAction("Idi na " + stamp(seconds), this, [this, k, seconds] {
      if (k == bookmarkKey())
        command(
            {"seek", QByteArray::number(seconds, 'f', 3), "absolute+exact"});
    });
    m->addAction("Preimenuj…", this, [this, k, id] {
      auto data = prefs.value(k).toMap();
      auto text =
          QInputDialog::getText(this, "Obeleživač", "Naziv", QLineEdit::Normal,
                                data.value(id).toString())
              .trimmed();
      if (!text.isEmpty()) {
        data[id] = text;
        prefs.setValue(k, data);
      }
    });
    m->addAction("Ukloni", this, [this, k, id] {
      auto data = prefs.value(k).toMap();
      data.remove(id);
      prefs.setValue(k, data);
    });
  }
}
