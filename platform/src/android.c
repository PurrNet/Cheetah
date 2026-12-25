// What Android's app gives the platform layer, where the app is another program's (purr/embed.h): the Java VM
// rooms' TLS calls (src/rtc/tls.c), and the app's own folders (src/io.c).
#ifdef __ANDROID__
#include <jni.h>
#include <stddef.h>

static JavaVM *java_vm;

// Java loaded the library the game is in (System.loadLibrary): the VM is the app's
JNIEXPORT jint JNI_OnLoad(JavaVM *vm, void *reserved)
{
    (void)reserved;
    java_vm = vm;
    return JNI_VERSION_1_6;
}

void *purr_android_vm(void)
{
    return java_vm;
}

// None of its own: the program the game is in says where saved files go (--data-dir, purr_embed_desc's arguments)
const char *purr_android_internal_data_path(void)
{
    return NULL;
}

const char *purr_android_cache_path(void)
{
    return NULL;
}
#else
typedef int purr_android_unused; // A translation unit can't be empty
#endif
