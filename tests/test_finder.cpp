// The game finder (docs/design/game-finder.md): the variant table, the assets-folder resolution from the folder
// the user picked, the validation of a resolved folder against a variant, and the finder.txt preferences.
#include <doctest/doctest.h>

#include "gfx/text/Font.h"
#include "gfx/text/TextLayout.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "app/Args.h"
#include "app/Finder.h"
#include "platform/PathUtil.h"
#include "platform/UserDir.h"

using namespace choco;
using namespace choco::app;
namespace fs = std::filesystem;

namespace {

// An entry with its dir and assets set (all three members named, so no missing-field warning on any compiler).
FinderGameEntry entryOf(const std::string& dir, const std::string& assets, bool enhancements = true) {
  FinderGameEntry e;
  e.dir = dir;
  e.assets = assets;
  e.enhancements = enhancements;
  return e;
}

// A throwaway tree under the test output folder.
std::string tempRoot(const std::string& name) {
  static const std::string base = std::string(CHOCO_TEST_OUT) + "/finder-unit";
  std::error_code ec;
  fs::create_directories(base, ec);
  const fs::path dir = fs::path(base) / name;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  return platform::pathToUtf8(dir.lexically_normal());  // normalised like the finder's candidates (one separator kind)
}

std::string mkdirs(const std::string& root, const std::initializer_list<const char*>& sub) {
  fs::path p = platform::pathFromUtf8(root);
  for (const char* s : sub) p /= s;
  std::error_code ec;
  fs::create_directories(p, ec);
  return platform::pathToUtf8(p.lexically_normal());
}

bool existsDir(const std::string& path) {
  std::error_code ec;
  return fs::is_directory(platform::pathFromUtf8(path), ec);
}

// Surrounds the real tree's path: the finder mounts what the user points it at, read only.
const char* vanillaAssets() {
  static const std::string p = std::string(CHOCO_VANILLA_ASSETS);
  return existsDir(p) ? p.c_str() : nullptr;
}
const char* reforgedAssets() {
  static const std::string p = std::string(CHOCO_REFORGED_ASSETS);
  return existsDir(p) ? p.c_str() : nullptr;
}

// Points the platform's per-user data root at a scratch folder: HOME where it is the root, APPDATA on Windows.
struct SavedHome {
#if defined(_WIN32)
  static constexpr const char* kVar = "APPDATA";
#else
  static constexpr const char* kVar = "HOME";
#endif
  std::string old;
  static void set(const std::string& v) {
#if defined(_WIN32)
    _putenv_s(kVar, v.c_str());
#else
    setenv(kVar, v.c_str(), 1);
#endif
  }
  explicit SavedHome(const std::string& setter) {
    if (const char* h = std::getenv(kVar)) old = h;
    set(setter);
  }
  ~SavedHome() { set(old); }
};

}  // namespace

TEST_SUITE("finder") {

TEST_CASE("the variant table: ids resolve, unknown ids do not") {
  CHECK(findFinderVariant("choc1"));
  CHECK(findFinderVariant("choc2"));
  const FinderVariant* v3 = findFinderVariant("choc3");
  const FinderVariant* vr = findFinderVariant("choc3-reforged");
  REQUIRE(v3);
  REQUIRE(vr);
  CHECK(v3->moduleId == std::string("choc3"));
  CHECK(vr->moduleId == std::string("choc3"));
  CHECK(v3->reforged == false);
  CHECK(vr->reforged == true);
  CHECK(findFinderVariant("dd2") == nullptr);
  CHECK(findFinderVariant("") == nullptr);
  CHECK(kFinderVariantCount == 5);
  const FinderVariant* gc = findFinderVariant("greatcc");
  REQUIRE(gc);
  CHECK(gc->moduleId == std::string("greatcc"));
  CHECK(gc->reforged == false);
}

TEST_CASE("resolveAssetCandidates: the install layouts, best first") {
  const std::string root = tempRoot("layouts");
  SUBCASE("a Windows/Linux install root: assets/ first") {
    const std::string assets = mkdirs(root, {"assets"});
    const auto c = resolveAssetCandidates(root);
    REQUIRE(c.size() >= 1);
    CHECK(c.front() == assets);
    CHECK(resolveAssetCandidates(assets).back() == assets);  // an assets folder picked directly
  }
  SUBCASE("a Mac .app bundle picked directly") {
    const std::string assets = mkdirs(root, {"Contents", "Resources", "assets"});
    const auto c = resolveAssetCandidates(root);
    REQUIRE(c.size() >= 1);
    CHECK(c.front() == assets);
  }
  SUBCASE("the folder that holds the install, one level down") {
    const std::string deep = mkdirs(root, {"hold", "App.app", "Contents", "Resources", "assets"});
    const std::string win = mkdirs(root, {"hold", "win", "assets"});
    const auto c = resolveAssetCandidates(mkdirs(root, {"hold"}));
    REQUIRE(c.size() == 3);  // both installs and the folder itself (its own "assets" has already come first)
    bool sawDeep = false, sawWin = false, sawSelf = false;
    for (const auto& cand : c) {
      sawDeep = sawDeep || cand == deep;
      sawWin = sawWin || cand == win;
      sawSelf = sawSelf || cand == mkdirs(root, {"hold"});
    }
    CHECK(sawDeep);
    CHECK(sawWin);
    CHECK(sawSelf);
  }
  SUBCASE("a Reforged checkout root") {
    const std::string assets = mkdirs(root, {"Chocolatier-Decadence-Reforged", "assets"});
    bool saw = false;
    for (const auto& cand : resolveAssetCandidates(root)) saw = saw || cand == assets;
    CHECK(saw);
  }
  SUBCASE("empty for a missing folder, deduped otherwise") {
    CHECK(resolveAssetCandidates("/no/such/folder/here").empty());
    CHECK(resolveAssetCandidates("").empty());
    const std::string assets = mkdirs(root, {"dedup", "assets"});
    (void)mkdirs(root, {"dedup", "Contents", "Resources", "assets"});
    const auto c = resolveAssetCandidates(mkdirs(root, {"dedup", "Contents", "Resources", "assets"}));
    CHECK(c.size() >= 1);
    (void)assets;
  }
}

TEST_CASE("validateAssetsForVariant recognises a folder from a probe, loose or inside assets.pfp") {
  const fs::path base = fs::temp_directory_path() / "choco_finder_probe";
  fs::remove_all(base);
  const auto put = [](const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
  };
  const auto* v3 = findFinderVariant("choc3");
  const auto* vr = findFinderVariant("choc3-reforged");
  const auto* v1 = findFinderVariant("choc1");
  // Loose, Reforged: the marker and the main loop sit in subfolders, the settings at the root.
  put(base / "loose" / "Settings.xml", "<settings><game>chocolatier3</game></settings>");
  put(base / "loose" / "UI" / "mainloop.lua", "");
  put(base / "loose" / "community" / "account.lua", "");
  put(base / "loose" / "deep" / "a" / "b" / "c.png", "x");
  CHECK(validateAssetsForVariant(*vr, (base / "loose").string()).empty());
  CHECK(validateAssetsForVariant(*v3, (base / "loose").string()).find("Reforged") != std::string::npos);
  CHECK(validateAssetsForVariant(*v1, (base / "loose").string()).find("not Chocolatier") != std::string::npos);
  // Vanilla: everything inside an archive (PFPK, count, then name length, name, offset, size).
  std::string settings = "<settings><game>chocolatier3</game></settings>";
  const std::string names[2] = {"settings.xml", "ui/mainloop.lua"};
  const std::string bodies[2] = {settings, "x"};
  std::string pfp = "PFPK";
  auto le32 = [&](std::uint32_t v) { for (int i = 0; i < 4; ++i) pfp += static_cast<char>((v >> (8 * i)) & 0xFF); };
  le32(2);
  std::size_t dirSize = 8;
  for (const auto& n : names) dirSize += 1 + n.size() + 8;
  std::uint32_t off = static_cast<std::uint32_t>(dirSize);
  for (int i = 0; i < 2; ++i) {
    pfp += static_cast<char>(names[i].size());
    pfp += names[i];
    le32(off);
    le32(static_cast<std::uint32_t>(bodies[i].size()));
    off += static_cast<std::uint32_t>(bodies[i].size());
  }
  pfp += bodies[0] + bodies[1];
  put(base / "vanilla" / "assets.pfp", pfp);
  CHECK(validateAssetsForVariant(*v3, (base / "vanilla").string()).empty());
  CHECK(validateAssetsForVariant(*vr, (base / "vanilla").string()).find("original") != std::string::npos);
  // A truncated archive is an error, not a crash.
  put(base / "bad" / "assets.pfp", pfp.substr(0, 20));
  CHECK_FALSE(validateAssetsForVariant(*v3, (base / "bad").string()).empty());
  fs::remove_all(base);
}

TEST_CASE("addGameFromFolder registers once, names the game, and saves") {
  const fs::path base = fs::temp_directory_path() / "choco_finder_add";
  fs::remove_all(base);
  fs::create_directories(base / "home");
  const SavedHome restore((base / "home").string());
  const auto put = [](const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
  };
  put(base / "game" / "assets" / "settings.xml", "<settings><game>chocolatier3</game></settings>");
  put(base / "game" / "assets" / "ui" / "mainloop.lua", "");
  GameLibrary library;
  const AddGameResult first = addGameFromFolder(library, (base / "game").string());
  CHECK(first.status == AddGameStatus::Added);
  CHECK(first.id == "choc3");
  CHECK(library.entries.count("choc3") == 1);
  CHECK(library.last.empty());  // adding never picks what launches
  const AddGameResult again = addGameFromFolder(library, (base / "game").string());
  CHECK(again.status == AddGameStatus::AlreadyListed);
  GameLibrary reloaded;
  std::string error;
  CHECK(loadGameLibrary(reloaded, error));
  CHECK(reloaded.entries.count("choc3") == 1);
  fs::create_directories(base / "empty");
  CHECK(addGameFromFolder(library, (base / "empty").string()).status == AddGameStatus::NotFound);
#ifdef CHOCO_GAME_GREATCC
  // The Great Chocolate Chase from a Mac bundle's Contents/Resources/assets: its settings name it, its main loop makes it playable.
  put(base / "Chase.app" / "Contents" / "Resources" / "assets" / "settings.xml", "<settings><game>chocolateshop</game></settings>");
  put(base / "Chase.app" / "Contents" / "Resources" / "assets" / "scripts" / "mainloop.lua", "");
  const AddGameResult chase = addGameFromFolder(library, (base / "Chase.app").string());
  CHECK(chase.status == AddGameStatus::Added);
  CHECK(chase.id == "greatcc");
  CHECK(library.entries.count("greatcc") == 1);
  CHECK(library.entries.count("choc3") == 1);  // the other game stays: it is a library
#endif
  fs::remove_all(base);
}

TEST_CASE("validateAssetsForVariant against the real trees") {
  const char* vanilla = vanillaAssets();
  const char* reforged = reforgedAssets();
  const FinderVariant* const v3 = findFinderVariant("choc3");
  const FinderVariant* const vr = findFinderVariant("choc3-reforged");
  const FinderVariant* const v1 = findFinderVariant("choc1");
  if (!vanilla || !reforged) {
    WARN_MESSAGE(false, "the Chocolatier 3 trees are not in this checkout, skipping");
    return;
  }
  CHECK(validateAssetsForVariant(*v3, vanilla).empty());
  CHECK(validateAssetsForVariant(*vr, reforged).empty());
  // The community marker is the split: vanilla under the Reforged variant and back.
  CHECK(validateAssetsForVariant(*vr, vanilla).find("Reforged") != std::string::npos);
  CHECK(validateAssetsForVariant(*v3, reforged).find("Reforged") != std::string::npos);
  // A different game in the folder is refused with the game it actually holds.
  CHECK(validateAssetsForVariant(*v1, vanilla).find("not Chocolatier") != std::string::npos);
  // Not a folder at all.
  CHECK(!validateAssetsForVariant(*v3, "/no/such/folder").empty());
  CHECK(!validateAssetsForVariant(*v3, "").empty());
}

TEST_CASE("bootFromLibrary: the switcher's click-to-boot and the re-pick fallbacks") {
  const char* vanilla = vanillaAssets();
  if (!vanilla) {
    WARN_MESSAGE(false, "the Chocolatier 3 trees are not in this checkout, skipping");
    return;
  }
  const FinderVariant* const v3 = findFinderVariant("choc3");
  const FinderVariant* const vr = findFinderVariant("choc3-reforged");
  REQUIRE(v3);
  REQUIRE(vr);
  // A valid entry boots: the switcher's one-click play.
  GameLibrary library;
  library.entries[v3->id] = entryOf("/no/such/install-anymore", vanilla);  // dir moved, assets path holds
  library.entries[vr->id] = entryOf("/no/such", "/no/such/assets");
  // The options a person passed on the command line survive the boot: only the game changes (the Play click
  // once replaced the whole struct).
  Options o;
  o.scale = 2;
  o.fullscreen = true;
  o.userDir = "/scratch/profile";
  o.userDirExplicit = true;
  o.logFile = "run.log";
  o.configOverrides = {{"cheatmode", "1"}};
  std::string why;
  CHECK(bootFromLibrary(*v3, library, o, why));
  CHECK(o.assetsDir == vanilla);
  CHECK(o.game == "choc3");
  CHECK(o.variantId == "choc3");
  CHECK(why.empty());
  CHECK(o.scale == 2);
  CHECK(o.fullscreen);
  CHECK(o.userDir == "/scratch/profile");
  CHECK(o.userDirExplicit);
  CHECK(o.logFile == "run.log");
  CHECK(o.configOverrides.size() == 1);
  // No entry: the folder dialog path is needed.
  CHECK_FALSE(bootFromLibrary(*findFinderVariant("choc1"), library, o, why));
  CHECK(why.find("no library entry") != std::string::npos);
  // A stale entry (neither dir nor assets playable): re-pick, not a silent boot.
  CHECK_FALSE(bootFromLibrary(*vr, library, o, why));
  CHECK(why.find("no longer points") != std::string::npos);
}

TEST_CASE("the game library: save, load, every game kept, and a moved install") {
  const std::string home = tempRoot("library-home");
  // The library only stores paths, so without the games a made-up one will do: an empty path is no entry.
  const std::string vanilla = vanillaAssets() ? vanillaAssets() : "/absent/vanilla";
  const std::string reforged = reforgedAssets() ? reforgedAssets() : "/absent/reforged";
  const SavedHome restore(home);
  GameLibrary library;
  std::string error;
  CHECK(loadGameLibrary(library, error));  // nothing written yet: empty, no error
  CHECK(library.last.empty());
  CHECK(library.entries.empty());
  library.last = "choc3";
  library.entries["choc3"] = entryOf(vanilla, vanilla);
  library.entries["choc3-reforged"] = entryOf(reforged, reforged);  // both games stay: it is a library, not a last pick
  CHECK(saveGameLibrary(library, error));
  CHECK(error.empty());
  GameLibrary loaded;
  CHECK(loadGameLibrary(loaded, error));
  CHECK(loaded.last == "choc3");
  CHECK(loaded.entries.count("choc3") == 1);
  CHECK(loaded.entries.count("choc3-reforged") == 1);
  CHECK(loaded.entries.at("choc3").assets == vanilla);
  CHECK(loaded.entries.at("choc3-reforged").dir == reforged);
#if defined(_WIN32) || defined(__APPLE__)
  CHECK(loaded.path.find("OpenConche") != std::string::npos);
#else
  CHECK(loaded.path.find("openconche") != std::string::npos);  // the XDG leaf is lowercased (platform/UserDir.cpp)
#endif
  CHECK(loaded.path.find("games.cfg") != std::string::npos);
  // The saved choice booted from the library still validates; that needs the real tree.
  if (vanillaAssets()) {
    Options o;
    CHECK(savedFinderChoice(o));
    CHECK(o.assetsDir == vanilla);
    CHECK(o.game == "choc3");
  }
  // A stale file: `last` naming an unknown variant is a load error, not a boot.
  {
    std::ofstream out(platform::pathFromUtf8(loaded.path), std::ios::trunc);
    out << "last = dd2\n";
  }
  GameLibrary broken;
  CHECK_FALSE(loadGameLibrary(broken, error));
  Options none;
  CHECK_FALSE(savedFinderChoice(none));
}

TEST_CASE("the game library: parser corners and the finder.txt migration") {
  const std::string home = tempRoot("library-corners");
  const SavedHome restore(home);
  GameLibrary probe;
  std::string error;
  REQUIRE(loadGameLibrary(probe, error));  // nothing yet; learn where the file lives
  const fs::path cfg = platform::pathFromUtf8(probe.path);
  std::error_code ec;
  fs::create_directories(cfg.parent_path(), ec);
  const std::string utf8Dir = "/Spiele/Schokoladen\xC3\xA4r/Chocolatier 2";  // a UTF-8 path round-trips
  SUBCASE("CRLF, comments, no '=', duplicate keys, spaces around '='") {
    {
      std::ofstream out(cfg, std::ios::binary | std::ios::trunc);
      out << "# a comment line, no equals sign\r\n"
          << "last = choc2\r\n"
          << "choc2.dir = /first\r\n"
          << "choc2.dir = " << utf8Dir << "\r\n"  // the later line wins
          << "choc2.assets=" << utf8Dir << "/assets\r\n"
          << "this line has no equals and is skipped\r\n"
          << "unknown.key = ignored\r\n"
          << "\r\n";
    }
    GameLibrary lib;
    CHECK(loadGameLibrary(lib, error));
    CHECK(error.empty());
    CHECK(lib.last == "choc2");
    REQUIRE(lib.entries.count("choc2") == 1);
    CHECK(lib.entries.at("choc2").dir == utf8Dir);
    CHECK(lib.entries.at("choc2").assets == utf8Dir + "/assets");
    CHECK(lib.entries.size() == 1);  // unknown.key made no entry
    // Save and load again: the UTF-8 path and the single entry survive a round trip.
    CHECK(saveGameLibrary(lib, error));
    GameLibrary again;
    CHECK(loadGameLibrary(again, error));
    CHECK(again.entries.at("choc2").dir == utf8Dir);
    CHECK(again.last == "choc2");
  }
  SUBCASE("`last` naming a known variant with no entry is a load error") {
    {
      std::ofstream out(cfg, std::ios::binary | std::ios::trunc);
      out << "last = choc1\nchoc2.dir = /x\nchoc2.assets = /x/assets\n";
    }
    GameLibrary lib;
    CHECK_FALSE(loadGameLibrary(lib, error));
    CHECK(error.find("has no entry") != std::string::npos);
    Options o;
    CHECK_FALSE(savedFinderChoice(o));
    CHECK(o.assetsDir.empty());
  }
  SUBCASE("a half entry (dir without assets) is not bootable, and is not an error") {
    {
      std::ofstream out(cfg, std::ios::binary | std::ios::trunc);
      out << "last = choc2\nchoc2.dir = /x\n";
    }
    GameLibrary lib;
    CHECK(loadGameLibrary(lib, error));
    Options o;
    std::string why;
    CHECK_FALSE(bootFromLibrary(*findFinderVariant("choc2"), lib, o, why));
    CHECK(why == "no library entry");
  }
  SUBCASE("the finder.txt migration: no games.cfg, the old file read, no nameless entry") {
    fs::remove(cfg, ec);
    const std::string oldDir = platform::defaultUserDir("ChocolatierEngine");
    fs::create_directories(platform::pathFromUtf8(oldDir), ec);
    {
      std::ofstream out(platform::pathFromUtf8(oldDir + "/finder.txt"), std::ios::binary | std::ios::trunc);
      out << "dir = /stray-before-variant\n"  // once made an entries[""] slot
          << "assets = /stray/assets\n"
          << "variant = choc1\n"
          << "dir = /games/c1\n"
          << "assets = /games/c1/assets\n";
    }
    GameLibrary lib;
    CHECK(loadGameLibrary(lib, error));
    CHECK(lib.last == "choc1");
    CHECK(lib.entries.size() == 1);
    CHECK(lib.entries.count("") == 0);
    REQUIRE(lib.entries.count("choc1") == 1);
    CHECK(lib.entries.at("choc1").dir == "/games/c1");
    CHECK(lib.entries.at("choc1").assets == "/games/c1/assets");
  }
}

TEST_CASE("the game library: fixbugs is kept by a rewrite, a missing line is on") {
  const std::string home = tempRoot("library-fixbugs");
  const SavedHome restore(home);
  GameLibrary lib;
  std::string error;
  REQUIRE(loadGameLibrary(lib, error));
  CHECK(lib.fixBugs);  // no file: on
  // A hand-edited file with the switch off, a game entry and a comment.
  std::error_code ec;
  fs::create_directories(platform::pathFromUtf8(lib.path).parent_path(), ec);
  {
    std::ofstream out(platform::pathFromUtf8(lib.path), std::ios::binary | std::ios::trunc);
    out << "# comment\nfixbugs = 0\nlast = choc1\nchoc1.dir = /g/c1\nchoc1.assets = /g/c1/assets\n";
  }
  GameLibrary loaded;
  REQUIRE(loadGameLibrary(loaded, error));
  CHECK_FALSE(loaded.fixBugs);
  // What the finder does after a pick or an X click: change the entries and save. The switch survives.
  loaded.entries.erase("choc1");
  loaded.last.clear();
  loaded.entries["choc2"] = entryOf("/g/c2", "/g/c2/assets");
  REQUIRE(saveGameLibrary(loaded, error));
  GameLibrary again;
  REQUIRE(loadGameLibrary(again, error));
  CHECK_FALSE(again.fixBugs);
  CHECK(again.entries.count("choc2") == 1);
  // On is the absence of the line; `fixbugs = 1` reads as on.
  again.fixBugs = true;
  REQUIRE(saveGameLibrary(again, error));
  GameLibrary on;
  REQUIRE(loadGameLibrary(on, error));
  CHECK(on.fixBugs);
}

TEST_CASE("the game library: enhancements round trip, add, re-locate and remove") {
  const std::string home = tempRoot("library-enhancements");
  const SavedHome restore(home);
  GameLibrary lib;
  std::string error;
  REQUIRE(loadGameLibrary(lib, error));
  std::error_code ec;
  fs::create_directories(platform::pathFromUtf8(lib.path).parent_path(), ec);
  {
    std::ofstream out(platform::pathFromUtf8(lib.path), std::ios::binary | std::ios::trunc);
    out << "last = choc1\nchoc1.dir = /g/c1\nchoc1.assets = /g/c1/assets\nchoc1.enhancements = 0\n"
           "choc2.dir = /g/c2\nchoc2.assets = /g/c2/assets\nchoc3.dir = /g/c3\nchoc3.assets = /g/c3/a\n"
           "choc3.enhancements = 1\ngreatcc.enhancements = 0\n";
  }
  GameLibrary loaded;
  REQUIRE(loadGameLibrary(loaded, error));
  CHECK_FALSE(loaded.entries["choc1"].enhancements);
  CHECK(loaded.entries["choc2"].enhancements);  // missing = on
  CHECK(loaded.entries["choc3"].enhancements);  // `1` = on
  CHECK(loaded.entries.count("greatcc") == 0);  // a lone switch line is no game
  // Which variant a booted folder is, and the switch for it; a folder the library does not hold is on.
  CHECK(variantForAssets(loaded, "/g/c1/assets") == findFinderVariant("choc1"));
  CHECK(variantForAssets(loaded, "/elsewhere") == nullptr);
  CHECK_FALSE(enhancementsForAssets(loaded, "/g/c1/assets"));
  CHECK(enhancementsForAssets(loaded, "/g/c2/assets"));
  CHECK(enhancementsForAssets(loaded, "/elsewhere"));
  CHECK(enhancementsForAssets(loaded, ""));
  // By variant id: the booted run carries it, and the entry's own switch is read whatever folder booted.
  Options byId;
  byId.assetsDir = "/moved/install/assets";  // the saved `assets` no longer matches
  byId.variantId = "choc1";
  CHECK_FALSE(enhancementsForRun(loaded, byId));
  byId.variantId = "choc2";
  CHECK(enhancementsForRun(loaded, byId));
  byId.variantId = "greatcc";  // no entry: on
  CHECK(enhancementsForRun(loaded, byId));
  Options plain;  // a plain --assets run: by folder
  plain.assetsDir = "/g/c1/assets";
  CHECK_FALSE(enhancementsForRun(loaded, plain));
  plain.assetsDir = "/elsewhere";
  CHECK(enhancementsForRun(loaded, plain));
  // Two variants that resolve to one folder read their own switches.
  loaded.entries["choc3"] = entryOf("/g/shared", "/g/shared/assets", true);
  loaded.entries["choc3-reforged"] = entryOf("/g/shared", "/g/shared/assets", false);
  Options shared;
  shared.assetsDir = "/g/shared/assets";
  shared.variantId = "choc3";
  CHECK(enhancementsForRun(loaded, shared));
  shared.variantId = "choc3-reforged";
  CHECK_FALSE(enhancementsForRun(loaded, shared));
  // Only off is written.
  REQUIRE(saveGameLibrary(loaded, error));
  {
    std::ifstream in(platform::pathFromUtf8(loaded.path), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    CHECK(text.find("choc1.enhancements = 0") != std::string::npos);
    CHECK(text.find("choc2.enhancements") == std::string::npos);
    CHECK(text.find("choc3.enhancements") == std::string::npos);
  }
  GameLibrary again;
  REQUIRE(loadGameLibrary(again, error));
  CHECK_FALSE(again.entries["choc1"].enhancements);
  CHECK(again.entries["choc2"].enhancements);
  // Re-locating (the finder's save path) and adding another game keep the switch; removing drops it.
  again.entries["choc1"].dir = "/moved";
  again.entries["choc1"].assets = "/moved/assets";
  again.entries["choc2"].enhancements = false;
  REQUIRE(saveGameLibrary(again, error));
  GameLibrary moved;
  REQUIRE(loadGameLibrary(moved, error));
  CHECK_FALSE(moved.entries["choc1"].enhancements);
  CHECK(moved.entries["choc1"].dir == "/moved");
  CHECK_FALSE(moved.entries["choc2"].enhancements);
  moved.entries.erase("choc1");
  moved.last.clear();
  REQUIRE(saveGameLibrary(moved, error));
  GameLibrary gone;
  REQUIRE(loadGameLibrary(gone, error));
  CHECK(gone.entries.count("choc1") == 0);
  gone.entries["choc1"] = {};
  gone.entries["choc1"].dir = "/new";
  gone.entries["choc1"].assets = "/new/assets";
  CHECK(gone.entries["choc1"].enhancements);  // a re-added game starts on
}

TEST_CASE("the finder cards: the Enhancements checkbox clears the other controls at every card count") {
  const auto intersects = [](const choco::gfx::RectI& a, const choco::gfx::RectI& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
  };
  const auto inside = [](const choco::gfx::RectI& in, const choco::gfx::RectI& out) {
    return in.x >= out.x && in.y >= out.y && in.x + in.w <= out.x + out.w && in.y + in.h <= out.y + out.h;
  };
  choco::gfx::text::TextStyle st;
  st.font = choco::gfx::text::builtinFont();
  st.size = choco::app::kFinderEnhancementsSize;
  const auto label = choco::gfx::text::TextLayout::build(choco::app::kFinderEnhancementsLabel, st, 4000, 40);
  for (int slot = 0; slot < 5; ++slot) {
    const choco::app::FinderCardRects r = choco::app::finderCardRects(slot);
    CAPTURE(slot);
    CHECK(inside(r.check, r.card));
    CHECK_FALSE(intersects(r.check, r.button));
    CHECK_FALSE(intersects(r.check, r.cross));
    // The name (16pt, 18 high at card.y+6, from x=84) and directory (12 high at card.y+28) lines.
    CHECK_FALSE(intersects(r.check, {84, r.card.y + 6, 480, 18}));
    CHECK_FALSE(intersects(r.check, {84, r.card.y + 28, 480, 12}));
    // The box and the label fit the hit area.
    CHECK(choco::app::kFinderBoxSize + choco::app::kFinderBoxGap + label.bounds().w <= r.check.w);
    if (slot > 0) CHECK_FALSE(intersects(r.check, choco::app::finderCardRects(slot - 1).card));
  }
  CHECK(choco::app::findFinderVariant("choc3-reforged")->enhancements);
  CHECK_FALSE(choco::app::findFinderVariant("greatcc")->enhancements);
}

}  // TEST_SUITE

TEST_CASE("the finder's supported-games line fits its box on one line") {
  choco::gfx::text::TextStyle st;
  st.font = choco::gfx::text::builtinFont();
  st.size = choco::app::kFinderSupportedSize;
  const auto lay = choco::gfx::text::TextLayout::build(choco::app::kFinderSupportedLine, st, choco::app::kFinderSupportedWidth, 12);
  MESSAGE("supported line: " << lay.bounds().w << " px of " << choco::app::kFinderSupportedWidth);
  CHECK(lay.lineCount() == 1);
  CHECK(lay.drawnLineCount() == 1);
}

TEST_CASE("the game library: key.* lines survive load, save, adding and removing a game") {
  const std::string home = tempRoot("library-keys");
  const SavedHome restore(home);
  GameLibrary lib;
  std::string error;
  REQUIRE(loadGameLibrary(lib, error));
  auto text = [&] {
    std::ifstream in(platform::pathFromUtf8(lib.path), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
  };
  // A library without them is written without them.
  lib.entries["choc1"] = entryOf("/g/c1", "/g/c1/assets");
  REQUIRE(saveGameLibrary(lib, error));
  CHECK(text().find("key.") == std::string::npos);
  {
    std::ofstream out(platform::pathFromUtf8(lib.path), std::ios::binary | std::ios::app);
    out << "key.inventory = B\nkey.map_port=Space\nkey.quest_log  = none\nkey.jump = J\n";
  }
  GameLibrary loaded;
  REQUIRE(loadGameLibrary(loaded, error));
  const std::map<std::string, std::string> want = {{"inventory", "B"}, {"map_port", "Space"}, {"quest_log", "none"}, {"jump", "J"}};
  CHECK(loaded.keys == want);
  loaded.entries["choc2"] = entryOf("/g/c2", "/g/c2/assets");
  REQUIRE(saveGameLibrary(loaded, error));
  GameLibrary added;
  REQUIRE(loadGameLibrary(added, error));
  CHECK(added.keys == want);
  added.entries.clear();
  added.last.clear();
  REQUIRE(saveGameLibrary(added, error));
  GameLibrary removed;
  REQUIRE(loadGameLibrary(removed, error));
  CHECK(removed.keys == want);
  CHECK(removed.entries.empty());
}
