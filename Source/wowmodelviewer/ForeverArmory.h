// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

class CharInfos;

namespace ForeverArmory
{
  struct Options
  {
    bool equipped = false; // ignore transmog
    bool ranged = false;   // show ranged weapon instead of the melee pair
  };

  constexpr int MaxBytes = 4 * 1024 * 1024;

  // A Forever profile has a single character slug and no realm. Never forward a
  // pasted URL or its query to the Retail proxy or use it as a network target.
  QUrl endpoint(const QString & link);

  // An empty source denotes a saved profile. Only replace out after full validation.
  bool decode(const QByteArray & json, const QUrl & source, Options options, CharInfos & out, QString & error);
  bool fetch(const QString & link, Options options, CharInfos & out, QString & error);
}
