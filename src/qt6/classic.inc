// SPDX-License-Identifier: GPL-2.0-or-later
void Player::resizeVideo(int factor) {
  QSizeF source(number("dwidth"), number("dheight"));
  if (source.isEmpty())
    return;
  if (mini)
    setMini(false);
  if (isFullScreen() || isMaximized())
    showNormal();
  layout()->activate();
  auto area = screen()->availableGeometry();
  auto frame = frameGeometry().size() - size();
  auto chrome = size() - video->size();
  auto limit = area.size() - chrome - frame;
  if (limit.isEmpty())
    return;
  // Original Bomi's Proper Size targets 15% of the screen area.
  auto scale = factor ? double(factor)
                      : qSqrt(0.15 * area.width() * area.height() /
                              (source.width() * source.height()));
  auto target = (source * scale).toSize();
  if (target.width() > limit.width() || target.height() > limit.height())
    target.scale(limit, Qt::KeepAspectRatio);
  resize(target + chrome);
  auto bounds = area.adjusted(0, 0, 1 - frameGeometry().width(),
                              1 - frameGeometry().height());
  move(qBound(area.left(), x(), qMax(area.left(), bounds.right())),
       qBound(area.top(), y(), qMax(area.top(), bounds.bottom())));
}

void Player::reloadPanel() {
  hoverTimeline(-1, {});
  if (quick) {
    panels->setCurrentIndex(0);
    panels->removeWidget(quick);
    delete quick;
    quick = nullptr;
  }
  applyTheme();
  switchPanel(prefs.value("panel", "Standard").toString());
  layoutPanel();
  refresh();
}

void Player::toggleFavorite(QString path) {
  auto files = prefs.value("favoriteFiles").toStringList();
  bool removed = files.removeAll(path) > 0;
  if (!removed) {
    if (!QFileInfo(path).isFile()) {
      title->setText(
          "Izaberi lokalni fajl. Stanice se čuvaju u meniju Internet.");
      return;
    }
    files.prepend(path);
  }
  prefs.setValue("favoriteFiles", files);
  if (!idle)
    command({"show-text",
             removed ? "Uklonjeno iz omiljenih" : "Dodato u omiljene"});
}

void Player::favoriteMenu(QMenu *menu) {
  menu->clear();
  auto files = prefs.value("favoriteFiles").toStringList();
  if (files.isEmpty()) {
    menu->addAction("Nema omiljenih fajlova")->setEnabled(false);
    return;
  }
  auto remove = menu->addMenu("Ukloni iz omiljenih");
  menu->addSeparator();
  for (auto path : files) {
    auto label = QFileInfo(path).fileName().replace("&", "&&");
    auto a = menu->addAction(label, this, [this, path] { load({path}); });
    a->setEnabled(QFileInfo(path).isFile());
    a->setStatusTip(path);
    remove->addAction(QString(path).replace("&", "&&"), this,
                      [this, path] { toggleFavorite(path); });
  }
}

void Player::shortcutHelp() {
  QDialog dialog(this);
  dialog.setWindowTitle("Prečice");
  dialog.resize(630, 470);
  QVBoxLayout layout(&dialog);
  QLineEdit search;
  search.setPlaceholderText("Pretraži komandu ili prečicu");
  layout.addWidget(&search);
  QTreeWidget rows;
  rows.setHeaderLabels({"Komanda", "Prečica"});
  rows.setRootIsDecorated(false);
  rows.header()->setStretchLastSection(false);
  rows.header()->setSectionResizeMode(0, QHeaderView::Stretch);
  rows.header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  layout.addWidget(&rows);
  for (auto a : actions()) {
    if (a->shortcuts().isEmpty())
      continue;
    auto group = qobject_cast<QMenu *>(a->parent());
    QStringList keys;
    for (auto seq : a->shortcuts())
      keys << seq.toString(QKeySequence::NativeText);
    new QTreeWidgetItem(
        &rows,
        {(group ? group->title() + " • " : "") + a->text(), keys.join(", ")});
  }
  connect(&search, &QLineEdit::textChanged, &dialog, [&](QString term) {
    for (int i = 0; i < rows.topLevelItemCount(); ++i) {
      auto row = rows.topLevelItem(i);
      row->setHidden(!(row->text(0) + " " + row->text(1))
                          .contains(term.trimmed(), Qt::CaseInsensitive));
    }
  });
  dialog.exec();
}
