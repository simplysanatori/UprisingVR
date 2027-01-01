// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/android/app.h"

#include <cstdlib>
#include <string>
#include <vector>

#include <android/log.h>
#include <jni.h>
#include <unistd.h>

#include <QCoreApplication>
#include <QMetaObject>

#include "citra_qt/quest_android_env.h"
#include "uprising_vr/standalone.h"

void SetQuestAndroidContext(void* vm, void* activity);

namespace UprisingVr::Android {

namespace {

constexpr const char* kTag = "UprisingVR";

// Set while the program runs, on its thread, which is Java's own.
JNIEnv* g_env = nullptr;
jobject g_activity = nullptr;

bool Threw() {
    if (!g_env->ExceptionCheck()) {
        return false;
    }
    g_env->ExceptionDescribe();
    g_env->ExceptionClear();
    return true;
}

jmethodID Method(const char* name, const char* signature) {
    const jclass type = g_env->GetObjectClass(g_activity);
    const jmethodID method = g_env->GetMethodID(type, name, signature);
    g_env->DeleteLocalRef(type);
    return Threw() ? nullptr : method;
}

} // namespace

int RunPage(const char* page, const std::string& game) {
    const jmethodID run = Method("runPage", "(Ljava/lang/String;Ljava/lang/String;)I");
    if (!run) {
        return -1;
    }
    const jstring which = g_env->NewStringUTF(page);
    const jstring path = game.empty() ? nullptr : g_env->NewStringUTF(game.c_str());
    const int code = Threw() ? -1 : g_env->CallIntMethod(g_activity, run, which, path);
    const bool threw = Threw();
    g_env->DeleteLocalRef(which);
    g_env->DeleteLocalRef(path);
    __android_log_print(ANDROID_LOG_INFO, kTag, "%s ended with %d", page, threw ? -1 : code);
    return threw ? -1 : code;
}

void LeavePage(int code) {
    if (const jmethodID leave = Method("leave", "(I)V")) {
        g_env->CallVoidMethod(g_activity, leave, static_cast<jint>(code));
        if (!Threw()) {
            while (true) {
                pause(); // the activity ends the process
            }
        }
    }
    std::_Exit(code);
}

} // namespace UprisingVr::Android

/// `page`, `game`: null but in a page's process. The program's exit code.
extern "C" JNIEXPORT jint JNICALL Java_org_azaharvr_uprising_UprisingActivity_nativeRun(
    JNIEnv* env, jclass, jobject activity, jstring j_native_lib_dir, jstring j_files_dir,
    jstring j_external_dir, jstring j_shared_dir, jstring j_page, jstring j_game) {
    using namespace UprisingVr;
    JavaVM* vm = nullptr;
    if (env->GetJavaVM(&vm) != JNI_OK || !vm) {
        return 1;
    }
    const jobject activity_ref = env->NewGlobalRef(activity);
    Android::g_env = env;
    Android::g_activity = activity_ref;
    const std::string external_dir = QuestAndroid::FromJString(env, j_external_dir);
    setenv(Standalone::kSharedVariable, QuestAndroid::FromJString(env, j_shared_dir).c_str(), 1);
    QuestAndroid::SetUp(QuestAndroid::FromJString(env, j_native_lib_dir),
                        QuestAndroid::FromJString(env, j_files_dir), external_dir);
    SetQuestAndroidContext(vm, activity_ref);

    std::vector<std::string> args{"uprising-vr"};
    if (j_page) {
        args.push_back(QuestAndroid::FromJString(env, j_page));
    }
    args.emplace_back("--vr");
    if (j_game) {
        args.push_back(QuestAndroid::FromJString(env, j_game));
    }
    std::vector<char*> argv;
    for (std::string& arg : args) {
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);
    __android_log_print(ANDROID_LOG_INFO, Android::kTag, "%s in %s",
                        j_page ? args[1].c_str() : "start", external_dir.c_str());
    const int code = RunApp(static_cast<int>(args.size()), argv.data());
    __android_log_print(ANDROID_LOG_INFO, Android::kTag, "exit status %d", code);

    SetQuestAndroidContext(nullptr, nullptr);
    Android::g_activity = nullptr;
    Android::g_env = nullptr;
    env->DeleteGlobalRef(activity_ref);
    return code;
}

extern "C" JNIEXPORT void JNICALL
Java_org_azaharvr_uprising_UprisingActivity_nativeRequestQuit(JNIEnv*, jclass) {
    if (QCoreApplication* app = QCoreApplication::instance()) {
        QMetaObject::invokeMethod(app, &QCoreApplication::quit, Qt::QueuedConnection);
    }
}
