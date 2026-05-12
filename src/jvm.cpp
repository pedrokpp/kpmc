#include "jvm.h"

#include "log.h"

#include <stdio.h>

typedef jint (JNICALL *JNI_GetCreatedJavaVMsFn)(JavaVM **vmBuf, jsize bufLen, jsize *nVMs);

static JavaVM *g_java_vm = NULL;

void kpmc_set_java_vm(JavaVM *vm) {
    g_java_vm = vm;
}

JavaVM *kpmc_get_java_vm(void) {
    return g_java_vm;
}

JavaVM *kpmc_find_created_jvm(void) {
    union {
        FARPROC proc;
        JNI_GetCreatedJavaVMsFn fn;
    } symbol;
    HMODULE jvm_module;
    JNI_GetCreatedJavaVMsFn get_created_java_vms;
    JavaVM *vm = NULL;
    jsize vm_count = 0;
    jint result;

    jvm_module = GetModuleHandleA("jvm.dll");
    if (!jvm_module) {
        kpmc_log("jvm.dll is not loaded in the current process");
        return NULL;
    }

    symbol.proc = GetProcAddress(jvm_module, "JNI_GetCreatedJavaVMs");
    get_created_java_vms = symbol.fn;
    if (!get_created_java_vms) {
        kpmc_log("JNI_GetCreatedJavaVMs was not found in jvm.dll");
        return NULL;
    }

    result = get_created_java_vms(&vm, 1, &vm_count);
    if (result != JNI_OK || vm_count < 1 || !vm) {
        kpmc_log("JNI_GetCreatedJavaVMs failed result=%d vm_count=%d", result, (int)vm_count);
        return NULL;
    }

    return vm;
}

JNIEnv *kpmc_attach_current_thread(JavaVM *vm, int *did_attach) {
    JNIEnv *env = NULL;
    jint result;

    if (did_attach) {
        *did_attach = 0;
    }

    if (!vm) {
        return NULL;
    }

    result = vm->GetEnv((void **)&env, JNI_VERSION_1_8);
    if (result == JNI_OK) {
        return env;
    }

    if (result != JNI_EDETACHED) {
        kpmc_log("GetEnv failed result=%d", result);
        return NULL;
    }

    result = vm->AttachCurrentThread((void **)&env, NULL);
    if (result != JNI_OK) {
        kpmc_log("AttachCurrentThread failed result=%d", result);
        return NULL;
    }

    if (did_attach) {
        *did_attach = 1;
    }

    return env;
}

jvmtiEnv *kpmc_get_jvmti(JavaVM *vm) {
    jvmtiEnv *jvmti = NULL;
    jint result;

    if (!vm) {
        return NULL;
    }

    result = vm->GetEnv((void **)&jvmti, JVMTI_VERSION_1_2);
    if (result == JNI_OK && jvmti) {
        return jvmti;
    }

    result = vm->GetEnv((void **)&jvmti, JVMTI_VERSION_1_1);
    if (result == JNI_OK && jvmti) {
        return jvmti;
    }

    result = vm->GetEnv((void **)&jvmti, JVMTI_VERSION_1_0);
    if (result != JNI_OK || !jvmti) {
        kpmc_log("JVMTI GetEnv failed result=%d", result);
        return NULL;
    }

    return jvmti;
}

jclass kpmc_find_loaded_class_by_signature(JNIEnv *env, JavaVM *vm, const char *target_sig) {
    jvmtiEnv *jvmti;
    jclass *classes = NULL;
    jint class_count = 0;
    jclass result = NULL;
    jvmtiError err;
    jint i;

    if (!env || !vm || !target_sig || target_sig[0] == '\0') {
        return NULL;
    }

    jvmti = kpmc_get_jvmti(vm);
    if (!jvmti) {
        return NULL;
    }

    err = jvmti->GetLoadedClasses(&class_count, &classes);
    if (err != JVMTI_ERROR_NONE) {
        kpmc_log("GetLoadedClasses failed while resolving %s err=%d", target_sig, err);
        return NULL;
    }

    for (i = 0; i < class_count; i++) {
        char *signature = NULL;
        char *generic = NULL;
        int matches;

        err = jvmti->GetClassSignature(classes[i], &signature, &generic);
        matches = err == JVMTI_ERROR_NONE && signature && strcmp(signature, target_sig) == 0;

        kpmc_jvmti_deallocate(jvmti, signature);
        kpmc_jvmti_deallocate(jvmti, generic);

        if (matches) {
            result = (jclass)env->NewLocalRef(classes[i]);
            break;
        }
    }

    kpmc_jvmti_deallocate(jvmti, classes);
    return result;
}

void kpmc_jvmti_deallocate(jvmtiEnv *jvmti, void *ptr) {
    if (jvmti && ptr) {
        jvmti->Deallocate((unsigned char *)ptr);
    }
}

void kpmc_jni_probe(JNIEnv *env) {
    jclass system_class;
    jmethodID current_time_millis;
    jlong now;

    if (!env) {
        return;
    }

    system_class = env->FindClass("java/lang/System");
    if (!system_class) {
        kpmc_log("FindClass(java/lang/System) failed");
        env->ExceptionClear();
        return;
    }

    current_time_millis = env->GetStaticMethodID(system_class, "currentTimeMillis", "()J");
    if (!current_time_millis) {
        kpmc_log("GetStaticMethodID(System.currentTimeMillis) failed");
        env->ExceptionClear();
        env->DeleteLocalRef(system_class);
        return;
    }

    now = env->CallStaticLongMethod(system_class, current_time_millis);
    if (env->ExceptionCheck()) {
        kpmc_log("CallStaticLongMethod(System.currentTimeMillis) raised an exception");
        env->ExceptionClear();
        env->DeleteLocalRef(system_class);
        return;
    }

    kpmc_log("JNI probe ok currentTimeMillis=%lld", (long long)now);
    env->DeleteLocalRef(system_class);
}
