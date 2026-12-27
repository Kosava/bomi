// SPDX-License-Identifier: GPL-2.0-or-later
void Player::switchPanel(QString theme) {
  if (theme == "Standard") {
    panels->setCurrentIndex(0);
    return;
  }
  if (!quick) {
    quick = new QQuickWidget;
    quick->setResizeMode(QQuickWidget::SizeRootObjectToView);
    quick->setFocusPolicy(Qt::NoFocus);
    auto bridge = new Panel(quick);
    connect(bridge, &Panel::request, this, [this](QString key, double n) {
      if (key == "hover")
        hoverTimeline(n, QCursor::pos());
      else if (key == "toggle")
        toggle();
      else if (key == "prev")
        command({"playlist-prev"});
      else if (key == "next")
        command({"playlist-next"});
      else if (key == "mute")
        command({"cycle", "mute"});
      else if (key == "volume")
        volume->setValue(qRound(n * 100));
      else if (key == "position" && number("duration") > 0)
        command(
            {"seek", QByteArray::number(n * 100), "absolute-percent+exact"});
      else if (key == "seek")
        command({"seek", QByteArray::number(n)});
      else if (key == "list")
        list->setVisible(!list->isVisible());
      else if (key == "audio")
        command({"cycle", "aid"});
      else if (key == "sub")
        command({"cycle", "sid"});
    });
    quick->setInitialProperties({{"controller", QVariant::fromValue(bridge)}});
    quick->setSource(QUrl("qrc:/Panel.qml"));
    panels->addWidget(quick);
  }
  if (!quick->rootObject()) {
    panels->setCurrentIndex(0);
    title->setText("Nije moguće učitati QML kontrole");
    return;
  }
  quick->rootObject()->setProperty("theme", theme);
  quick->rootObject()->setProperty("accent", QColor(accent));
  quick->setFixedHeight(theme == "simple" ? 32 : theme == "modern" ? 110 : 90);
  panels->setCurrentWidget(quick);
  footer->setFixedHeight(quick->height());
}
