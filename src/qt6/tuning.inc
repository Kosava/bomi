// SPDX-License-Identifier: GPL-2.0-or-later
namespace tuning {
static const QList<QByteArray> colors = {"brightness", "contrast", "saturation",
                                         "hue", "gamma"};
static const QStringList labels = {"Svetlina", "Kontrast", "Zasićenost",
                                   "Nijansa", "Gama"};
static const QList<int> bands = {31,   63,   125,  250,  500,
                                 1000, 2000, 4000, 8000, 16000};
static QByteArray graph(const QVariantMap &values) {
  QList<QByteArray> filters;
  for (auto f : bands) {
    int db = qBound(-12, values.value(QString::number(f)).toInt(), 12);
    if (db)
      filters << "equalizer=f=" + QByteArray::number(f) +
                     ":t=o:w=1:g=" + QByteArray::number(db);
  }
  return filters.join(',');
}
} // namespace tuning
void Player::applyTuning(const QVariantMap &values) {
  for (auto k : tuning::colors) {
    int v = qBound(-100, values.value(k).toInt(), 100);
    if (number(k.constData()) != v)
      command({"set", k, QByteArray::number(v)});
  }
  auto graph = tuning::graph(values);
  if (graph != activeGraph) {
    if (graph.isEmpty())
      command({"af", "remove", "@bomi_eq"});
    else
      command({"af", "add", "@bomi_eq:lavfi=[" + graph + "]"});
    activeGraph = graph;
  }
}
void Player::tuningDialog(bool audio) {
  QDialog dialog(this);
  dialog.setWindowTitle("Slika i zvuk");
  QVBoxLayout layout(&dialog);
  QTabWidget tabs;
  layout.addWidget(&tabs);
  auto picture = new QWidget;
  auto sound = new QWidget;
  tabs.addTab(picture, "Boje slike");
  tabs.addTab(sound, "Ekvilajzer");
  tabs.setCurrentIndex(audio ? 1 : 0);
  auto grid = new QGridLayout(picture);
  auto bands = new QGridLayout(sound);
  QVariantMap initial = prefs.value("tuning").toMap();
  for (auto k : tuning::colors)
    initial[k] = int(number(k.constData()));
  QMap<QString, QSlider *> sliders;
  QTimer preview;
  preview.setSingleShot(true);
  preview.setInterval(100);
  auto slider = [&](QString name, bool vertical, int limit) {
    auto s = new QSlider(vertical ? Qt::Vertical : Qt::Horizontal);
    s->setObjectName("tune-" + name);
    s->setRange(-limit, limit);
    s->setValue(initial.value(name).toInt());
    s->setTickPosition(QSlider::TicksBothSides);
    s->setTickInterval(limit / 2);
    sliders[name] = s;
    connect(s, &QSlider::valueChanged, &dialog, [&] { preview.start(); });
    return s;
  };
  for (int i = 0; i < tuning::colors.size(); i++) {
    auto s = slider(tuning::colors[i], false, 100);
    auto numeric = new QSpinBox;
    numeric->setRange(-100, 100);
    numeric->setValue(s->value());
    connect(s, &QSlider::valueChanged, numeric, &QSpinBox::setValue);
    connect(numeric, &QSpinBox::valueChanged, s, &QSlider::setValue);
    grid->addWidget(new QLabel(tuning::labels[i]), i, 0);
    grid->addWidget(s, i, 1);
    grid->addWidget(numeric, i, 2);
  }
  for (int i = 0; i < tuning::bands.size(); i++) {
    int f = tuning::bands[i];
    auto s = slider(QString::number(f), true, 12);
    auto text = new QLabel(QString::number(s->value()) + " dB");
    connect(s, &QSlider::valueChanged, text,
            [text](int db) { text->setText(QString::number(db) + " dB"); });
    bands->addWidget(text, 0, i, Qt::AlignHCenter);
    bands->addWidget(s, 1, i, Qt::AlignHCenter);
    bands->addWidget(new QLabel(f < 1000 ? QString::number(f)
                                         : QString::number(f / 1000) + "k"),
                     2, i, Qt::AlignHCenter);
  }
  auto presets = new QComboBox;
  presets->addItems({"Izaberi zvučni profil…", "Ravno", "Govor",
                     "Naglašeni bas", "Film", "Tiho slušanje"});
  bands->addWidget(presets, 3, 0, 1, 10);
  connect(presets, &QComboBox::activated, &dialog, [&](int index) {
    static const int gains[][10] = {{},
                                    {},
                                    {-6, -5, -4, -2, 0, 2, 4, 3, 0, -2},
                                    {5, 5, 4, 2, 0, -1, -1, 0, 1, 1},
                                    {3, 3, 1, 0, -1, 1, 2, 2, 1, 1},
                                    {4, 3, 2, 0, 0, 0, 1, 2, 3, 3}};
    if (index)
      for (int i = 0; i < 10; i++)
        sliders[QString::number(tuning::bands[i])]->setValue(gains[index][i]);
  });
  auto read = [&] {
    QVariantMap result;
    for (auto i = sliders.cbegin(); i != sliders.cend(); ++i)
      result[i.key()] = i.value()->value();
    return result;
  };
  connect(&preview, &QTimer::timeout, &dialog, [&] { applyTuning(read()); });
  QHBoxLayout profiles;
  QComboBox saved;
  saved.setEditable(true);
  auto profilesMap = prefs.value("tuningProfiles").toMap();
  saved.addItems(profilesMap.keys());
  saved.setCurrentIndex(-1);
  saved.lineEdit()->setPlaceholderText("Ime profila slike i zvuka");
  QPushButton store("Sačuvaj profil"), remove("Ukloni");
  profiles.addWidget(&saved, 1);
  profiles.addWidget(&store);
  profiles.addWidget(&remove);
  layout.addLayout(&profiles);
  connect(&saved, &QComboBox::activated, &dialog, [&] {
    auto data = profilesMap.value(saved.currentText()).toMap();
    for (auto i = sliders.cbegin(); i != sliders.cend(); ++i)
      i.value()->setValue(data.value(i.key()).toInt());
  });
  connect(&store, &QPushButton::clicked, &dialog, [&] {
    auto label = saved.currentText().trimmed();
    if (label.isEmpty())
      return;
    profilesMap[label] = read();
    if (saved.findText(label) < 0)
      saved.addItem(label);
    saved.setCurrentText(label);
  });
  connect(&remove, &QPushButton::clicked, &dialog, [&] {
    auto i = saved.findText(saved.currentText());
    if (i >= 0) {
      profilesMap.remove(saved.itemText(i));
      saved.removeItem(i);
    }
  });
  layout.addWidget(new QLabel("Pregled uživo • OK pamti izmene i profile. "
                              "Otkaži vraća prethodne vrednosti."));
  QDialogButtonBox box(QDialogButtonBox::Ok | QDialogButtonBox::Cancel |
                       QDialogButtonBox::Reset);
  layout.addWidget(&box);
  box.button(QDialogButtonBox::Reset)->setText("Vrati karticu na nulu");
  box.button(QDialogButtonBox::Cancel)->setText("Otkaži");
  connect(box.button(QDialogButtonBox::Reset), &QPushButton::clicked, &dialog,
          [&] {
            for (auto s : sliders)
              if (tabs.currentWidget()->isAncestorOf(s))
                s->setValue(0);
            if (tabs.currentWidget() == sound)
              presets->setCurrentIndex(1);
          });
  connect(&box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(&box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  dialog.resize(620, 410);
  bool accept = dialog.exec();
  preview.stop();
  if (accept) {
    prefs.setValue("tuning", read());
    prefs.setValue("tuningProfiles", profilesMap);
  }
  applyTuning(accept ? read() : initial);
}
void Player::crop(double aspect) {
  if (aspect < 0) {
    command({"set", "video-crop", ""});
    return;
  }
  int w = number("video-params/w"), h = number("video-params/h");
  if (w < 2 || h < 2)
    return;
  if (aspect == 0)
    aspect = double(video->width()) / qMax(1, video->height());
  auto pixelRatio = number("video-params/par", 1);
  if (pixelRatio > 0)
    aspect /= pixelRatio;
  int cw = qBound(2, qRound(qMin(double(w), h * aspect)), w) & ~1;
  int ch = qBound(2, qRound(qMin(double(h), w / aspect)), h) & ~1;
  auto spec = QString("%1x%2+%3+%4")
                  .arg(cw)
                  .arg(ch)
                  .arg((w - cw) / 2)
                  .arg((h - ch) / 2);
  command({"set", "video-crop", spec.toUtf8()});
}

void Player::notifyAction(const QList<QByteArray> &args) {
  const auto op = args.first(), key = args.value(1);
  static const QMap<QByteArray, QString> labels = {
      {"volume", "Zvuk  ${volume} %"},
      {"mute", "${?mute:Zvuk isključen}${!mute:Zvuk uključen}"},
      {"pause", "${?pause:Pauza}${!pause:Reprodukcija}"},
      {"speed", "Brzina  ${speed}×"},
      {"audio-delay", "Kašnjenje zvuka  ${audio-delay}"},
      {"sub-delay", "Kašnjenje titla  ${sub-delay}"},
      {"video-zoom", "Zum  ${video-zoom}"},
      {"video-crop", "Kadar  ${video-crop}"},
      {"sub-visibility",
       "${?sub-visibility:Titl uključen}${!sub-visibility:Titl isključen}"},
      {"sid", "Titl  ${sid}"},
      {"aid", "Zvučni zapis  ${aid}"},
      {"sub-scale", "Veličina titla  ${sub-scale}"},
      {"sub-pos", "Položaj titla  ${sub-pos}"},
      {"brightness", "Svetlina  ${brightness}"},
      {"contrast", "Kontrast  ${contrast}"},
      {"saturation", "Zasićenost  ${saturation}"},
      {"hue", "Nijansa  ${hue}"},
      {"gamma", "Gama  ${gamma}"},
      {"volume-gain", "Pojačanje  ${volume-gain}"}};
  if (op == "seek")
    osdMessage.clear();
  else if (op == "ab-loop")
    osdMessage = "A  ${ab-loop-a}    B  ${ab-loop-b}";
  else if ((op == "add" || op == "set" || op == "cycle") &&
           labels.contains(key))
    osdMessage = labels[key];
  else
    return;
  osdTimer.start(65);
}
