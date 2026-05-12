#ifndef KPMC_JVM_H
#define KPMC_JVM_H

#include "common.h"

JavaVM *kpmc_find_created_jvm(void);
void kpmc_set_java_vm(JavaVM *vm);
JavaVM *kpmc_get_java_vm(void);
JNIEnv *kpmc_attach_current_thread(JavaVM *vm, int *did_attach);
jvmtiEnv *kpmc_get_jvmti(JavaVM *vm);
jclass kpmc_find_loaded_class_by_signature(JNIEnv *env, JavaVM *vm, const char *target_sig);
void kpmc_jvmti_deallocate(jvmtiEnv *jvmti, void *ptr);
void kpmc_jni_probe(JNIEnv *env);

#endif
