// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QtCore>
#include <mpv/client.h>

namespace streams {
struct Channel {
  QString name, group, url;
  QVariantMap data() const {
    return {{"name", name}, {"group", group}, {"url", url}};
  }
  static Channel from(const QVariant &entry) {
    auto row = entry.toMap();
    return {row["name"].toString(), row["group"].toString(),
            row["url"].toString()};
  }
};
inline bool valid(const QUrl &url) {
  return url.isValid() && !url.host().isEmpty() &&
         QStringList{"https", "http", "rtsp", "rtmp", "rtmps"}.contains(
             url.scheme());
}
inline bool youtube(QString host) {
  for (QString domain : {"youtube.com", "youtu.be", "youtube-nocookie.com"})
    if (host == domain || host.endsWith("." + domain))
      return true;
  return false;
}
inline QByteArray format(QString choice) {
  if (choice == "audio")
    return "bestaudio/best";
  if (!QStringList{"360", "480", "720", "1080", "1440", "2160"}.contains(
          choice))
    return {};
  auto limit = "[height<=" + choice.toLatin1() + "]";
  return "bestvideo" + limit + "+bestaudio/best" + limit + "/best";
}
inline void configure(mpv_handle *h) {
  mpv_set_option_string(h, "ytdl", "yes");
  mpv_set_option_string(h, "network-timeout", "20");
  mpv_set_option_string(
      h, "ytdl-format",
      format(QSettings().value("webQuality").toString()).constData());
}
struct Catalogue {
  QList<Channel> channels;
  bool hls = false;
};
inline Catalogue parse(const QByteArray &bytes, const QUrl &base) {
  Catalogue out;
  QString name, group;
  QSet<QString> seen;
  static const QRegularExpression tag(
      R"tag((group-title|tvg-name|radio)\s*=\s*"([^"]*)")tag",
      QRegularExpression::CaseInsensitiveOption);
  auto text = QString::fromUtf8(bytes);
  if (text.startsWith(QChar(0xfeff)))
    text.remove(0, 1);
  for (auto part : QStringView(text).split('\n')) {
    auto line = part.trimmed().toString();
    if (line.isEmpty())
      continue;
    if (line.startsWith("#EXT-X-"))
      return {{}, true};
    if (line.startsWith("#EXTINF:", Qt::CaseInsensitive)) {
      group.clear();
      name.clear();
      bool quoted = false;
      for (int i = 0; i < line.size(); i++) {
        if (line[i] == '"')
          quoted = !quoted;
        if (line[i] == ',' && !quoted) {
          name = line.mid(i + 1).trimmed();
          break;
        }
      }
      auto tags = tag.globalMatch(line);
      while (tags.hasNext()) {
        auto m = tags.next();
        auto key = m.captured(1).toLower(), val = m.captured(2).trimmed();
        if (key == "group-title")
          group = val;
        if (key == "tvg-name" && name.isEmpty())
          name = val;
        if (key == "radio" && val == "true" && group.isEmpty())
          group = "Radio";
      }
      continue;
    }
    if (line.startsWith("#EXTGRP:", Qt::CaseInsensitive)) {
      group = line.mid(8).trimmed();
      continue;
    }
    if (line.startsWith('#'))
      continue;
    auto url = base.resolved(QUrl(line));
    auto address = url.toString(QUrl::FullyEncoded);
    if (valid(url) && !seen.contains(address)) {
      seen.insert(address);
      out.channels.append({name.isEmpty() ? url.host() : name, group, address});
    }
    name.clear();
    group.clear();
    if (out.channels.size() >= 30000)
      break;
  }
  return out;
}
} // namespace streams
