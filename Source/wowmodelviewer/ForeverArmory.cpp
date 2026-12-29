// SPDX-License-Identifier: GPL-3.0-or-later
#include "ForeverArmory.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <utility>

#include "CharInfos.h"
#include "wow_enums.h"

namespace
{
  CharSlots modelSlot(const QString & type)
  {
    static const struct { const char * type; CharSlots slot; } mapping[] = {
      {"HEAD", CS_HEAD}, {"SHOULDER", CS_SHOULDER}, {"FEET", CS_BOOTS}, {"WAIST", CS_BELT},
      {"SHIRT", CS_SHIRT}, {"LEGS", CS_PANTS}, {"CHEST", CS_CHEST}, {"WRIST", CS_BRACERS},
      {"HANDS", CS_GLOVES}, {"MAIN_HAND", CS_HAND_RIGHT}, {"OFF_HAND", CS_HAND_LEFT},
      {"BACK", CS_CAPE}, {"TABARD", CS_TABARD}
    };
    for (const auto & entry : mapping)
      if (type == entry.type)
        return entry.slot;
    return NUM_CHAR_SLOTS;
  }

  bool hiddenAppearance(int id)
  {
    // Hidden helm, cloak, shoulders, shirt, tabard, belt, gloves, chest, boots, wrists, legs.
    static const QSet<int> hidden{134110, 134111, 134112, 142503, 142504, 143539,
                                  158329, 168659, 168664, 168665, 216696};
    return hidden.contains(id);
  }
}

QUrl ForeverArmory::endpoint(const QString & link)
{
  const QUrl url(link.trimmed(), QUrl::StrictMode);
  if (!url.isValid() || url.hasQuery() || url.hasFragment() ||
      url.scheme() != "https" || url.authority() != "worldofwarcraft.blizzard.com")
    return {};

  static const QRegularExpression path(
    "^/([a-z]{2}-[a-z]{2})/forever/(us|eu|kr|tw)/armory/character/([^/]+)(?:/model\\.json)?/?$");
  static const QRegularExpression validSlug("\\A[\\p{L}\\p{N}][\\p{L}\\p{N}\\p{M}'-]{0,127}\\z");
  const auto match = path.match(url.path(QUrl::FullyEncoded));
  if (!match.hasMatch())
    return {};
  const QString slug = QUrl::fromPercentEncoding(match.captured(3).toUtf8()).toLower();
  if (!validSlug.match(slug).hasMatch())
    return {};

  QUrl result("https://worldofwarcraft.blizzard.com");
  result.setPath(QString("/%1/forever/%2/armory/character/%3/model.json")
                 .arg(match.captured(1), match.captured(2), slug));
  return result;
}

bool ForeverArmory::decode(const QByteArray & json, const QUrl & source, Options options,
                           CharInfos & out, QString & error)
{
  error.clear();
  if (json.size() > MaxBytes)
  {
    error = "The Forever profile exceeds 4 MiB.";
    return false;
  }
  const auto character = QJsonDocument::fromJson(json).object().value("character").toObject();
  const auto gear = character.value("gear").toObject();
  const int race = character.value("race").toObject().value("id").toInt();
  const auto gender = character.value("gender").toObject().value("enum").toString();
  if (race <= 0 || (gender != "MALE" && gender != "FEMALE") || gear.isEmpty())
  {
    error = "Expected a Forever model.json with a race, gender and equipment.";
    return false;
  }
  if (!source.isEmpty())
  {
    const auto parts = source.path().split('/');
    if (parts.size() != 8 || parts.at(3) != character.value("region").toString() ||
        parts.at(6).compare(character.value("slug").toString(), Qt::CaseInsensitive) != 0)
    {
      error = "The Armory returned a different region or character.";
      return false;
    }
  }

  CharInfos result;
  result.raceId = race;
  result.gender = gender == "MALE" ? "Male" : "Female";
  result.eyeGlowType = EGT_DEFAULT;
  result.equipment.assign(NUM_CHAR_SLOTS, 0);
  result.itemModifierIds.assign(NUM_CHAR_SLOTS, 0);
  QSet<QString> seen;
  int ranged = 0;
  bool mapped = false;
  for (auto it = gear.constBegin(); it != gear.constEnd(); ++it)
  {
    if (it.value().isNull())
      continue; // Empty inventory slot.
    const auto piece = it.value().toObject();
    const QString type = piece.value("slot").toObject().value("type").toString();
    int id = piece.value("id").toInt();
    if (type.isEmpty() || seen.contains(type) || id <= 0)
    {
      error = "The Forever profile has an invalid item or a duplicate equipment slot.";
      return false;
    }
    seen.insert(type);
    const auto slot = modelSlot(type);
    if (slot == NUM_CHAR_SLOTS && type != "RANGED")
      continue; // Jewelry and trinkets have no model slot.

    const auto transmog = piece.value("transmog");
    if (!options.equipped && !transmog.isUndefined() && !transmog.isNull())
    {
      // item_modified_appearance_id is not an item ID or a display ID.
      const int appearance = transmog.toObject().value("item").toObject().value("id").toInt();
      if (appearance <= 0)
      {
        error = QString("The appearance for %1 is missing. Try importing equipped items.").arg(type);
        return false;
      }
      result.hasTransmogGear = true;
      id = hiddenAppearance(appearance) ? 0 : appearance;
    }

    if (type == "RANGED")
      ranged = id;
    else
    {
      result.equipment[slot] = id;
      mapped = true;
    }
  }
  if (options.ranged)
  {
    if (!ranged)
    {
      error = "This character has no ranged weapon to display.";
      return false;
    }
    // CS_QUIVER is an attachment, not a bow or crossbow.
    result.equipment[CS_HAND_RIGHT] = ranged;
    result.equipment[CS_HAND_LEFT] = 0;
  }
  else if (!mapped)
  {
    error = "This profile has no wearable equipment. For a ranged weapon, select the ranged option.";
    return false;
  }

  result.valid = true;
  out = std::move(result);
  return true;
}
