#include <android/log.h>
#include <android/input.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <inttypes.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "probe.h"

enum { CREATE = 1, RESTORE, RESUME, START, PAUSE, STOP, FOCUS, SAVE, DESTROY };
enum { JNI_FAILURE = 10, OVERSIZED, NON_ASCII };
enum { FINISH_MODE = 1, STATE_MASK = 3, FINISH_REQUEST = 32, MAX_CHARS = 64 };

typedef struct {
    w2c_probe module;
    unsigned generation, saved, mode, state;
    AInputQueue *queue;
} Probe;

typedef struct {
    unsigned flags, presence, fields[4], error;
} Snapshot;

static uint64_t process_generation;
static unsigned activity_generation, sequence;

static int failed(JNIEnv *env) {
    if (!(*env)->ExceptionCheck(env)) return 0;
    (*env)->ExceptionClear(env);
    return 1;
}

static jobject looper(JNIEnv *env, jclass cls, const char *name) {
    jmethodID method = (*env)->GetStaticMethodID(env, cls, name, "()Landroid/os/Looper;");
    if (failed(env) || !method) return NULL;
    jobject result = (*env)->CallStaticObjectMethod(env, cls, method);
    return failed(env) ? NULL : result;
}

static int main_looper(ANativeActivity *a) {
    JNIEnv *env = a->env;
    if ((*env)->PushLocalFrame(env, 3) < 0) {
        failed(env);
        return 0;
    }
    int same = 0;
    jclass cls = (*env)->FindClass(env, "android/os/Looper");
    if (!failed(env) && cls) {
        jobject main = looper(env, cls, "getMainLooper");
        jobject current = looper(env, cls, "myLooper");
        same = main && current && (*env)->IsSameObject(env, main, current);
    }
    (*env)->PopLocalFrame(env, NULL);
    return !failed(env) && same;
}

static void read_field(Probe *p, JNIEnv *env, jstring str, Snapshot *s, unsigned field) {
    if (!str) return;
    s->presence |= 1u << field;
    jsize len = (*env)->GetStringLength(env, str);
    if (failed(env)) { s->error = JNI_FAILURE; return; }
    if (len > MAX_CHARS) { s->error = OVERSIZED; return; }
    jchar chars[MAX_CHARS];
    if (len) (*env)->GetStringRegion(env, str, 0, len, chars);
    if (failed(env)) { s->error = JNI_FAILURE; return; }
    unsigned candidates = 31;
    for (jsize i = 0; i < len; ++i) {
        if (!chars[i] || chars[i] > 127) { s->error = NON_ASCII; return; }
        candidates = w2c_probe_intent_byte(&p->module, field, candidates, i, chars[i]);
    }
    s->fields[field] = w2c_probe_intent_byte(&p->module, field, candidates, len, 0);
}

static Snapshot snapshot(ANativeActivity *a, unsigned creating) {
    Probe *p = a->instance;
    Snapshot s = {0};
    JNIEnv *env = a->env;
    if ((*env)->PushLocalFrame(env, 16) < 0) {
        failed(env);
        s.error = JNI_FAILURE;
        return s;
    }
    jclass activity = (*env)->GetObjectClass(env, a->clazz);
    if (failed(env) || !activity) goto error;
    jmethodID get_intent = (*env)->GetMethodID(env, activity, "getIntent", "()Landroid/content/Intent;");
    if (failed(env) || !get_intent) goto error;
    jobject intent = (*env)->CallObjectMethod(env, a->clazz, get_intent);
    if (failed(env) || !intent) goto error;
    jclass cls = (*env)->GetObjectClass(env, intent);
    if (failed(env) || !cls) goto error;
    if (creating) {
        jmethodID mode = (*env)->GetMethodID(env, cls, "getBooleanExtra", "(Ljava/lang/String;Z)Z");
        if (failed(env) || !mode) goto error;
        jstring key = (*env)->NewStringUTF(env, "local.blood.intent28.FINISH");
        if (failed(env) || !key) goto error;
        jboolean finish = (*env)->CallBooleanMethod(env, intent, mode, key, JNI_FALSE);
        if (failed(env)) goto error;
        if (finish) p->mode = FINISH_MODE;
    }
    jmethodID flags = (*env)->GetMethodID(env, cls, "getFlags", "()I");
    if (failed(env) || !flags) goto error;
    s.flags = (unsigned)(*env)->CallIntMethod(env, intent, flags);
    if (failed(env)) goto error;
    const char *names[] = {"getAction", "getDataString", "getType", "getStringExtra"};
    for (unsigned i = 0; i < 4; ++i) {
        const char *signature = i == 3 ? "(Ljava/lang/String;)Ljava/lang/String;" : "()Ljava/lang/String;";
        jmethodID method = (*env)->GetMethodID(env, cls, names[i], signature);
        if (failed(env) || !method) goto error;
        jstring value;
        if (i == 3) {
            jstring key = (*env)->NewStringUTF(env, "android.intent.extra.TEXT");
            if (failed(env) || !key) goto error;
            value = (*env)->CallObjectMethod(env, intent, method, key);
        } else {
            value = (*env)->CallObjectMethod(env, intent, method);
        }
        if (failed(env)) goto error;
        read_field(p, env, value, &s, i);
        if (s.error) break;
    }
    goto done;
error:
    s.error = JNI_FAILURE;
done:
    (*env)->PopLocalFrame(env, NULL);
    if (failed(env)) s.error = JNI_FAILURE;
    return s;
}

static void record(Probe *p, unsigned phase, unsigned detail, Snapshot s,
                   unsigned classification, unsigned decision) {
    __android_log_print(ANDROID_LOG_INFO, "Intent28",
        "pid=%d proc=%" PRIu64 " activity=%u seq=%u mode=%u saved=%u "
        "phase=%u detail=%u flags=%08x presence=%x class=%u decision=%u",
        getpid(), process_generation, p->generation, ++sequence, p->mode, p->saved,
        phase, detail, s.flags, s.presence, classification, decision);
}

static void observe(ANativeActivity *a, unsigned phase) {
    Probe *p = a->instance;
    Snapshot s = snapshot(a, phase != RESUME);
    unsigned classification = w2c_probe_intent_end(&p->module, s.error, s.presence,
        s.fields[0], s.fields[1], s.fields[2], s.fields[3]);
    unsigned result = w2c_probe_intent_step(&p->module, p->state | p->mode, phase, classification);
    p->state = result & STATE_MASK;
    record(p, phase, 0, s, classification, result & ~STATE_MASK);
    if (result & FINISH_REQUEST) ANativeActivity_finish(a);
}

static void lifecycle(ANativeActivity *a, unsigned phase, unsigned detail) {
    record(a->instance, phase, detail, (Snapshot){0}, 0, 0);
}

static void start(ANativeActivity *a) { lifecycle(a, START, 0); }
static void resume(ANativeActivity *a) { observe(a, RESUME); }
static void paused(ANativeActivity *a) { lifecycle(a, PAUSE, 0); }
static void stop(ANativeActivity *a) { lifecycle(a, STOP, 0); }
static void focus(ANativeActivity *a, int has_focus) { lifecycle(a, FOCUS, has_focus != 0); }

static void *save(ANativeActivity *a, size_t *size) {
    unsigned char *marker = malloc(1);
    if (marker) *marker = 1;
    *size = marker ? 1 : 0;
    lifecycle(a, SAVE, *size);
    return marker;
}

static int drain_input(int fd, int events, void *data) {
    Probe *p = data;
    AInputEvent *event;
    while (p->queue && AInputQueue_getEvent(p->queue, &event) >= 0) {
        if (AInputQueue_preDispatchEvent(p->queue, event)) continue;
        AInputQueue_finishEvent(p->queue, event, 0);
    }
    return 1;
}

static void attach(ANativeActivity *a, AInputQueue *queue) {
    Probe *p = a->instance;
    if (p->queue) AInputQueue_detachLooper(p->queue);
    p->queue = queue;
    AInputQueue_attachLooper(queue, ALooper_forThread(), ALOOPER_POLL_CALLBACK, drain_input, p);
}

static void detach(ANativeActivity *a, AInputQueue *queue) {
    Probe *p = a->instance;
    if (p->queue && p->queue == queue) {
        AInputQueue_detachLooper(queue);
        p->queue = NULL;
    }
}

static void destroy(ANativeActivity *a) {
    Probe *p = a->instance;
    detach(a, p->queue);
    lifecycle(a, DESTROY, 0);
    wasm2c_probe_free(&p->module);
    a->instance = NULL;
    free(p);
}

__attribute__((visibility("default")))
void ANativeActivity_onCreate(ANativeActivity *a, void *saved, size_t size) {
    const char *failure = "looper";
    if (!ALooper_forThread() || !main_looper(a)) goto fatal;
    failure = "allocation";
    Probe *p = calloc(1, sizeof(*p));
    if (!p) goto fatal;
    if (!activity_generation) {
        struct timespec now;
        if (clock_gettime(CLOCK_BOOTTIME, &now) != 0) {
            failure = "clock";
            free(p);
            goto fatal;
        }
        process_generation = (uint64_t)now.tv_sec * 1000000000u + now.tv_nsec;
        wasm_rt_init();
    }
    wasm2c_probe_instantiate(&p->module);
    p->generation = ++activity_generation;
    p->saved = saved != NULL || size != 0;
    a->instance = p;
    a->callbacks->onStart = start;
    a->callbacks->onResume = resume;
    a->callbacks->onPause = paused;
    a->callbacks->onStop = stop;
    a->callbacks->onWindowFocusChanged = focus;
    a->callbacks->onSaveInstanceState = save;
    a->callbacks->onDestroy = destroy;
    a->callbacks->onInputQueueCreated = attach;
    a->callbacks->onInputQueueDestroyed = detach;
    observe(a, p->saved ? RESTORE : CREATE);
    return;
fatal:
    __android_log_print(ANDROID_LOG_ERROR, "Intent28", "fatal=%s", failure);
    ANativeActivity_finish(a);
}
