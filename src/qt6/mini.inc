// SPDX-License-Identifier: GPL-2.0-or-later
void Player::setupMini() {
  auto strip = [this](QWidget *&widget, QString name) {
    widget = new QWidget(this);
    widget->setObjectName(name);
    widget->setAttribute(Qt::WA_StyledBackground);
    widget->hide();
    auto row = new QHBoxLayout(widget);
    row->setContentsMargins(5, 4, 5, 4);
    row->setSpacing(4);
    return row;
  };
  auto button = [this](QHBoxLayout *row, QString label, QString hint, auto fn) {
    auto b = new QPushButton(label);
    b->setToolTip(hint);
    b->setAccessibleName(hint);
    b->setFocusPolicy(Qt::NoFocus);
    b->setFixedSize(40, 32);
    b->setStyleSheet("padding: 1px");
    row->addWidget(b);
    connect(b, &QPushButton::clicked, this, fn);
    return b;
  };
  auto row = strip(miniBar, "miniBar");
  miniPlay = button(row, "▶", "Reprodukcija ili pauza", [this] { toggle(); });
  miniPlay->setObjectName("miniPlay");
  miniSeek = new QSlider(Qt::Horizontal);
  miniSeek->installEventFilter(this);
  miniSeek->setFocusPolicy(Qt::NoFocus);
  miniSeek->setAccessibleName("Pozicija");
  row->addWidget(miniSeek, 1);
  connect(miniSeek, &QSlider::valueChanged, this, [this](int pos) {
    if (miniSeek->isSliderDown())
      miniSeek->setToolTip(stamp(pos));
  });
  connect(miniSeek, &QSlider::sliderReleased, this, [this] {
    command({"seek", QByteArray::number(miniSeek->value()), "absolute"});
  });
  miniMute = button(row, "", "Uključi ili isključi zvuk",
                    [this] { command({"cycle", "mute"}); });
  miniMute->setObjectName("miniMute");
  button(row, "⛶", "Ceo ekran (F)", [this] { fullScreen(true); });
  button(row, "↩", "Vrati glavni prozor (Esc)", [this] {
    setMini(false);
  })->setObjectName("miniBack");
  auto top = strip(fullBar, "fullBar");
  button(top, "PiP", "Slika u slici (Ctrl+P)", [this] { setMini(true); });
  button(top, "↩", "Izađi iz celog ekrana", [this] { fullScreen(false); });
}
void Player::setMini(bool on) {
  if (mini == on)
    return;
  hoverTimeline(-1, {});
  if (on) {
    // The window manager can report the fullscreen size until the next event
    // loop.
    previousGeometry = isFullScreen() && !beforeFullscreen.isEmpty()
                           ? beforeFullscreen
                           : saveGeometry();
    if (isFullScreen())
      showNormal();
    previousTop = windowFlags().testFlag(Qt::WindowStaysOnTopHint);
    previousList = !list->isHidden();
    if (isMaximized())
      showNormal();
  } else
    prefs.setValue("miniGeometry", saveGeometry());
  mini = on;
  miniAction->setChecked(on);
  topAction->setEnabled(!on);
  bar->setVisible(!on);
  header->setVisible(!on);
  list->setVisible(!on && previousList);
  layoutPanel();
  layout()->activate();
  setWindowFlag(Qt::WindowStaysOnTopHint, on || previousTop);
  if (on) {
    if (!restoreGeometry(prefs.value("miniGeometry").toByteArray())) {
      auto area = screen()->availableGeometry();
      QSize size(480, 270);
      size = size.boundedTo(area.size());
      resize(size);
      move(area.right() - width() - 26, area.bottom() - height() - 64);
    }
  } else
    restoreGeometry(previousGeometry);
  show();
  raise();
  activateWindow();
  refresh();
}
