#include "Localization.h"
#include "json.hpp"
#include <jni.h>
#include <stdexcept>

namespace {
std::filesystem::path Path(JNIEnv* env, jbyteArray value) {
    if (!value) throw std::runtime_error("Missing localization path");
    std::string bytes(static_cast<size_t>(env->GetArrayLength(value)), '\0');
    env->GetByteArrayRegion(value, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte*>(bytes.data()));
    if (bytes.find('\0') != std::string::npos) throw std::runtime_error("Invalid localization path");
    return std::filesystem::u8path(bytes);
}
jbyteArray Metadata(JNIEnv* env, const mcloc::Package& pack) {
    const auto encoded = pack.Root().u8string();
    const std::string root(encoded.begin(), encoded.end());
    const std::string json = nlohmann::json({{"id",pack.Id()},{"title",pack.Title()},
        {"locale",pack.Locale()},{"digest",pack.Digest()},{"directory",root}}).dump();
    auto output = env->NewByteArray(static_cast<jsize>(json.size()));
    if (output) env->SetByteArrayRegion(output,0,static_cast<jsize>(json.size()),reinterpret_cast<const jbyte*>(json.data()));
    return output;
}
void Error(JNIEnv* env, const char* message) {
    if (env->ExceptionCheck()) return;
    // ZIP member names may contain non-BMP UTF-8. JNI ThrowNew accepts modified UTF-8 instead.
    const auto size = static_cast<jsize>(std::char_traits<char>::length(message));
    auto bytes = env->NewByteArray(size);
    if (!bytes) return;
    env->SetByteArrayRegion(bytes, 0, size, reinterpret_cast<const jbyte*>(message));
    auto stringClass = env->FindClass("java/lang/String");
    auto charset = env->NewStringUTF("UTF-8");
    auto text = env->NewObject(stringClass, env->GetMethodID(stringClass,"<init>","([BLjava/lang/String;)V"), bytes, charset);
    if (env->ExceptionCheck()) return;
    auto exceptionClass = env->FindClass("java/io/IOException");
    auto exception = env->NewObject(exceptionClass, env->GetMethodID(exceptionClass,"<init>","(Ljava/lang/String;)V"), text);
    if (exception) env->Throw(static_cast<jthrowable>(exception));
}
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_mechcommander_redux_LocalizationBridge_nativeImport(JNIEnv* env, jclass, jbyteArray zip, jbyteArray cache) {
    try {
        std::string error;
        const auto pack = mcloc::Package::Import(Path(env,zip),Path(env,cache),error);
        if (!pack) throw std::runtime_error(error);
        return Metadata(env,*pack);
    } catch(const std::exception& ex) { Error(env,ex.what()); return nullptr; }
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_mechcommander_redux_LocalizationBridge_nativePrepare(JNIEnv* env, jclass, jbyteArray zip, jbyteArray cache, jbyteArray runs) {
    try {
        std::string error;
        const auto pack = mcloc::Package::Import(Path(env,zip),Path(env,cache),error);
        if (!pack) throw std::runtime_error(error);
        const auto run = pack->PrepareRun(Path(env,runs),error);
        if (!run) throw std::runtime_error(error);
        return Metadata(env,*run);
    } catch(const std::exception& ex) { Error(env,ex.what()); return nullptr; }
}
