// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#ifdef __ANDROID__

#include <string>
#include <vector>

#include <android/log.h>
#include <jni.h>

#include <QCoreApplication>
#include <QMetaObject>

#include "citra_qt/quest_android_env.h"
#include "common/frame_test_switches.h"

int LaunchQtFrontend(int argc, char* argv[]);
void SetQuestAndroidContext(void* vm, void* activity);

namespace {
constexpr const char* kLogTag = "AzaharQuest";
} // namespace

extern "C" JNIEXPORT void JNICALL Java_org_azaharvr_quest_AzaharVrActivity_nativeRun(
    JNIEnv* env, jclass, jobject activity, jstring j_native_lib_dir, jstring j_files_dir,
    jstring j_external_dir) {
    JavaVM* vm = nullptr;
    if (env->GetJavaVM(&vm) != JNI_OK || !vm) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "GetJavaVM failed");
        return;
    }
    jobject activity_ref = env->NewGlobalRef(activity);

    const std::string native_lib_dir = QuestAndroid::FromJString(env, j_native_lib_dir);
    const std::string files_dir = QuestAndroid::FromJString(env, j_files_dir);
    const std::string external_dir = QuestAndroid::FromJString(env, j_external_dir);

    __android_log_print(ANDROID_LOG_INFO, kLogTag,
                        "nativeRun: libs=%s files=%s external=%s", native_lib_dir.c_str(),
                        files_dir.c_str(), external_dir.c_str());

    QuestAndroid::SetUp(native_lib_dir, files_dir, external_dir);
    Common::FrameTestSwitches::Load(); // before any thread reads a switch
    SetQuestAndroidContext(vm, activity_ref);

    std::string arg0 = "azahar";
    std::string arg1 = "--vr";
    std::vector<char*> argv{arg0.data(), arg1.data(), nullptr};
    const int rc = LaunchQtFrontend(2, argv.data());
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "LaunchQtFrontend returned %d", rc);

    SetQuestAndroidContext(nullptr, nullptr);
    env->DeleteGlobalRef(activity_ref);
}

extern "C" JNIEXPORT void JNICALL
Java_org_azaharvr_quest_AzaharVrActivity_nativeRequestQuit(JNIEnv*, jclass) {
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "nativeRequestQuit");
    if (QCoreApplication* app = QCoreApplication::instance()) {
        QMetaObject::invokeMethod(app, &QCoreApplication::quit, Qt::QueuedConnection);
    }
}

#endif // __ANDROID__
