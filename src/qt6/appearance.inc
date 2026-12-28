// SPDX-License-Identifier: GPL-2.0-or-later
void Player::applyTheme() {
  struct Palette {
    QString base, button, hover, accent, ink, muted;
  };
  static const QMap<QString, Palette> colors = {
      {"Ponoć",
       {"#101620", "#212c3c", "#304c69", "#82c9ff", "#edf4ff", "#a5b6ca"}},
      {"Grafit",
       {"#1c1d21", "#303238", "#464951", "#d5d9e2", "#f4f5f8", "#b5bac4"}},
      {"Šuma",
       {"#101c1c", "#1c3333", "#23534c", "#75dfbb", "#ebfff6", "#9dbfb4"}},
      {"Sumrak",
       {"#1e1729", "#352945", "#573b71", "#d3a2ff", "#faf3ff", "#c1abc9"}}};
  auto p =
      colors.value(prefs.value("theme", "Ponoć").toString(), colors["Ponoć"]);
  accent = p.accent;
  setStyleSheet(QString(R"(
    QWidget {background:%1;color:%5;font-size:14px;selection-background-color:%3;selection-color:%5;}
    QMenuBar {padding:3px 6px;border-bottom:1px solid %2;}
    QMenuBar::item {padding:5px 8px;border-radius:4px;}
    QMenu {border:1px solid %3;padding:4px;}
    QMenu::item {padding:6px 28px 6px 22px;border-radius:4px;}
    QMenu::separator {height:1px;background:%2;margin:4px;}
    QPushButton,QComboBox {background:%2;border:1px solid transparent;border-radius:7px;padding:6px 11px;}
    QComboBox QLineEdit {background:%2;}
    QPushButton:hover,QMenu::item:selected,QMenuBar::item:selected,QComboBox:hover {background:%3;}
    QPushButton:pressed {border:1px solid %4;}
    QPushButton:disabled,QLabel#hint {color:%6;}
    QPushButton#start {background:%4;color:#101720;font-weight:600;padding:10px 18px;}
    QPushButton#start:hover {background:%5;}
    QPushButton#play {background:%3;border:1px solid %4;}
    QSlider::groove:horizontal {height:5px;background:%3;border-radius:2px;}
    QSlider::sub-page:horizontal {background:%4;border-radius:2px;}
    QSlider::handle:horizontal {background:%5;width:12px;margin:-4px 0;border-radius:6px;}
    QSlider::handle:horizontal:hover {background:%4;}
    QListWidget {border:none;padding:4px;}
    QListWidget::item {padding:9px 7px;border-radius:5px;}
    QListWidget::item:selected {background:%3;}
    QListWidget::item:hover:!selected {background:%2;}
    QLabel#brand {font-size:34px;font-weight:700;letter-spacing:1px;}
    QWidget#welcome {background:qradialgradient(cx:0.5,cy:0.44,radius:0.76,fx:0.5,fy:0.44,stop:0 %2,stop:1 %1);}
    QWidget#welcome QLabel {background:transparent;}
    QWidget#transport {background:%1;border-radius:12px;}
    QLabel#time {color:%4;font-weight:600;}
    QTabBar::tab:selected {background:%3;}
    QToolTip {color:%5;background:%2;border:1px solid %3;}
  )")
                    .arg(p.base, p.button, p.hover, p.accent, p.ink, p.muted));
  if (quick && quick->rootObject())
    quick->rootObject()->setProperty("accent", QColor(accent));
}

void Player::setupWelcome() {
  welcome = new QWidget(video);
  welcome->setObjectName("welcome");
  welcome->setAttribute(Qt::WA_StyledBackground);
  auto center = new QVBoxLayout(welcome);
  center->setSpacing(10);
  center->addStretch();
  auto logo = new QLabel;
  logo->setPixmap(
      QPixmap(":/bomi128.png")
          .scaled(84, 84, Qt::KeepAspectRatio, Qt::SmoothTransformation));
  center->addWidget(logo, 0, Qt::AlignCenter);
  auto brand = new QLabel("bomi");
  brand->setObjectName("brand");
  center->addWidget(brand, 0, Qt::AlignCenter);
  auto hint = new QLabel("Prevuci video, muziku ili fasciklu u prozor");
  hint->setObjectName("hint");
  center->addWidget(hint, 0, Qt::AlignCenter);
  center->addSpacing(8);
  auto row = new QHBoxLayout;
  row->addStretch();
  auto add = [&](QString text, auto method) {
    auto button = new QPushButton(text);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    row->addWidget(button);
    connect(button, &QPushButton::clicked, this, method);
    return button;
  };
  add("Otvori fajl", &Player::choose)->setObjectName("start");
  add("Fascikla", &Player::openFolder);
  add("Internet", &Player::networkDialog);
  add("Istorija", &Player::history);
  row->addStretch();
  center->addLayout(row);
  center->addStretch();
  welcome->setGeometry(video->rect());
}

void Player::positionPanel() {
  if (!floating)
    return;
  auto area = video->geometry();
  if (mini) {
    miniBar->setGeometry(area.left(), area.bottom() + 1 - 42, area.width(), 42);
    return;
  }
  fullBar->adjustSize();
  fullBar->move(area.right() - fullBar->width() - 14, area.top() + 14);
  const int margin = area.width() > 680 ? 18 : 0;
  int maxWidth = quick && panels->currentWidget() == quick &&
                         quick->rootObject() &&
                         quick->rootObject()->property("theme") == "modern"
                     ? 540
                     : 930;
  int width = qMin(area.width() - margin * 2, maxWidth);
  if (width < 1)
    return;
  int y = area.bottom() + 1 - qRound(reveal * (footer->height() + margin));
  footer->setGeometry(area.center().x() - width / 2 + 1, y, width,
                      footer->height());
}

void Player::showPanel(bool visible, bool animate) {
  if (!floating)
    return;
  if (mini) {
    positionPanel();
    miniBar->setVisible(visible);
    if (visible)
      miniBar->raise();
    return;
  }
  fullBar->setVisible(visible && isFullScreen());
  if (fullBar->isVisible())
    fullBar->raise();
  auto target = visible ? 1. : 0.;
  if (visible) {
    footer->show();
    footer->raise();
  }
  if (slide.state() == QAbstractAnimation::Running &&
      slide.endValue().toDouble() == target && animate)
    return;
  slide.stop();
  if (!animate || !prefs.value("animations", true).toBool() ||
      qFuzzyCompare(reveal, target)) {
    reveal = target;
    positionPanel();
    footer->setVisible(visible);
    return;
  }
  slide.setStartValue(reveal);
  slide.setEndValue(target);
  slide.start();
}

void Player::layoutPanel() {
  slide.stop();
  hideControls.stop();
  video->unsetCursor();
  fullBar->hide();
  miniBar->hide();
  bool overlay =
      mini || isFullScreen() || prefs.value("floating", false).toBool();
  if (overlay && !floating)
    layout()->removeWidget(footer);
  if (!overlay && floating)
    layout()->addWidget(footer);
  floating = overlay;
  if (mini) {
    footer->hide();
    showPanel(true, false);
    if (!idle)
      hideControls.start(prefs.value("cursorDelay", 2200).toInt());
    return;
  }
  if (!overlay) {
    footer->show();
    return;
  }
  auto item = panels->currentWidget();
  footer->setFixedHeight(item == quick ? quick->height()
                                       : item->sizeHint().height());
  showPanel(!isFullScreen() || idle, false);
  if (isFullScreen() && !idle)
    video->setCursor(Qt::BlankCursor);
  if (!idle && !isFullScreen())
    hideControls.start(prefs.value("cursorDelay", 2200).toInt());
}

void Player::setupPanel() {
  footer->setObjectName("controls");
  footer->installEventFilter(this);
  clock->setObjectName("time");
  panels->widget(0)->setObjectName("transport");
  panels->widget(0)->setAttribute(Qt::WA_StyledBackground);
  slide.setDuration(175);
  slide.setEasingCurve(QEasingCurve::OutCubic);
  connect(&slide, &QVariantAnimation::valueChanged, this, [this](QVariant v) {
    reveal = v.toDouble();
    positionPanel();
  });
  connect(&slide, &QVariantAnimation::finished, this, [this] {
    if (floating && reveal == 0)
      footer->hide();
  });
  hideControls.setSingleShot(true);
  connect(&hideControls, &QTimer::timeout, this, [this] {
    if (!floating || idle)
      return;
    if ((mini && (miniBar->underMouse() || miniSeek->isSliderDown())) ||
        (isFullScreen() && fullBar->underMouse()) ||
        (footer->isVisible() && footer->underMouse()) || seek->isSliderDown() ||
        volume->isSliderDown() || QApplication::activePopupWidget()) {
      hideControls.start(500);
      return;
    }
    showPanel(false);
    if (isFullScreen())
      video->setCursor(Qt::BlankCursor);
  });
}
