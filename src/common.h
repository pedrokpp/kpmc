#ifndef KPMC_COMMON_H
#define KPMC_COMMON_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <jni.h>
#include <jvmti.h>
#include <stddef.h>

#define KPMC_MAX_CLASS_NAME 256
#define KPMC_MAX_TITLE 512
#define KPMC_MAX_SIG 384
#define KPMC_MAX_REASON 768
#define KPMC_TOP_CANDIDATES 12

#define KPMC_ACC_PUBLIC 0x0001
#define KPMC_ACC_PRIVATE 0x0002
#define KPMC_ACC_PROTECTED 0x0004
#define KPMC_ACC_STATIC 0x0008
#define KPMC_ACC_FINAL 0x0010
#define KPMC_ACC_VOLATILE 0x0040
#define KPMC_ACC_TRANSIENT 0x0080
#define KPMC_ACC_NATIVE 0x0100
#define KPMC_ACC_INTERFACE 0x0200
#define KPMC_ACC_ABSTRACT 0x0400

#endif
