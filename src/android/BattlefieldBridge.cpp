#include "stdafx.h"
#include "BattlefieldCommands.h"
#include <jni.h>

// Submit button actions to the same FIFO as finger events. Never block the Android UI on Redux.
namespace {
struct Request {
    const Battlefield::Command* command;
    uint32_t chord;
};
void SDLCALL perform(void* raw) {
    std::unique_ptr<Request> request(static_cast<Request*>(raw));
    if (request->command) Battlefield::activate(request->command->id);
    else if (request->chord != MCKeyBindings::NoKey) Battlefield::instantChord(request->chord);
    else Battlefield::cancel();
}
void submit(Request request) {
    if (!SDL_WasInit(SDL_INIT_VIDEO)) return;
    auto data = new Request(request);
    if (!SDL_RunOnMainThread(perform, data, false)) delete data;
}
}

extern "C" JNIEXPORT jobjectArray JNICALL
Java_org_mechcommander_redux_BattlefieldControls_entries(JNIEnv* env, jclass) {
    auto catalog = Battlefield::catalog();
    auto array = env->NewObjectArray(catalog.size(), env->FindClass("java/lang/String"), nullptr);
    if (!array) return nullptr;
    for (size_t i = 0; i < catalog.size(); ++i) {
        auto id = env->NewStringUTF(catalog[i].id);
        if (!id) return nullptr;
        env->SetObjectArrayElement(array, i, id);
        env->DeleteLocalRef(id);
    }
    return array;
}
extern "C" JNIEXPORT jint JNICALL
Java_org_mechcommander_redux_BattlefieldControls_kind(JNIEnv*, jclass, jint index) {
    auto catalog = Battlefield::catalog();
    return static_cast<jint>(catalog[static_cast<size_t>(index)].kind);
}
extern "C" JNIEXPORT void JNICALL
Java_org_mechcommander_redux_BattlefieldControls_activate(JNIEnv*, jclass, jint index) {
    auto catalog = Battlefield::catalog();
    if (index >= 0 && static_cast<size_t>(index) < catalog.size()) submit({&catalog[index], MCKeyBindings::NoKey});
}
extern "C" JNIEXPORT void JNICALL
Java_org_mechcommander_redux_BattlefieldControls_chord(JNIEnv*, jclass, jint binding) {
    submit({nullptr, static_cast<uint32_t>(binding)});
}
extern "C" JNIEXPORT jint JNICALL
Java_org_mechcommander_redux_BattlefieldControls_activeIndex(JNIEnv*, jclass) {
    const auto* active = Battlefield::pending();
    return active ? static_cast<jint>(active - Battlefield::catalog().data()) : -1;
}
