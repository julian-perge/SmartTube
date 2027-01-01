#include <android/window.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "module.h"

typedef struct w2c_env {
    w2c_media runtime;
    struct android_app *app;
    JNIEnv *env;
    jobject holder;
    void (*destroy)(ANativeActivity *);
    jobject player, extractor, info, buffers, format;
    jmethodID release_codec, release_extractor;
    jmethodID discard_output, timed_output;
    int frame, broken;
    int output_index, playing, eos, submitted;
    int output_eos, ended, active, queued_exact;
    int64_t target, position, pts;
    int64_t previous_position, queued_ns;
    int64_t anchor_us, anchor_ns;
    FILE *output;
    int32_t previous, state;
    int64_t saved;
} Host;

#define TRACE_TAG "Media28"
#define trace(...) do { __android_log_print(ANDROID_LOG_INFO, TRACE_TAG, __VA_ARGS__); if (h->output) { fprintf(h->output, __VA_ARGS__); fputc(10, h->output); fflush(h->output); } } while (0)

void w2c_env_report(Host *h, u32 offset, u32 length) {
    wasm_rt_memory_t *memory = w2c_media_memory(&h->runtime);
    if ((uint64_t)offset + length <= memory->size && length <= 4096)
        trace("%.*s", (int)length, (char *)memory->data + offset);
}

static int failed(Host *h, int line) {
    JNIEnv *e = h->env;
    if (!(*e)->ExceptionCheck(e)) return 0;
    (*e)->ExceptionDescribe(e);
    (*e)->ExceptionClear(e);
    trace("exception at %d", line);
    return 1;
}

#define require(value) do { if (!(value)) { failed(h, __LINE__); trace("failed at %d", __LINE__); return 0; } } while (0)
#define checked(call) ({ __auto_type result_ = (call); require(!failed(h, __LINE__)); result_; })
#define ref(call) ({ __auto_type ref_ = checked(call); require(ref_); ref_; })
#define method(obj,name,sig) ref((*e)->GetMethodID(e, ref((*e)->GetObjectClass(e,obj)), name, sig))
#define V(o,n,s,...) do { (*e)->CallVoidMethod(e,o,method(o,n,s), ##__VA_ARGS__); require(!failed(h, __LINE__)); } while (0)
#define O(o,n,s,...) ref((*e)->CallObjectMethod(e,o,method(o,n,s), ##__VA_ARGS__))
#define I(o,n,s,...) checked((*e)->CallIntMethod(e,o,method(o,n,s), ##__VA_ARGS__))
#define J(o,n,s,...) checked((*e)->CallLongMethod(e,o,method(o,n,s), ##__VA_ARGS__))
#define construct(cls,s,...) ref((*e)->NewObject(e,cls,ref((*e)->GetMethodID(e,cls,"<init>",s)), ##__VA_ARGS__))

void platform_create(ANativeActivity *, void *, size_t);

static int install_surface(Host *h, jobject a) {
    JNIEnv *e = h->env;
    jobject window = O(a,"getWindow","()Landroid/view/Window;");
    V(window,"takeSurface","(Landroid/view/SurfaceHolder$Callback2;)V",NULL);
    jclass cls = ref((*e)->FindClass(e,"android/view/SurfaceView"));
    jobject view = construct(cls,"(Landroid/content/Context;)V",a);
    jobject holder = O(view,"getHolder","()Landroid/view/SurfaceHolder;");
    h->holder = ref((*e)->NewGlobalRef(e,holder));
    V(holder,"addCallback","(Landroid/view/SurfaceHolder$Callback;)V",a);
    V(a,"setContentView","(Landroid/view/View;)V",view);
    return 1;
}

static FILE *open_trace(ANativeActivity *activity) {
    if (!activity->internalDataPath) return NULL;
    int directory = open(activity->internalDataPath, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0) return NULL;
    int fd = openat(directory, "trace", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    close(directory);
    if (fd < 0) return NULL;
    FILE *output = fdopen(fd, "w");
    if (!output) close(fd);
    return output;
}

static void close_host(ANativeActivity *activity, Host *h) {
    if (h->holder) (*activity->env)->DeleteGlobalRef(activity->env,h->holder);
    if (h->output) fclose(h->output);
    free(h);
}

static void destroy_activity(ANativeActivity *activity) {
    struct android_app *app = activity->instance;
    Host *h = app->userData;
    h->destroy(activity);
    activity->instance = NULL;
    *activity->callbacks = (ANativeActivityCallbacks){0};
    close_host(activity,h);
}

void ANativeActivity_onCreate(ANativeActivity *activity, void *saved, size_t size) {
    Host *h = calloc(1,sizeof(*h));
    if (!h) {
        __android_log_print(ANDROID_LOG_ERROR,TRACE_TAG,"trial_failed allocation");
        ANativeActivity_finish(activity);
        return;
    }
    h->env = activity->env;
    h->output = open_trace(activity);
    if (!h->output || !install_surface(h,activity->clazz)) {
        trace("trial_failed setup");
        close_host(activity,h);
        ANativeActivity_finish(activity);
        return;
    }
    platform_create(activity,saved,size);
    struct android_app *app = activity->instance;
    if (!app) {
        trace("trial_failed native glue");
        *activity->callbacks = (ANativeActivityCallbacks){0};
        close_host(activity,h);
        ANativeActivity_finish(activity);
        return;
    }
    h->app = app;
    h->destroy = activity->callbacks->onDestroy;
    activity->callbacks->onDestroy = destroy_activity;
    h->env = NULL;
    pthread_mutex_lock(&app->mutex);
    app->userData = h;
    pthread_cond_broadcast(&app->cond);
    pthread_mutex_unlock(&app->mutex);
}

static int set_source(Host *h, jobject asset) {
    JNIEnv *e = h->env;
    jobject fd = O(asset,"getFileDescriptor","()Ljava/io/FileDescriptor;");
    jlong offset = J(asset,"getStartOffset","()J");
    jlong bytes = J(asset,"getLength","()J");
    require(bytes > 0);
    trace("asset offset=%lld bytes=%lld", (long long)offset, (long long)bytes);
    V(h->extractor,"setDataSource","(Ljava/io/FileDescriptor;JJ)V",fd,offset,bytes);
    return 1;
}

static int prepare(Host *h) {
    JNIEnv *e = h->env;
    require(h->app->window && !h->frame);
    require((*e)->PushLocalFrame(e,64) == 0);
    h->frame = 1;
    jobject activity = h->app->activity->clazz;
    jobject surface = O(h->holder,"getSurface","()Landroid/view/Surface;");
    jclass cls = ref((*e)->FindClass(e,"android/media/MediaExtractor"));
    h->release_extractor = ref((*e)->GetMethodID(e,cls,"release","()V"));
    h->extractor = construct(cls,"()V");
    jobject p = h->extractor;
    jobject assets = O(activity,"getAssets","()Landroid/content/res/AssetManager;");
    jstring file = ref((*e)->NewStringUTF(e,"silent100seconds.mp4"));
    jclass afd = ref((*e)->FindClass(e,"android/content/res/AssetFileDescriptor"));
    jmethodID close = ref((*e)->GetMethodID(e,afd,"close","()V"));
    jobject asset = O(assets,"openFd","(Ljava/lang/String;)Landroid/content/res/AssetFileDescriptor;",file);
    int ready = set_source(h,asset);
    (*e)->CallVoidMethod(e,asset,close);
    require(!failed(h,__LINE__) && ready);
    require(I(p,"getTrackCount","()I") == 1);
    h->format = O(p,"getTrackFormat","(I)Landroid/media/MediaFormat;",0);
    jstring key = ref((*e)->NewStringUTF(e,"mime"));
    jobject mime = O(h->format,"getString","(Ljava/lang/String;)Ljava/lang/String;",key);
    V(p,"selectTrack","(I)V",0);
    cls = ref((*e)->FindClass(e,"android/media/MediaCodec"));
    h->release_codec = ref((*e)->GetMethodID(e,cls,"release","()V"));
    h->discard_output = ref((*e)->GetMethodID(e,cls,"releaseOutputBuffer","(IZ)V"));
    h->timed_output = ref((*e)->GetMethodID(e,cls,"releaseOutputBuffer","(IJ)V"));
    jmethodID create = ref((*e)->GetStaticMethodID(e,cls,"createDecoderByType","(Ljava/lang/String;)Landroid/media/MediaCodec;"));
    h->player = ref((*e)->CallStaticObjectMethod(e,cls,create,mime));
    V(h->player,"configure","(Landroid/media/MediaFormat;Landroid/view/Surface;Landroid/media/MediaCrypto;I)V",h->format,surface,NULL,0);
    V(h->player,"start","()V");
    h->buffers = O(h->player,"getInputBuffers","()[Ljava/nio/ByteBuffer;");
    cls = ref((*e)->FindClass(e,"android/media/MediaCodec$BufferInfo"));
    h->info = construct(cls,"()V");
    h->output_eos = 0;
    h->queued_exact = 0;
    h->eos = h->submitted = h->playing = 0;
    h->position = h->previous_position = h->queued_ns = 0;
    h->target = -1;
    h->output_index = -1;
    h->anchor_ns = 0;
    return 1;
}

static int release(Host *h) {
    JNIEnv *e = h->env;
    int ok = 1;
    if (h->player) {
        (*e)->CallVoidMethod(e,h->player,h->release_codec);
        if (failed(h,__LINE__)) ok = 0;
    }
    if (h->extractor) {
        (*e)->CallVoidMethod(e,h->extractor,h->release_extractor);
        if (failed(h,__LINE__)) ok = 0;
    }
    if (h->frame) (*e)->PopLocalFrame(e,NULL);
    h->frame = 0;
    h->player = h->extractor = h->info = h->buffers = h->format = NULL;
    return ok;
}

static int pump(Host *h) {
    JNIEnv *e = h->env;
    if (h->output_index >= 0) return 1;
    jobject c = h->player, x = h->extractor;
    jint index = h->eos ? -1 : I(c,"dequeueInputBuffer","(J)I",(jlong)0);
    if (index >= 0) {
        jobject buf = ref((*e)->GetObjectArrayElement(e,h->buffers,index));
        (void)O(buf,"clear","()Ljava/nio/Buffer;");
        jint bytes = I(x,"readSampleData","(Ljava/nio/ByteBuffer;I)I",buf,0);
        jlong pts = J(x,"getSampleTime","()J");
        h->eos = bytes < 0;
        V(c,"queueInputBuffer","(IIIJI)V",index,0,h->eos ? 0 : bytes,h->eos ? (jlong)0 : pts,h->eos ? 4 : 0);
        h->submitted = 1;
        if (!h->eos) (void)checked((*e)->CallBooleanMethod(e,x,method(x,"advance","()Z")));
    }
    int out = I(c,"dequeueOutputBuffer","(Landroid/media/MediaCodec$BufferInfo;J)I",h->info,(jlong)0);
    h->pts = -1;
    if (out < 0) return 1;
    jclass info = ref((*e)->GetObjectClass(e,h->info));
    int flags = checked((*e)->GetIntField(e,h->info,ref((*e)->GetFieldID(e,info,"flags","I"))));
    h->output_index = out;
    h->output_eos = (flags & 4) != 0;
    int size = checked((*e)->GetIntField(e,h->info,ref((*e)->GetFieldID(e,info,"size","I"))));
    require(size >= 0);
    if (size == 0) {
        h->pts = -2;
        return 1;
    }
    h->pts = checked((*e)->GetLongField(e,h->info,ref((*e)->GetFieldID(e,info,"presentationTimeUs","J"))));
    require(h->pts >= 0);
    return 1;
}

static int64_t nano_time(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return (int64_t)now.tv_sec * INT64_C(1000000000) + now.tv_nsec;
}

static int operate(Host *h, u32 op, int64_t value, int64_t *result) {
    JNIEnv *e = h->env;
    jobject p = h->player;
    *result = 1;
    switch (op) {
    case 2: {
        jstring key = ref((*e)->NewStringUTF(e,"durationUs"));
        *result = J(h->format,"getLong","(Ljava/lang/String;)J",key) / 1000;
        break;
    }
    case 3: {
        require(value >= 0 && value <= INT64_MAX / 1000);
        require(!h->submitted);
        jlong target = value * 1000;
        V(h->extractor,"seekTo","(JI)V",target,0);
        jlong sync = J(h->extractor,"getSampleTime","()J");
        require(sync >= 0);
        trace("seek_us=%lld sync_us=%lld",(long long)target,(long long)sync);
        trace("trial=pending");
        h->target = target;
        h->eos = 0;
        h->anchor_ns = 0;
        break;
    }
    case 4: *result = value ? h->position : h->position / 1000; break;
    case 5: *result = h->ended ? -1 : h->playing; break;
    case 6: case 7:
        require(!h->ended);
        h->playing = op == 6;
        h->anchor_ns = 0;
        break;
    case 9:
        if (!pump(h)) return 0;
        *result = h->pts;
        break;
    case 10:
        require(h->output_index >= 0 && value >= 0);
        if (value) {
            *result = nano_time();
            require(*result > 0);
            (*e)->CallVoidMethod(e,p,h->timed_output,h->output_index,(jlong)value);
            require(!failed(h,__LINE__));
            h->previous_position = h->position;
            h->position = h->pts;
            h->queued_ns = value;
            h->queued_exact = h->target >= 0;
            h->target = -1;
        } else {
            (*e)->CallVoidMethod(e,p,h->discard_output,h->output_index,(jboolean)0);
            require(!failed(h,__LINE__));
        }
        h->output_index = -1;
        if (h->output_eos) {
            h->playing = 0;
            h->ended = 1;
            h->target = -1;
            trace("eos rendered=%d",value != 0);
        }
        break;
    case 11: *result = h->submitted; break;
    case 13:
        if (value >= 0) h->anchor_ns = value;
        *result = h->anchor_ns;
        break;
    case 14:
        if (value >= 0) h->anchor_us = value;
        *result = h->anchor_us;
        break;
    case 15: *result = nano_time(); break;
    case 16: *result = h->queued_ns; break;
    case 17: *result = h->previous_position; break;
    case 18: h->ended = 0; break;
    case 19: *result = h->output_eos; break;
    case 20: *result = h->queued_exact; break;
    default: return 0;
    }
    return 1;
}

u64 w2c_env_player(Host *h, u32 op, u64 value) {
    JNIEnv *e = h->env;
    if (h->broken) return op == 9 ? -1 : 0;
    if (op == 1) return h->app->window && h->player;
    int64_t result = 0;
    if (op == 0) {
        if (prepare(h)) return 1;
    } else if (op == 8) {
        if (release(h)) return 1;
    } else if (op != 12 && h->app->window && h->player) {
        if ((*e)->PushLocalFrame(e,32) == 0) {
            int ok = operate(h,op,(int64_t)value,&result);
            (*e)->PopLocalFrame(e,NULL);
            if (ok) return result;
        } else {
            failed(h,__LINE__);
        }
    }
    trace("trial_failed op=%u",op);
    h->broken = 1;
    release(h);
    return op == 9 ? -1 : 0;
}

static int32_t input(struct android_app *app, AInputEvent *event) {
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_KEY) return 0;
    Host *h = app->userData;
    if (h->broken || !h->active) return 0;
    int action = AKeyEvent_getAction(event);
    int code = AKeyEvent_getKeyCode(event);
    int previous = action == AKEY_EVENT_ACTION_DOWN && AKeyEvent_getRepeatCount(event) > 0
        ? AKEY_EVENT_ACTION_DOWN : h->previous;
    int result = w2c_media_key(&h->runtime, previous, action, code, h->state);
    h->state = result >> 1;
    h->previous = action;
    trace("finish code=%d action=%d consumed=%d", code, action, result & 1);
    return result & 1;
}

static void command(struct android_app *app, int32_t cmd) {
    Host *h = app->userData;
    trace("cmd=%d", cmd);
    if (h->broken) return;
    if (cmd == APP_CMD_PAUSE || cmd == APP_CMD_RESUME) {
        h->active = cmd == APP_CMD_RESUME;
        h->anchor_ns = 0;
        if (!h->active) h->previous = AKEY_EVENT_ACTION_UP;
    }
    if (cmd == APP_CMD_INIT_WINDOW) {
        if (app->window) ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON, 0);
        w2c_media_lifecycle(&h->runtime, 1, h->saved, h->playing, h->target);
    }
    if (cmd == APP_CMD_TERM_WINDOW && h->player)
        h->saved = w2c_media_lifecycle(&h->runtime, 0, h->saved, h->playing, h->target);
}

void android_main(struct android_app *app) {
    pthread_mutex_lock(&app->mutex);
    while (!app->userData) pthread_cond_wait(&app->cond,&app->mutex);
    Host *h = app->userData;
    pthread_mutex_unlock(&app->mutex);
    h->previous = AKEY_EVENT_ACTION_UP;
    h->saved = -1;
    JavaVM *vm = app->activity->vm;
    int attached = (*vm)->AttachCurrentThread(vm, &h->env, NULL) == JNI_OK;
    trace("open abi=%s ptr=%zu", ABI, sizeof(void *));
    wasm_rt_init();
    wasm2c_media_instantiate(&h->runtime, h);
    int verdict = w2c_media_replay(&h->runtime);
    trace("replay verdict=%d", verdict);
    if (!attached || verdict != 1) {
        trace("trial_failed attached=%d verdict=%d",attached,verdict);
        h->broken = 1;
        ANativeActivity_finish(app->activity);
    } else {
        trace("trial=pending");
        app->onAppCmd = command;
        app->onInputEvent = input;
    }
    while (!app->destroyRequested) {
        struct android_poll_source *source = NULL;
        int delay = -1;
        if (h->active && h->player && (int32_t)w2c_media_poll_delay(&h->runtime,h->playing,h->target,0) >= 0)
            delay = w2c_media_sample(&h->runtime,h->target);
        int poll = ALooper_pollOnce(delay, NULL, NULL, (void **)&source);
        if (poll >= 0 && source) source->process(app, source);
    }
    if (!release(h)) {
        trace("trial_failed cleanup");
        h->broken = 1;
    }
    wasm2c_media_free(&h->runtime);
    wasm_rt_free();
    if (attached) (*vm)->DetachCurrentThread(vm);
    trace("closed broken=%d",h->broken);
}
