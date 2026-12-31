#include "android/host/native_activity.c"
#include <android/native_window_jni.h>

struct BloodAndroidRenderer {
    JNIEnv *env;
    jobject player;
};

void probe_log(const uint8_t *line, size_t len) {
    __android_log_print(ANDROID_LOG_INFO, "MediaProbe", "%.*s", (int)len, (const char *)line);
}

static bool failed(JNIEnv *e) {
    if (!(*e)->ExceptionCheck(e)) return false;
    (*e)->ExceptionClear(e);
    __android_log_print(ANDROID_LOG_ERROR, "MediaProbe", "JNI failure");
    return true;
}

static BloodAndroidRenderer *create_surface(ANativeWindow *window, uint32_t w, uint32_t h, float scale) {
    return calloc(1, sizeof(BloodAndroidRenderer));
}

static void release_player(BloodAndroidRenderer *r) {
    if (!r || !r->player) return;
    JNIEnv *e = r->env;
    jclass cls = (*e)->GetObjectClass(e, r->player);
    jmethodID method = (*e)->GetMethodID(e, cls, "release", "()V");
    if (method) (*e)->CallVoidMethod(e, r->player, method);
    failed(e);
    (*e)->DeleteLocalRef(e, cls);
    (*e)->DeleteGlobalRef(e, r->player);
    r->player = NULL;
    __android_log_print(ANDROID_LOG_INFO, "MediaProbe", "released");
}

static thread_local int32_t last_release_ms = -1;

int32_t probe_last_release(void) { return last_release_ms; }

static void destroy_surface(BloodAndroidRenderer *r) {
    if (r->player) {
        JNIEnv *e = r->env;
        jclass cls = (*e)->GetObjectClass(e, r->player);
        jmethodID read = (*e)->GetMethodID(e, cls, "getCurrentPosition", "()I");
        jint position = read ? (*e)->CallIntMethod(e, r->player, read) : -1;
        last_release_ms = failed(e) ? -1 : position;
        (*e)->DeleteLocalRef(e, cls);
        __android_log_print(ANDROID_LOG_INFO, "MediaProbe", "release_ms=%d", last_release_ms);
    }
    release_player(r);
    free(r);
}

__attribute__((constructor)) static void register_surface(void) {
    BloodAndroidRendererOps ops = {.create = create_surface, .destroy = destroy_surface};
    blood_android_set_renderer_ops(&ops);
}

static bool prepare(BloodAndroidHost *s) {
    JNIEnv *e = s->activity->env;
    BloodAndroidRenderer *r = s->renderer;
    if (r->player) return true;
    r->env = e;
    jclass cls = (*e)->FindClass(e, "android/media/MediaPlayer");
    if (!cls) return false;
    jmethodID ctor = (*e)->GetMethodID(e, cls, "<init>", "()V");
    if (!ctor) return false;
    jobject player = (*e)->NewObject(e, cls, ctor);
    if (!player) return false;
    r->player = (*e)->NewGlobalRef(e, player);
    if (!r->player) return false;
    jobject surface = ANativeWindow_toSurface(e, s->window);
    if (!surface) return false;
    jmethodID set_surface = (*e)->GetMethodID(e, cls, "setSurface", "(Landroid/view/Surface;)V");
    if (!set_surface) return false;
    (*e)->CallVoidMethod(e, player, set_surface, surface);
    if (failed(e)) return false;
    jobject activity = s->activity->clazz;
    jmethodID assets = (*e)->GetMethodID(e, (*e)->GetObjectClass(e, activity), "getAssets", "()Landroid/content/res/AssetManager;");
    if (!assets) return false;
    jobject manager = (*e)->CallObjectMethod(e, activity, assets);
    if (!manager) return false;
    jmethodID open_fd = (*e)->GetMethodID(e, (*e)->GetObjectClass(e, manager), "openFd", "(Ljava/lang/String;)Landroid/content/res/AssetFileDescriptor;");
    if (!open_fd) return false;
    jobject fd = (*e)->CallObjectMethod(e, manager, open_fd, (*e)->NewStringUTF(e, "silent100seconds.mp4"));
    if (!fd) return false;
    jmethodID data = (*e)->GetMethodID(e, cls, "setDataSource", "(Landroid/content/res/AssetFileDescriptor;)V");
    if (!data) return false;
    (*e)->CallVoidMethod(e, player, data, fd);
    bool error = failed(e);
    jmethodID close = (*e)->GetMethodID(e, (*e)->GetObjectClass(e, fd), "close", "()V");
    if (!close) return false;
    (*e)->CallVoidMethod(e, fd, close);
    if (failed(e) || error) return false;
    jmethodID ready = (*e)->GetMethodID(e, cls, "prepare", "()V");
    if (!ready) return false;
    (*e)->CallVoidMethod(e, player, ready);
    return !failed(e);
}

bool probe_prepare(uint64_t handle) {
    BloodAndroidHost *s = blood_android_borrow_lookup_pinned(handle);
    if (!s) return false;
    bool ok = false;
    if (s->activity && s->renderer && s->window) {
        JNIEnv *e = s->activity->env;
        if ((*e)->PushLocalFrame(e, 32) == 0) {
            ok = prepare(s);
            if (failed(e)) ok = false;
            if (!ok) release_player(s->renderer);
            (*e)->PopLocalFrame(e, NULL);
        }
    }
    blood_android_unpin(s);
    return ok;
}

void probe_release(uint64_t handle) {
    BloodAndroidHost *s = blood_android_borrow_lookup_pinned(handle);
    if (!s) return;
    release_player(s->renderer);
    blood_android_unpin(s);
}

static bool command(uint64_t handle, const char *name, const char *sig, jlong ms, jint mode) {
    BloodAndroidHost *s = blood_android_borrow_lookup_pinned(handle);
    if (!s) return false;
    BloodAndroidRenderer *r = s->renderer;
    bool ok = false;
    if (r && r->player) {
        JNIEnv *e = r->env;
        jclass cls = (*e)->GetObjectClass(e, r->player);
        jmethodID method = (*e)->GetMethodID(e, cls, name, sig);
        if (method) (*e)->CallVoidMethod(e, r->player, method, ms, mode);
        ok = !failed(e) && method;
        (*e)->DeleteLocalRef(e, cls);
        __android_log_print(ANDROID_LOG_INFO, "MediaProbe", "call=%s ms=%lld mode=%d ok=%d", name, (long long)ms, mode, ok);
    }
    blood_android_unpin(s);
    return ok;
}

bool probe_play(uint64_t handle) { return command(handle, "start", "()V", 0, 0); }
bool probe_pause(uint64_t handle) { return command(handle, "pause", "()V", 0, 0); }
bool probe_seek(uint64_t handle, int64_t ms, int32_t mode) { return command(handle, "seekTo", "(JI)V", ms, mode); }

static int32_t speed_mapping(JNIEnv *e, jobject activity) {
    jclass cls = (*e)->GetObjectClass(e, activity);
    if (!cls) return -1;
    jmethodID get = (*e)->GetMethodID(e, cls, "getIntent", "()Landroid/content/Intent;");
    if (!get) return -1;
    jobject intent = (*e)->CallObjectMethod(e, activity, get);
    if (failed(e) || !intent) return -1;
    jclass type = (*e)->GetObjectClass(e, intent);
    if (!type) return -1;
    jmethodID extra = (*e)->GetMethodID(e, type, "getBooleanExtra", "(Ljava/lang/String;Z)Z");
    if (!extra) return -1;
    jstring key = (*e)->NewStringUTF(e, "speed_mapping");
    if (!key) return -1;
    return (*e)->CallBooleanMethod(e, intent, extra, key, JNI_FALSE);
}

int32_t probe_speed_mapping(uint64_t handle) {
    BloodAndroidHost *s = blood_android_borrow_lookup_pinned(handle);
    if (!s) return -1;
    int32_t enabled = -1;
    if (s->activity) {
        JNIEnv *e = s->activity->env;
        if ((*e)->PushLocalFrame(e, 8) == 0) {
            enabled = speed_mapping(e, s->activity->clazz);
            (*e)->PopLocalFrame(e, NULL);
        }
        if (failed(e)) enabled = -1;
    }
    blood_android_unpin(s);
    return enabled;
}

static float platform_rate(JNIEnv *e, jobject player, float target) {
    jclass cls = (*e)->GetObjectClass(e, player);
    if (!cls) return -1;
    jmethodID get = (*e)->GetMethodID(e, cls, "getPlaybackParams", "()Landroid/media/PlaybackParams;");
    if (!get) return -1;
    jobject params = (*e)->CallObjectMethod(e, player, get);
    if (failed(e) || !params) return -1;
    jclass type = (*e)->GetObjectClass(e, params);
    if (!type) return -1;
    if (target > 0) {
        jmethodID speed = (*e)->GetMethodID(e, type, "setSpeed", "(F)Landroid/media/PlaybackParams;");
        if (!speed) return -1;
        jobject changed = (*e)->CallObjectMethod(e, params, speed, target);
        if (failed(e) || !changed) return -1;
        jmethodID set = (*e)->GetMethodID(e, cls, "setPlaybackParams", "(Landroid/media/PlaybackParams;)V");
        if (!set) return -1;
        (*e)->CallVoidMethod(e, player, set, changed);
        if (failed(e)) return -1;
        params = (*e)->CallObjectMethod(e, player, get);
        if (failed(e) || !params) return -1;
    }
    jmethodID read = (*e)->GetMethodID(e, type, "getSpeed", "()F");
    if (!read) return -1;
    return (*e)->CallFloatMethod(e, params, read);
}

float probe_rate(uint64_t handle, float target) {
    BloodAndroidHost *s = blood_android_borrow_lookup_pinned(handle);
    if (!s) return -1;
    BloodAndroidRenderer *r = s->renderer;
    float rate = -1;
    if (r && r->player) {
        JNIEnv *e = r->env;
        if ((*e)->PushLocalFrame(e, 12) == 0) {
            rate = platform_rate(e, r->player, target);
            (*e)->PopLocalFrame(e, NULL);
        }
        if (failed(e)) rate = -1;
    }
    blood_android_unpin(s);
    return rate;
}

bool probe_read(uint64_t handle, int32_t *duration, int32_t *position, bool *playing) {
    BloodAndroidHost *s = blood_android_borrow_lookup_pinned(handle);
    if (!s) return false;
    BloodAndroidRenderer *r = s->renderer;
    bool ok = false;
    if (r && r->player) {
        JNIEnv *e = r->env;
        if ((*e)->PushLocalFrame(e, 16) == 0) {
            jclass cls = (*e)->GetObjectClass(e, r->player);
            *duration = (*e)->CallIntMethod(e, r->player, (*e)->GetMethodID(e, cls, "getDuration", "()I"));
            if (!failed(e) && *duration > 0) {
                *position = (*e)->CallIntMethod(e, r->player, (*e)->GetMethodID(e, cls, "getCurrentPosition", "()I"));
                if (!failed(e)) {
                    *playing = (*e)->CallBooleanMethod(e, r->player, (*e)->GetMethodID(e, cls, "isPlaying", "()Z"));
                    ok = !failed(e);
                }
            }
            (*e)->PopLocalFrame(e, NULL);
        }
    }
    blood_android_unpin(s);
    return ok;
}

bool probe_available(uint64_t handle) {
    BloodAndroidHost *s = blood_android_borrow_lookup_pinned(handle);
    if (!s) return false;
    bool ready = s->renderer && s->renderer->player;
    blood_android_unpin(s);
    return ready;
}

bool probe_toast(uint64_t handle, const uint8_t *bytes, size_t len) {
    char text[64];
    if (!len || len >= sizeof(text)) return false;
    memcpy(text, bytes, len);
    text[len] = 0;
    BloodAndroidHost *s = blood_android_borrow_lookup_pinned(handle);
    if (!s) return false;
    bool ok = false;
    if (s->activity) {
        JNIEnv *e = s->activity->env;
        if ((*e)->PushLocalFrame(e, 8) == 0) {
            jclass cls = (*e)->FindClass(e, "android/widget/Toast");
            jmethodID make = cls ? (*e)->GetStaticMethodID(e, cls, "makeText", "(Landroid/content/Context;Ljava/lang/CharSequence;I)Landroid/widget/Toast;") : NULL;
            jstring message = make ? (*e)->NewStringUTF(e, text) : NULL;
            jobject toast = message ? (*e)->CallStaticObjectMethod(e, cls, make, s->activity->clazz, message, 0) : NULL;
            jmethodID show = toast ? (*e)->GetMethodID(e, cls, "show", "()V") : NULL;
            if (show) (*e)->CallVoidMethod(e, toast, show);
            ok = !failed(e) && show;
            (*e)->PopLocalFrame(e, NULL);
        }
    }
    blood_android_unpin(s);
    return ok;
}
