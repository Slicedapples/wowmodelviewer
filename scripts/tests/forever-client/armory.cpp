// SPDX-License-Identifier: GPL-3.0-or-later
// Build instructions in Tools/Forever/README.md. No network or game data required.
#include <cstdio>
#include <QFile>
#include <QXmlStreamReader>
#include "ForeverArmory.h"
#include "CharInfos.h"
#include "wow_enums.h"

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #test); return 1; } } while (false)

// Optional integration test against three WMV files produced from one real profile.
static bool matches(const QString & path, const CharInfos & character)
{
  QFile input(path);
  if (!input.open(QIODevice::ReadOnly))
    return false;
  QXmlStreamReader xml(&input);
  int index = 0;
  while (!xml.atEnd())
  {
    xml.readNext();
    if (!xml.isStartElement() || xml.name() != "item")
      continue;
    if (index >= NUM_CHAR_SLOTS)
      return false;
    const int values[] = {index, character.equipment[index], 0, 0};
    const char * fields[] = {"slot", "id", "displayId", "level"};
    for (int i = 0; i < 4; ++i)
    {
      if (!xml.readNextStartElement() || xml.name() != fields[i] ||
          xml.attributes().value("value").toString() != QString::number(values[i]))
        return false;
      xml.skipCurrentElement();
    }
    ++index;
  }
  return !xml.hasError() && index == NUM_CHAR_SLOTS;
}

int main(int argc, char ** argv)
{
  using namespace ForeverArmory;
  const QString link("https://worldofwarcraft.blizzard.com/en-us/forever/us/armory/character/test-hero");
  const auto source = endpoint(link);
  CHECK(source.toString() == link + "/model.json");
  CHECK(endpoint(link + "/") == source);
  CHECK(endpoint(link + "/model.json") == source);
  CHECK(endpoint(link + "-%C3%A9").path().endsWith(QString::fromUtf8("-\xc3\xa9/model.json")));
  for (const auto & suffix : {"/pvp", "/%2E%2E", "%2Fx", "?key=abc", "#frag", "/other/model.json"})
    CHECK(endpoint(link + suffix).isEmpty());
  for (const auto & host : {"worldofwarcraft.blizzard.com.example.org", "a@worldofwarcraft.blizzard.com",
                            "worldofwarcraft.blizzard.com:444", "localhost"})
    CHECK(endpoint(QString(link).replace("worldofwarcraft.blizzard.com", host)).isEmpty());
  CHECK(endpoint(QString(link).replace("https:", "http:")).isEmpty());
  CHECK(endpoint(QString(link).replace("forever", "worldsoul")).isEmpty());

  const QByteArray json = R"({
    "character":{"region":"us","slug":"test-hero","race":{"id":95},"gender":{"enum":"MALE"},
    "gear":{"head":{"slot":{"type":"HEAD"},"id":111,"transmog":{"item":{"id":222},"item_modified_appearance_id":333}},
            "back":{"slot":{"type":"BACK"},"id":312,"transmog":{"item":{"id":134111}}},
            "neck":{"slot":{"type":"NECK"},"id":999},"shirt":null,
            "weapon":{"slot":{"type":"MAIN_HAND"},"id":404},
            "offhand":{"slot":{"type":"OFF_HAND"},"id":505},
            "ranged":{"slot":{"type":"RANGED"},"id":606}}}})";
  CharInfos info;
  QString reason;
  CHECK(decode(json, source, {}, info, reason));
  CHECK(reason.isEmpty() && info.valid && info.raceId == 95 && info.gender == "Male");
  CHECK(info.equipment.size() == NUM_CHAR_SLOTS && info.itemModifierIds.size() == NUM_CHAR_SLOTS);
  CHECK(info.hasTransmogGear && info.equipment[CS_HEAD] == 222 && info.equipment[CS_CAPE] == 0);
  CHECK(info.equipment[CS_HAND_RIGHT] == 404 && info.equipment[CS_HAND_LEFT] == 505);
  CHECK(info.equipment[CS_QUIVER] == 0 && info.equipment[CS_SHIRT] == 0);
  CHECK(decode(json, {}, {true, false}, info, reason));
  CHECK(!info.hasTransmogGear && info.equipment[CS_HEAD] == 111 && info.equipment[CS_CAPE] == 312);
  CHECK(decode(json, source, {false, true}, info, reason));
  CHECK(info.equipment[CS_HAND_RIGHT] == 606 && info.equipment[CS_HAND_LEFT] == 0);
  const auto good = info.equipment;
  for (const auto & bad : {QByteArray("{}"), QByteArray("<html>"), QByteArray(MaxBytes + 1, 'x'),
                           QByteArray(json).replace("test-hero", "other"), QByteArray(json).replace("us", "eu"),
                           QByteArray(json).replace("MALE", "unknown"), QByteArray(json).replace("95", "-1"),
                           QByteArray(json).replace("111,", "0,"), QByteArray(json).replace("222", "false"),
                           QByteArray(json).replace("BACK", "HEAD")})
  {
    CHECK(!decode(bad, source, {}, info, reason));
    CHECK(!reason.isEmpty() && info.equipment == good);
  }
  CHECK(!decode(QByteArray(json).replace("RANGED", "TRINKET_1"), {}, {false, true}, info, reason));
  CHECK(decode(QByteArray(json).replace("MALE", "FEMALE"), {}, {}, info, reason));
  CHECK(info.gender == "Female");
  std::puts("Forever Armory URL, profile validation and appearance tests passed");

  CHECK(argc == 1 || argc == 6);
  if (argc == 6)
  {
    const QUrl expected = endpoint(QString::fromUtf8(argv[1]));
    CHECK(!expected.isEmpty());
    QFile file(QString::fromUtf8(argv[2]));
    CHECK(file.open(QIODevice::ReadOnly));
    const QByteArray raw = file.read(MaxBytes + 1);
    const Options modes[] = {{}, {true, false}, {false, true}};
    for (int i = 0; i < 3; ++i)
    {
      CHECK(decode(raw, expected, modes[i], info, reason));
      CHECK(matches(QString::fromUtf8(argv[i + 3]), info));
      std::printf("%s matched %d slots, race %u, %s\n", argv[i + 3], int(NUM_CHAR_SLOTS),
                  info.raceId, info.gender.c_str());
    }
  }
}
