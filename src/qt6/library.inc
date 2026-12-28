// SPDX-License-Identifier: GPL-2.0-or-later
namespace library {
struct Video {
  QString path, name, group;
  QDateTime modified;
};
using Collection = QList<Video>;
static void scan(QPromise<Collection> &promise, QStringList roots) {
  Collection files;
  QSet<QString> seen;
  QMimeDatabase db;
  using Flag = QDirListing::IteratorFlag;
  for (const auto &root : roots) {
    if (root.isEmpty())
      continue;
    for (const auto &entry :
         QDirListing(root, Flag::Recursive | Flag::FilesOnly)) {
      if (promise.isCanceled())
        return;
      QFileInfo info(entry.filePath());
      auto path = info.absoluteFilePath();
      if (seen.contains(path) || !info.isReadable() ||
          !db.mimeTypeForFile(info, QMimeDatabase::MatchExtension)
               .name()
               .startsWith("video/"))
        continue;
      seen.insert(path);
      QString group;
      auto tag = sessions::series(info);
      if (tag.contains('#')) {
        auto name = tag.section('#', 0, -2);
        if (name.isEmpty())
          name = info.dir().dirName();
        else
          name[0] = name.at(0).toUpper();
        auto season = tag.section('#', -1);
        group = name + (season == "0" ? " • Epizode" : " • Sezona " + season);
      }
      files.append({path, info.completeBaseName(), group, info.lastModified()});
    }
  }
  promise.addResult(std::move(files));
}
static QPixmap cover(const QString &path) {
  QFileInfo file(path);
  auto dir = file.dir();
  for (auto base :
       QStringList{file.completeBaseName(), file.completeBaseName() + "-poster",
                   "poster", "folder", "cover"})
    for (QString ext : {".jpg", ".png", ".jpeg", ".webp"}) {
      auto candidate = dir.filePath(base + ext);
      if (!QFileInfo(candidate).isFile())
        continue;
      QImageReader reader(candidate);
      reader.setAutoTransform(true);
      auto size = reader.size();
      if (!size.isValid() || qint64(size.width()) * size.height() > 40000000)
        continue;
      reader.setScaledSize(size.scaled(192, 288, Qt::KeepAspectRatio));
      auto image = reader.read();
      if (!image.isNull())
        return QPixmap::fromImage(image);
    }
  return {};
}
} // namespace library
void Player::library() {
  QDialog dialog(this);
  dialog.setWindowTitle("Biblioteka");
  dialog.resize(940, 580);
  QVBoxLayout layout(&dialog);
  QHBoxLayout folders, filters, body, footer;
  QComboBox roots, filter, order;
  roots.addItems(prefs.value("libraryFolders").toStringList());
  roots.setPlaceholderText("Dodaj fasciklu sa filmovima ili serijama");
  QPushButton add("Dodaj fasciklu…"), remove("Ukloni sa spiska"),
      refreshList("Osveži");
  folders.addWidget(&roots, 1);
  folders.addWidget(&add);
  folders.addWidget(&remove);
  folders.addWidget(&refreshList);
  layout.addLayout(&folders);
  QLineEdit search;
  search.setPlaceholderText("Pretraži naslov ili sezonu");
  filter.setObjectName("libraryFilter");
  order.setObjectName("libraryOrder");
  filter.addItems(
      {"Sve", "Nastavi gledanje", "Odgledano", "Neodgledano", "Omiljeni"});
  order.addItems({"Naslov A–Ž", "Naslov Ž–A", "Poslednja izmena"});
  filters.addWidget(&search, 1);
  filters.addWidget(&filter);
  filters.addWidget(&order);
  layout.addLayout(&filters);
  QTreeWidget rows;
  rows.setHeaderLabels({"Naslov", "Gledanje", "Izmenjeno"});
  rows.header()->setStretchLastSection(false);
  rows.header()->setSectionResizeMode(0, QHeaderView::Stretch);
  rows.setColumnWidth(1, 120);
  rows.setColumnWidth(2, 116);
  rows.setAlternatingRowColors(true);
  rows.setUniformRowHeights(true);
  rows.setSelectionMode(QAbstractItemView::SingleSelection);
  body.addWidget(&rows, 1);
  QVBoxLayout preview;
  QLabel poster, detail, status;
  poster.setObjectName("libraryPoster");
  poster.setFixedSize(200, 296);
  poster.setAlignment(Qt::AlignCenter);
  detail.setFixedWidth(200);
  detail.setWordWrap(true);
  detail.setTextFormat(Qt::PlainText);
  preview.addWidget(&poster);
  preview.addWidget(&detail);
  preview.addStretch();
  body.addLayout(&preview);
  layout.addLayout(&body, 1);
  QPushButton mark("Označi kao odgledano"), start("Pusti");
  mark.setObjectName("libraryMark");
  start.setObjectName("libraryPlay");
  for (auto button : {&add, &remove, &refreshList, &mark, &start})
    button->setAutoDefault(false);
  footer.addWidget(&status, 1);
  QPushButton favorite("☆");
  favorite.setAutoDefault(false);
  favorite.setObjectName("libraryFavorite");
  footer.addWidget(&favorite);
  footer.addWidget(&mark);
  footer.addWidget(&start);
  layout.addLayout(&footer);
  library::Collection files;
  QFutureWatcher<library::Collection> watcher;
  auto selected = [&] {
    auto row = rows.currentItem();
    return row ? row->data(0, Qt::UserRole).toString() : QString();
  };
  auto updatePreview = [&] {
    auto path = selected();
    start.setEnabled(!path.isEmpty());
    favorite.setEnabled(!path.isEmpty());
    auto saved = prefs.value("favoriteFiles").toStringList().contains(path);
    favorite.setText(saved ? "★" : "☆");
    favorite.setToolTip(saved ? "Ukloni iz omiljenih" : "Dodaj u omiljene");
    mark.setEnabled(!path.isEmpty());
    mark.setText(prefs.value(watchedKey(path)).toBool()
                     ? "Označi kao neodgledano"
                     : "Označi kao odgledano");
    detail.setText(QFileInfo(path).fileName());
    poster.clear();
    if (path.isEmpty())
      return;
    auto image = library::cover(path);
    if (image.isNull())
      poster.setText("Bez naslovnice");
    else
      poster.setPixmap(image);
  };
  auto display = [&] {
    auto previous = selected();
    rows.clear();
    QMap<QString, QTreeWidgetItem *> groups;
    QTreeWidgetItem *first = nullptr, *restore = nullptr;
    int count = 0;
    auto query = search.text().trimmed();
    auto favorites = prefs.value("favoriteFiles").toStringList();
    for (const auto &file : std::as_const(files)) {
      if (!(file.name + " " + file.group).contains(query, Qt::CaseInsensitive))
        continue;
      auto watched = prefs.value(watchedKey(file.path)).toBool();
      auto pos = prefs.value(positionKey(file.path)).toInt();
      int mode = filter.currentIndex();
      if ((mode == 1 && pos <= 0) || (mode == 2 && !watched) ||
          (mode == 3 && watched) ||
          (mode == 4 && !favorites.contains(file.path)))
        continue;
      auto parent = rows.invisibleRootItem();
      if (!file.group.isEmpty()) {
        auto &group = groups[file.group];
        if (!group) {
          group = new QTreeWidgetItem(parent, QStringList{file.group});
          group->setExpanded(true);
        }
        parent = group;
      }
      auto row = new QTreeWidgetItem(
          parent, QStringList{file.name,
                              (watched ? QString("✓ ") : QString()) +
                                  (pos > 0   ? stamp(pos)
                                   : watched ? "Odgledano"
                                             : "—"),
                              file.modified.toString("dd.MM.yyyy")});
      row->setData(0, Qt::UserRole, file.path);
      row->setToolTip(0, file.path.toHtmlEscaped());
      if (!first)
        first = row;
      if (previous == file.path)
        restore = row;
      ++count;
    }
    rows.setCurrentItem(restore ? restore : first);
    if (!first)
      updatePreview();
    status.setText(QString("Prikazano %1 od %2").arg(count).arg(files.size()));
  };
  auto sort = [&] {
    QCollator collator(QLocale(QLocale::English));
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(files.begin(), files.end(), [&](const auto &a, const auto &b) {
      if (order.currentIndex() == 2 && a.modified != b.modified)
        return a.modified > b.modified;
      auto cmp = collator.compare(a.name, b.name);
      return order.currentIndex() == 1 ? cmp > 0 : cmp < 0;
    });
    display();
  };
  auto scan = [&] {
    QStringList paths;
    for (int i = 0; i < roots.count(); ++i)
      paths << roots.itemText(i);
    prefs.setValue("libraryFolders", paths);
    for (QWidget *widget :
         QList<QWidget *>{&add, &remove, &refreshList, &search, &order, &filter,
                          &rows, &mark, &favorite, &start})
      widget->setEnabled(false);
    status.setText("Skeniram fascikle…");
    watcher.setFuture(QtConcurrent::run(library::scan, paths));
  };
  connect(&watcher, &QFutureWatcherBase::finished, &dialog, [&] {
    files = watcher.result();
    for (QWidget *widget :
         QList<QWidget *>{&add, &refreshList, &search, &order, &filter, &rows})
      widget->setEnabled(true);
    remove.setEnabled(roots.count() > 0);
    sort();
  });
  connect(&add, &QPushButton::clicked, &dialog, [&] {
    auto path =
        QFileDialog::getExistingDirectory(&dialog, "Fascikla za biblioteku");
    if (path.isEmpty())
      return;
    path = QFileInfo(path).canonicalFilePath();
    if (path.isEmpty())
      return;
    if (roots.findText(path) < 0)
      roots.addItem(path);
    roots.setCurrentText(path);
    scan();
  });
  connect(&remove, &QPushButton::clicked, &dialog, [&] {
    roots.removeItem(roots.currentIndex());
    scan();
  });
  connect(&refreshList, &QPushButton::clicked, &dialog, scan);
  connect(&order, &QComboBox::currentIndexChanged, &dialog, sort);
  connect(&filter, &QComboBox::currentIndexChanged, &dialog, display);
  connect(&search, &QLineEdit::textChanged, &dialog, display);
  connect(&rows, &QTreeWidget::currentItemChanged, &dialog, updatePreview);
  connect(&favorite, &QPushButton::clicked, &dialog, [&] {
    toggleFavorite(selected());
    display();
  });
  connect(&mark, &QPushButton::clicked, &dialog, [&] {
    auto path = selected();
    if (path.isEmpty())
      return;
    auto k = watchedKey(path);
    if (prefs.value(k).toBool())
      prefs.remove(k);
    else {
      prefs.setValue(k, true);
      prefs.remove(positionKey(path));
    }
    display();
  });
  auto open = [&] {
    auto path = selected();
    if (path.isEmpty())
      return;
    if (!QFileInfo(path).isFile()) {
      status.setText("Fajl nije dostupan. Osveži biblioteku.");
      return;
    }
    dialog.accept();
  };
  connect(&start, &QPushButton::clicked, &dialog, open);
  connect(&rows, &QTreeWidget::itemActivated, &dialog, open);
  scan();
  search.setFocus();
  if (dialog.exec())
    load({selected()});
  watcher.cancel();
  rows.disconnect(&dialog);
}
