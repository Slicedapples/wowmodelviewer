// From the repository root with Qt 5 development headers installed:
// c++ -std=c++17 -D__int32=int -fPIC -ISource/core -ISource/wowmodelviewer scripts/tests/forever-client/discovery.cpp Source/core/ClientProfile.cpp $(pkg-config --cflags --libs Qt5Core) -o test-discovery
#include <QTemporaryDir>
#include <cstdio>
#include <string>

// Only candidateRoots() needs the viewer's wxWidgets paths. Exercise the real
// discover() on a temporary .build.info without starting wx or touching Battle.net.
#define UTIL_H
static std::wstring gamePath, cfgPath;
#include "ClientInstallations.cpp"
#undef UTIL_H

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #test); return 1; } } while (false)

int main()
{
  using core::ClientEra;
  using core::ClientProfile;
  using core::ProductFamily;

  QTemporaryDir root;
  CHECK(root.isValid());
  CHECK(QDir(root.path()).mkdir("_forever_"));
  QFile manifest(root.filePath(".build.info"));
  CHECK(manifest.open(QIODevice::WriteOnly));
  const QByteArray rows =
    "Branch!STRING:0|Active!DEC:1|Product!STRING:0|Version!STRING:0|Tags!STRING:0\n"
    "us|1|other|1.60.1.71619|enUS text?\n"
    "us|0|wowf|1.60.1.70000|enUS text?\n"
    "us|1|wowf|1.60.1.71619|enUS text?\n"
    "eu|1|wowf|1.60.1.71619|deDE text?\n"
    "us|1|wow_classic_beta|1.60.2.71567|enUS text?\n"
    "us|1|wow_classic_era|1.15.9.70003|enUS text?\n"
    "us|1|wow|12.0.7.68235|enUS text?\n";
  CHECK(manifest.write(rows) == rows.size());
  manifest.close();

  QString error;
  const auto clients = ClientInstallations::discover(root.filePath("_forever_"), &error);
  CHECK(error.isEmpty() && clients.size() == 5);
  CHECK(clients[0].profile.isRetailFamily());
  CHECK(clients[1].profile.family == ProductFamily::ClassicBeta);
  CHECK(clients[2].profile.era == ClientEra::Vanilla);
  CHECK(clients[4].profile.family == ProductFamily::Unknown);

  const auto & live = clients[3];
  const auto & profile = live.profile;
  CHECK(live.config().product == "wowf" && live.config().locale == "enUS");
  CHECK(profile.isValid() && profile.build == 71619);
  CHECK(profile.family == ProductFamily::ClassicForever);
  CHECK(profile.friendlyName() == "WoW Forever");
  CHECK(profile.isClassicFamily() && !profile.isRetailFamily());
  CHECK(profile.era == ClientEra::Unknown && profile.versionLabel() == "Version 1.60.1");
  CHECK(profile.storage == core::StorageType::CASC && profile.hasFileDataId);
  CHECK(profile.lookupMode == core::FileLookupMode::FileDataID);
  CHECK(ClientProfile::familyFromProduct("WoWF") == ProductFamily::ClassicForever);
  CHECK(ClientProfile::familyFromProduct("wowf_test") == ProductFamily::Unknown);
  std::puts("WoW Forever discovery passed");
  return 0;
}
