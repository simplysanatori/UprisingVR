// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The standalone headsets (Meta Quest, VIVE XR Elite): an app there has no window, so there's no
// Flat, and its files are in a folder of its own on the headset's shared storage.

#pragma once

#include <string>
#include <vector>

#include "common/frame_product.h"
#include "uprising_vr/data/azahar_copy.h"
#include "uprising_vr/launcher/game_finder.h"

namespace UprisingVr::Standalone {

/// This build is one's. Only tests change it (UPRISINGVR_STANDALONE=1 in main.cpp).
inline bool g_on = Common::FrameProduct::kQuest;

/// What the activity says (android/uprising/java), in the environment: the shared storage, and that
/// the app may not write there ("1").
inline constexpr const char* kSharedVariable = "UPRISINGVR_SHARED_STORAGE";
inline constexpr const char* kNoAccessVariable = "AZAHARVR_NO_FILE_ACCESS"; ///< as Azahar VR's

/// `shared`: /storage/emulated/0, with no slash at its end; `user`: our user folder, with one.
GamePlaces Places(const std::string& user, const std::string& shared);
/// Azahar VR's folders, as its own activity picks them: the shared one, and the app's own when it
/// had no file access, which only Android 10 lets another app read.
std::vector<Copy::AzaharVr> AzaharVrs(const std::string& shared);
/// The same of this headset.
GamePlaces Places();
std::vector<Copy::AzaharVr> AzaharVrs();

bool NoFileAccess();

} // namespace UprisingVr::Standalone
