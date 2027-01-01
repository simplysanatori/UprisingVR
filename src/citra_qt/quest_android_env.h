// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What a program of these libraries needs on Android before it starts: the JNI entries of Azahar VR
// (quest_android_main.cpp) and Uprising VR (src/uprising_vr/android/app.cpp) call it.

#pragma once

#ifdef __ANDROID__

#include <cstdio>
#include <cstdlib>
#include <string>

#include <android/log.h>
#include <jni.h>
#include <sys/stat.h>

#include <QString>

#include "common/file_util.h"
#include "core/custom_tex/delete.h"

namespace QuestAndroid {

inline std::string FromJString(JNIEnv* env, jstring s) {
    if (!s) {
        return {};
    }
    const char* utf = env->GetStringUTFChars(s, nullptr);
    std::string out = utf ? utf : "";
    if (utf) {
        env->ReleaseStringUTFChars(s, utf);
    }
    return out;
}

inline void QtLogToLogcat(QtMsgType type, const QMessageLogContext&, const QString& msg) {
    android_LogPriority prio = ANDROID_LOG_INFO;
    switch (type) {
    case QtDebugMsg:
        prio = ANDROID_LOG_DEBUG;
        break;
    case QtInfoMsg:
        prio = ANDROID_LOG_INFO;
        break;
    case QtWarningMsg:
        prio = ANDROID_LOG_WARN;
        break;
    case QtCriticalMsg:
    case QtFatalMsg:
        prio = ANDROID_LOG_ERROR;
        break;
    }
    const QByteArray utf8 = msg.toUtf8();
    __android_log_print(prio, "Qt", "%s", utf8.constData());
}

/// The environment and the user folder (`external_dir`), before QApplication and any thread.
inline void SetUp(const std::string& native_lib_dir, const std::string& files_dir,
                  const std::string& external_dir) {
    // Configure Qt 6 offscreen QPA + font directory + SSL certs + user paths before QApplication.
    setenv("QT_QPA_PLATFORM", "offscreen", 1);
    setenv("QT_PLUGIN_PATH", native_lib_dir.c_str(), 1);
    const std::string font_dir = files_dir + "/fonts";
    setenv("QT_QPA_FONTDIR", font_dir.c_str(), 1);
    const std::string art_dir = files_dir + "/art";
    setenv("AZAHARFRAME_ART", art_dir.c_str(), 1);
    const std::string cert_file = files_dir + "/certs/cacert.pem";
    setenv("SSL_CERT_FILE", cert_file.c_str(), 1);

    const std::string config_dir = external_dir + "/config";
    const std::string data_dir = external_dir + "/data";
    const std::string cache_dir = files_dir + "/cache";
    setenv("HOME", external_dir.c_str(), 1);
    setenv("XDG_CONFIG_HOME", config_dir.c_str(), 1);
    setenv("XDG_DATA_HOME", data_dir.c_str(), 1);
    setenv("XDG_CACHE_HOME", cache_dir.c_str(), 1);
    // Archives are unpacked in the temporary folder (no /tmp here), by the 7-Zip packed as a library:
    // an app may only start programs from its library folder.
    mkdir(cache_dir.c_str(), 0700);
    const std::string temp_dir = cache_dir + "/tmp";
    mkdir(temp_dir.c_str(), 0700);
    setenv("TMPDIR", temp_dir.c_str(), 1);
    const std::string seven_zip = native_lib_dir + "/lib7zz.so";
    setenv("AZAHAR_7ZZ", seven_zip.c_str(), 1);

    qInstallMessageHandler(QtLogToLogcat);
    FileUtil::SetUserPath(external_dir + "/");
    // Packs the player copies there stay out of the headset's gallery.
    mkdir((external_dir + "/load").c_str(), 0770);
    if (std::FILE* marker = std::fopen((external_dir + "/load/.nomedia").c_str(), "a")) {
        std::fclose(marker);
    }
    const std::string texture_links = files_dir + "/textures";
    setenv("AZAHARVR_TEXTURE_LINKS", texture_links.c_str(), 1);
    CustomTex::Deletion::FinishDeletes(external_dir + "/load"); // what an earlier run had no time for
}

} // namespace QuestAndroid

#endif // __ANDROID__
