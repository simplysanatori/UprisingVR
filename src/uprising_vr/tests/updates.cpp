// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Uprising VR's releases are its own: nothing of Azahar VR's may be offered or put over it.

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <catch2/catch_test_macros.hpp>

#include "citra_qt/desktop_update.h"
#include "citra_qt/update_version.h"
#include "uprising_vr/identity.h"

// The updater checks its download with Qt's SHA-256 (citra_qt/desktop_update.cpp). Where Qt takes
// OpenSSL's, the LibreSSL linked into this program must not answer for it (CMakeLists.txt).
TEST_CASE("Updates: Qt's SHA-256, as the updater calls it", "[updates]") {
    QByteArray abc{"abc"};
    QBuffer file{&abc};
    REQUIRE(file.open(QIODevice::ReadOnly));
    QCryptographicHash hash{QCryptographicHash::Sha256};
    REQUIRE(hash.addData(&file));
    CHECK(hash.result().toHex() ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST_CASE("Uprising VR: releases are its own repository's and files", "[uprising]") {
    int argc = 1;
    char name[] = "uprising_vr_tests";
    char* argv[] = {name, nullptr};
    QCoreApplication app(argc, argv); // for the program's folder

    CHECK(DesktopUpdate::CanAutoUpdate()); // Azahar VR, from the same folder

    Common::FrameApp::Set(UprisingVr::Identity());
    using namespace UpdateChecker;
    const std::string repo = "https://github.com/simplysanatori/UprisingVR/releases/";
    CHECK(ReleasePageUrl("v0.2.0") == repo + "tag/v0.2.0");
    CHECK(IsReleasePageUrl(repo + "latest"));
    CHECK_FALSE(
        IsReleasePageUrl("https://github.com/simplysanatori/AzaharVR/releases/latest"));
    CHECK(FrameArchiveName("v0.2.0") == "uprising-vr-0.2.0-linux-arm64.tar.gz");
    CHECK(LinuxArchiveName("v0.2.0") == "uprising-vr-0.2.0-linux-x86_64.tar.gz");
    CHECK(WindowsArchiveName("v0.2.0") == "uprising-vr-0.2.0-windows-x86_64.zip");
    CHECK(ApkName("v0.2.0", "quest") == "uprising-vr-0.2.0-quest.apk");
    CHECK(ApkName("v0.2.0", "xr-elite") == "uprising-vr-0.2.0-xr-elite.apk");
    CHECK(ApkUrl("v0.2.0", "quest") == repo + "download/v0.2.0/uprising-vr-0.2.0-quest.apk");

    CHECK_FALSE(DesktopUpdate::CanAutoUpdate());
    CHECK(DesktopUpdate::Run(nullptr, "v9.9.9") == DesktopUpdate::Result::NotDownloaded);
    Common::FrameApp::Set({});
}

TEST_CASE("Uprising VR: quiet with no release or a pre-release only", "[uprising]") {
    using UpdateChecker::TagFromLatestReply;
    // What GitHub answers for releases/latest when there is nothing but pre-releases, or nothing
    CHECK(TagFromLatestReply(404, R"({"message":"Not Found","status":"404"})") == std::nullopt);
    CHECK(TagFromLatestReply(200, R"({"tag_name":"v0.2.0","prerelease":true})") == std::nullopt);
    CHECK(TagFromLatestReply(200, R"({"tag_name":"v0.2.0","draft":true})") == std::nullopt);
    CHECK(TagFromLatestReply(403, R"({"tag_name":"v0.2.0"})") == std::nullopt);
    CHECK(TagFromLatestReply(200, R"({"tag_name":"v0.2.0"})") == "v0.2.0");
}
