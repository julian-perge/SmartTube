#include <android/log.h>
#include <android/native_activity.h>
#include <android/input.h>
#include <android/looper.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "grid.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "Browse28", __VA_ARGS__)
#define CHECK(label, condition) do { \
    if ((*env)->ExceptionCheck(env) || !(condition)) { stage = label; goto reject; } \
} while (0)
#define TAKE(type, name, expression) type name = (expression); CHECK(#name, name)
#define CLASS(name, path) TAKE(jclass, name, (*env)->FindClass(env, path))
#define TYPE(name, object) TAKE(jclass, name, (*env)->GetObjectClass(env, object))
#define METHOD(name, type, signature) \
    TAKE(jmethodID, name, (*env)->GetMethodID(env, type, #name, signature))
#define STATIC(name, type, signature) \
    TAKE(jmethodID, name, (*env)->GetStaticMethodID(env, type, #name, signature))
#define CALL(receiver, name, ...) (*env)->CallObjectMethod(env, receiver, name, ##__VA_ARGS__)
#define GET(name, receiver, type, method, signature) \
    METHOD(method, type, signature); TAKE(jobject, name, CALL(receiver, method))
#define VOID(receiver, method, ...) do { \
    (*env)->CallVoidMethod(env, receiver, method, __VA_ARGS__); CHECK(#method, 1); \
} while (0)
#define METRIC(name, field) \
    TAKE(jfieldID, field, (*env)->GetFieldID(env, metrics_type, #field, "I")); \
    jint name = (*env)->GetIntField(env, metrics, field); CHECK(#field, name > 0)

enum {
    SCREEN_LAYOUT = 0x7f010001,
    FIRST_TITLE = 0x7f020000,
    FIRST_DESCRIPTION = 0x7f020004,
    NEW_LABEL = 0x7f020008,
    LIVE_LABEL = 0x7f020009,
    TOKEN_MASK = 65535,
    HANDLED = 1 << 16,
    FINISH = 1 << 17,
    REDRAW = 1 << 18
};

struct Screen {
    ANativeActivity *activity;
    AInputQueue *queue;
    jobject root;
    w2c_grid wasm;
    uint32_t token;
    bool active, focused, closing;
};

static bool draw(struct Screen *s, uint32_t token) {
    JNIEnv *env = s->activity->env;
    const char *stage;
    int frame = (*env)->PushLocalFrame(env, 64) == 0;
    CHECK("frame", frame);
    jobject context = s->activity->clazz;
    TYPE(activity_type, context);
    GET(resources, context, activity_type, getResources, "()Landroid/content/res/Resources;");
    TYPE(resources_type, resources);
    GET(metrics, resources, resources_type, getDisplayMetrics, "()Landroid/util/DisplayMetrics;");
    TYPE(metrics_type, metrics);
    METRIC(width, widthPixels);
    METRIC(height, heightPixels);
    METRIC(dpi, densityDpi);
    CHECK("display", w2c_grid_valid_display(&s->wasm, width, height, dpi) == 1);
    jobject root = s->root;
    if (!root) {
        GET(inflater, context, activity_type, getLayoutInflater, "()Landroid/view/LayoutInflater;");
        TYPE(inflater_type, inflater);
        METHOD(inflate, inflater_type, "(ILandroid/view/ViewGroup;)Landroid/view/View;");
        root = CALL(inflater, inflate, SCREEN_LAYOUT, (jobject)NULL);
        CHECK("inflate", root);
    }
    CLASS(group, "android/view/ViewGroup");
    CLASS(view, "android/view/View");
    CLASS(text, "android/widget/TextView");
    CHECK("root", (*env)->IsInstanceOf(env, root, group));
    METHOD(getChildAt, group, "(I)Landroid/view/View;");
    METHOD(measure, view, "(II)V");
    METHOD(getMeasuredHeight, view, "()I");
    METHOD(getMeasuredWidth, view, "()I");
    METHOD(setText, text, "(I)V");
    METHOD(setX, view, "(F)V");
    METHOD(setY, view, "(F)V");
    METHOD(setPivotX, view, "(F)V");
    METHOD(setPivotY, view, "(F)V");
    METHOD(setScaleX, view, "(F)V");
    METHOD(setScaleY, view, "(F)V");
    METHOD(setElevation, view, "(F)V");
    METHOD(setVisibility, view, "(I)V");
    METHOD(setBackgroundColor, view, "(I)V");
    jobject cards[2];
    int measurements[4];
    int values[2][8];
    for (int col = 0; col < 2; col++) {
        TAKE(jobject, card, CALL(root, getChildAt, col));
        CHECK("card", (*env)->IsInstanceOf(env, card, group));
        TAKE(jobject, info, CALL(card, getChildAt, 1));
        CHECK("info", (*env)->IsInstanceOf(env, info, group));
        TAKE(jobject, title, CALL(info, getChildAt, 0));
        TAKE(jobject, description, CALL(info, getChildAt, 1));
        CHECK("title", (*env)->IsInstanceOf(env, title, text));
        CHECK("description", (*env)->IsInstanceOf(env, description, text));
        int id = w2c_grid_card_identity(&s->wasm, token, col);
        CHECK("identity", id >= 100 && id <= 103);
        VOID(title, setText, FIRST_TITLE + id - 100);
        VOID(description, setText, FIRST_DESCRIPTION + id - 100);
        VOID(card, measure, 0x40000000 | 401, 0);
        int th = (*env)->CallIntMethod(env, title, getMeasuredHeight);
        CHECK("title_measure", th > 0);
        int dh = (*env)->CallIntMethod(env, description, getMeasuredHeight);
        CHECK("content_measure", dh > 0);
        TAKE(jobject, frameView, CALL(card, getChildAt, 0));
        CHECK("image_type", (*env)->IsInstanceOf(env, frameView, group));
        TAKE(jobject, clip, CALL(frameView, getChildAt, 0));
        int ch = (*env)->CallIntMethod(env, clip, getMeasuredHeight);
        CHECK("clip_measure", ch > 0);
        CHECK("card_metrics", w2c_grid_valid_card(&s->wasm, th, dh, ch) == 1);
        measurements[col * 2] = th;
        measurements[col * 2 + 1] = dh;
        int *v = values[col];
        for (int i = 0; i < 8; i++) {
            v[i] = w2c_grid_view_field(&s->wasm, token, col, th, dh, i);
            CHECK("view_field", v[i] >= 0);
        }
        CHECK("bound_identity", v[5] == id);
        int h = (*env)->CallIntMethod(env, card, getMeasuredHeight);
        CHECK("card_height", h == v[6]);
        int w = (*env)->CallIntMethod(env, card, getMeasuredWidth);
        CHECK("card_width", w == v[7]);
        cards[col] = card;
        LOG("token=%u col=%d id=%d measured=%dx%d text=%d,%d clip=%d zoom=%d", token, col, id, w, h, th, dh, ch, v[4]);
    }
    uint32_t pair = w2c_grid_bind_pair(&s->wasm, token, measurements[0], measurements[1],
        measurements[2], measurements[3]);
    CHECK("bindings", pair != UINT32_MAX);
    for (int col = 0; col < 2; col++) {
        int *v = values[col];
        jobject card = cards[col];
        TAKE(jobject, image, CALL(card, getChildAt, 0));
        CHECK("image", (*env)->IsInstanceOf(env, image, group));
        TAKE(jobject, badge, CALL(image, getChildAt, 1));
        CHECK("badge", (*env)->IsInstanceOf(env, badge, text));
        TAKE(jobject, bar, CALL(image, getChildAt, 2));
        uint32_t flags = (pair >> (16 * col)) & 65535;
        CHECK("commands", flags != 65535 && (flags & 255) <= 100);
        if (flags & 256) {
            VOID(bar, setPivotX, 0.0f);
            VOID(bar, setScaleX, (flags & 255) / 100.0f);
        }
        VOID(bar, setVisibility, (flags & 256) ? 0 : 8);
        if (flags & 2048) {
            CHECK("badge resource", (flags & 1536) == 512 || (flags & 1536) == 1024);
            VOID(badge, setText, (flags & 512) ? NEW_LABEL : LIVE_LABEL);
        }
        VOID(badge, setVisibility, (flags & 2048) ? 0 : 8);
        VOID(badge, setBackgroundColor, (flags & 4096) ? -65536 : -16777216);
        LOG("binding token=%u col=%d flags=%u", token, col, flags);
        VOID(card, setX, (jfloat)v[0]);
        VOID(card, setY, (jfloat)v[1]);
        VOID(card, setPivotX, (jfloat)v[2]);
        VOID(card, setPivotY, (jfloat)v[3]);
        VOID(card, setScaleX, v[4] / 32768.0f);
        VOID(card, setScaleY, v[4] / 32768.0f);
        VOID(card, setElevation, v[4] > 32768 ? 1.0f : 0.0f);
    }
    if (!s->root) {
        CLASS(params, "android/view/ViewGroup$LayoutParams");
        TAKE(jmethodID, init, (*env)->GetMethodID(env, params, "<init>", "(II)V"));
        TAKE(jobject, options, (*env)->NewObject(env, params, init, -1, -1));
        METHOD(addContentView, activity_type, "(Landroid/view/View;Landroid/view/ViewGroup$LayoutParams;)V");
        VOID(context, addContentView, root, options);
        s->root = (*env)->NewGlobalRef(env, root);
        CHECK("global", s->root);
    }
    (*env)->PopLocalFrame(env, NULL);
    s->token = token;
    LOG("display token=%u", token);
    return true;
reject:
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (frame) (*env)->PopLocalFrame(env, NULL);
    LOG("rejected stage=%s", stage);
    return false;
}

static void close_screen(struct Screen *s) {
    if (s->closing) return;
    s->closing = true;
    ANativeActivity_finish(s->activity);
}

static int input(int fd, int events, void *data) {
    (void)fd;
    struct Screen *s = data;
    if (events & (ALOOPER_EVENT_ERROR | ALOOPER_EVENT_HANGUP | ALOOPER_EVENT_INVALID)) {
        LOG("queue failure=%d", events);
        close_screen(s);
        return 0;
    }
    AInputEvent *e;
    while (s->queue && AInputQueue_getEvent(s->queue, &e) >= 0) {
        if (AInputQueue_preDispatchEvent(s->queue, e)) continue;
        int handled = 0;
        if (s->active && s->focused && !s->closing && AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
            int code = AKeyEvent_getKeyCode(e);
            int action = AKeyEvent_getAction(e);
            uint32_t result = w2c_grid_grid_step(&s->wasm, s->token, action, code, AKeyEvent_getRepeatCount(e),
                (AKeyEvent_getFlags(e) & AKEY_EVENT_FLAG_CANCELED) != 0);
            handled = (result & HANDLED) != 0;
            if ((result & REDRAW) && !draw(s, result & TOKEN_MASK)) close_screen(s);
            LOG("key=%d action=%d handled=%d token=%u", code, action, handled, s->token);
            if (result & FINISH) close_screen(s);
        }
        AInputQueue_finishEvent(s->queue, e, handled);
    }
    return 1;
}

static void attach(ANativeActivity *a, AInputQueue *q) {
    struct Screen *s = a->instance;
    if (s->queue) AInputQueue_detachLooper(s->queue);
    s->queue = q;
    AInputQueue_attachLooper(q, ALooper_forThread(), ALOOPER_POLL_CALLBACK, input, s);
}

static void detach(ANativeActivity *a, AInputQueue *q) {
    struct Screen *s = a->instance;
    if (s->queue && s->queue == q) {
        AInputQueue_detachLooper(q);
        s->queue = NULL;
    }
}

static void resume(ANativeActivity *a) {
    struct Screen *s = a->instance;
    s->active = true;
    if (!s->closing && !draw(s, s->token)) close_screen(s);
}

static void suspend_screen(ANativeActivity *a) {
    struct Screen *s = a->instance;
    s->active = false;
    LOG("paused token=%u", s->token);
}

static void focus(ANativeActivity *a, int focused) {
    struct Screen *s = a->instance;
    s->focused = focused != 0;
    LOG("active=%d focus=%d", s->active, focused);
}

static void *save(ANativeActivity *a, size_t *size) {
    struct Screen *s = a->instance;
    uint32_t *token = malloc(sizeof(*token));
    if (token) *token = s->token;
    *size = token ? sizeof(*token) : 0;
    return token;
}

static void destroy(ANativeActivity *a) {
    struct Screen *s = a->instance;
    if (s->queue) detach(a, s->queue);
    if (s->root) (*a->env)->DeleteGlobalRef(a->env, s->root);
    wasm2c_grid_free(&s->wasm);
    wasm_rt_free();
    LOG("exit token=%u", s->token);
    free(s);
    a->instance = NULL;
}

JNIEXPORT void ANativeActivity_onCreate(ANativeActivity *a, void *saved, size_t size) {
    JNIEnv *env = a->env;
    const char *stage;
    CLASS(looper, "android/os/Looper");
    STATIC(myLooper, looper, "()Landroid/os/Looper;");
    STATIC(getMainLooper, looper, "()Landroid/os/Looper;");
    TAKE(jobject, current, (*env)->CallStaticObjectMethod(env, looper, myLooper));
    TAKE(jobject, main, (*env)->CallStaticObjectMethod(env, looper, getMainLooper));
    CHECK("main_looper", (*env)->IsSameObject(env, current, main));
    TYPE(activity_type, a->clazz);
    GET(window, a->clazz, activity_type, getWindow, "()Landroid/view/Window;");
    TYPE(window_type, window);
    METHOD(takeSurface, window_type, "(Landroid/view/SurfaceHolder$Callback2;)V");
    VOID(window, takeSurface, (jobject)NULL);
    struct Screen *s = calloc(1, sizeof(*s));
    if (!s || !ALooper_forThread()) {
        free(s);
        LOG("startup failed");
        ANativeActivity_finish(a);
        return;
    }
    uint32_t token = 0;
    if (saved && size == sizeof(token)) memcpy(&token, saved, size);
    wasm_rt_init();
    wasm2c_grid_instantiate(&s->wasm);
    w2c_grid_0x5F_wasm_call_ctors(&s->wasm);
    s->token = w2c_grid_grid_restore(&s->wasm, token);
    a->instance = s;
    s->activity = a;
    a->callbacks->onInputQueueCreated = attach;
    a->callbacks->onInputQueueDestroyed = detach;
    a->callbacks->onResume = resume;
    a->callbacks->onPause = suspend_screen;
    a->callbacks->onWindowFocusChanged = focus;
    a->callbacks->onSaveInstanceState = save;
    a->callbacks->onDestroy = destroy;
    return;
reject:
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    LOG("startup rejected stage=%s", stage);
    ANativeActivity_finish(a);
}
