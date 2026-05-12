#include "reach_module.h"

#include "jvm.h"
#include "log.h"

#include "imgui.h"

#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>

struct KpmcReachNames {
    const char *label;
    const char *minecraft_sig;
    const char *player_field;
    const char *player_sig;
    const char *world_field;
    const char *world_sig;
    const char *object_mouse_over_field;
    const char *moving_object_sig;
    const char *pointed_entity_field;
    const char *entity_sig;
    const char *controller_field;
    const char *controller_sig;
    const char *player_base_sig;
    const char *vec_sig;
    const char *aabb_sig;
    const char *get_position_eyes;
    const char *get_look;
    const char *loaded_entity_list_field;
    const char *add_vector;
    const char *vec_distance;
    const char *vec_x;
    const char *vec_y;
    const char *vec_z;
    const char *get_bounding_box;
    const char *can_be_collided;
    const char *aabb_expand;
    const char *aabb_is_vec_inside;
    const char *aabb_calculate_intercept;
    const char *hit_vec_field;
    const char *attack_entity;
    const char *swing_item;
};

static const KpmcReachNames KPMC_REACH_MCP_189 = {
    "mcp-1.8.9",
    "Lnet/minecraft/client/Minecraft;",
    "thePlayer",
    "Lnet/minecraft/client/entity/EntityPlayerSP;",
    "theWorld",
    "Lnet/minecraft/client/multiplayer/WorldClient;",
    "objectMouseOver",
    "Lnet/minecraft/util/MovingObjectPosition;",
    "pointedEntity",
    "Lnet/minecraft/entity/Entity;",
    "playerController",
    "Lnet/minecraft/client/multiplayer/PlayerControllerMP;",
    "Lnet/minecraft/entity/player/EntityPlayer;",
    "Lnet/minecraft/util/Vec3;",
    "Lnet/minecraft/util/AxisAlignedBB;",
    "getPositionEyes",
    "getLook",
    "loadedEntityList",
    "addVector",
    "distanceTo",
    "xCoord",
    "yCoord",
    "zCoord",
    "getEntityBoundingBox",
    "canBeCollidedWith",
    "expand",
    "isVecInside",
    "calculateIntercept",
    "hitVec",
    "attackEntity",
    "swingItem"
};

static const KpmcReachNames KPMC_REACH_OBF_189 = {
    "obf-1.8.9",
    "Lave;",
    "h",
    "Lbew;",
    "f",
    "Lbdb;",
    "s",
    "Lauh;",
    "i",
    "Lpk;",
    "c",
    "Lbda;",
    "Lwn;",
    "Laui;",
    "Laug;",
    "e",
    "f",
    "j",
    "b",
    "f",
    "a",
    "b",
    "c",
    "S",
    "ad",
    "b",
    "a",
    "a",
    "c",
    "a",
    "s"
};

KpmcReachModule::KpmcReachModule()
    : KpmcModule("Reach", KpmcModuleCategory::Combat),
      reach_(3.4f),
      failure_logged_(false),
      symbols_logged_(false),
      last_status_("idle"),
      last_minecraft_sig_(""),
      last_world_sig_(""),
      last_player_sig_(""),
      last_entity_sig_(""),
      last_entity_count_(0),
      last_candidate_count_(0),
      last_target_distance_(0.0f),
      last_had_target_(false),
      last_attack_attempted_(false),
      last_attack_success_(false),
      last_attack_tick_(0),
      last_attack_status_("idle") {
}

void KpmcReachModule::on_enable() {
    failure_logged_ = false;
    symbols_logged_ = false;
    mark_status("enabled");
    kpmc_log("reach enabled range=%.2f", reach_);
}

void KpmcReachModule::on_disable() {
    mark_status("disabled");
    kpmc_log("reach disabled");
}

void KpmcReachModule::on_tick() {
    JavaVM *vm = kpmc_get_java_vm();
    JNIEnv *env = nullptr;
    int did_attach = 0;

    if (!vm) {
        fail("no cached JavaVM");
        return;
    }

    env = kpmc_attach_current_thread(vm, &did_attach);
    if (!env) {
        fail("attach failed");
        return;
    }

    if (update_target(env, vm)) {
        failure_logged_ = false;
    } else if (!failure_logged_) {
        kpmc_log("reach update failed reason=%s", last_status_);
        failure_logged_ = true;
    }

    if (did_attach) {
        vm->DetachCurrentThread();
    }
}

void KpmcReachModule::on_imgui() {
    ImGui::SliderFloat("##reach-range", &reach_, 3.0f, 6.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::TextColored(ImVec4(0.58f, 0.54f, 0.68f, 1.00f), "Range");
}

void KpmcReachModule::append_debug_info(std::string &out) const {
    KpmcModule::append_debug_info(out);
    out += "range=" + std::to_string(reach_) + "\n";
    out += "status=" + std::string(last_status_) + "\n";
    out += "minecraft=" + std::string(last_minecraft_sig_[0] ? last_minecraft_sig_ : "unresolved") + "\n";
    out += "player=" + std::string(last_player_sig_[0] ? last_player_sig_ : "unresolved") + "\n";
    out += "world=" + std::string(last_world_sig_[0] ? last_world_sig_ : "unresolved") + "\n";
    out += "last_entity=" + std::string(last_entity_sig_[0] ? last_entity_sig_ : "none") + "\n";
    out += "entities=" + std::to_string(last_entity_count_) + "\n";
    out += "candidates=" + std::to_string(last_candidate_count_) + "\n";
    out += "target=" + std::string(last_had_target_ ? "true" : "false") + "\n";
    out += "target_distance=" + std::to_string(last_target_distance_) + "\n";
    out += "attack_attempted=" + std::string(last_attack_attempted_ ? "true" : "false") + "\n";
    out += "attack_success=" + std::string(last_attack_success_ ? "true" : "false") + "\n";
    out += "attack_status=" + std::string(last_attack_status_) + "\n";
    out += "last_attack_tick=" + std::to_string((unsigned long long)last_attack_tick_) + "\n";
    out += "symbols_logged=" + std::string(symbols_logged_ ? "true" : "false") + "\n";
    out += "failure_logged=" + std::string(failure_logged_ ? "true" : "false") + "\n";
    out += "write_path=objectMouseOver+pointedEntity at wglSwapBuffers, direct PlayerControllerMP.attackEntity on LButton\n";
}

bool KpmcReachModule::update_target(JNIEnv *env, JavaVM *vm) {
    const KpmcReachNames *names = &KPMC_REACH_MCP_189;
    jclass minecraft_class = nullptr;
    jobject minecraft = nullptr;
    jfieldID player_field = nullptr;
    jfieldID world_field = nullptr;
    jfieldID object_mouse_over_field = nullptr;
    jfieldID pointed_entity_field = nullptr;
    jobject player = nullptr;
    jobject world = nullptr;
    jobject current_hit = nullptr;
    jobject current_hit_vec = nullptr;
    jclass player_class = nullptr;
    jclass world_class = nullptr;
    jclass vec_class = nullptr;
    jclass list_class = nullptr;
    jclass entity_class = nullptr;
    jclass aabb_class = nullptr;
    jclass moving_object_class = nullptr;
    jmethodID get_position_eyes = nullptr;
    jmethodID get_look = nullptr;
    jmethodID add_vector = nullptr;
    jmethodID list_size = nullptr;
    jmethodID list_get = nullptr;
    jmethodID get_bounding_box = nullptr;
    jmethodID can_be_collided = nullptr;
    jmethodID expand = nullptr;
    jmethodID is_vec_inside = nullptr;
    jmethodID calculate_intercept = nullptr;
    jmethodID moving_object_ctor = nullptr;
    jfieldID loaded_entity_list_field = nullptr;
    jfieldID hit_vec_field = nullptr;
    jobject eyes = nullptr;
    jobject look = nullptr;
    jobject end = nullptr;
    jobject entities = nullptr;
    jobject best_entity = nullptr;
    jobject best_hit_vec = nullptr;
    double max_distance = (double)reach_;
    double best_distance = (double)reach_;
    jint entity_count = 0;
    int candidate_count = 0;
    bool ok = false;

    last_entity_count_ = 0;
    last_candidate_count_ = 0;
    last_target_distance_ = 0.0f;
    last_had_target_ = false;
    last_attack_attempted_ = false;
    last_attack_success_ = false;
    snprintf(last_attack_status_, sizeof(last_attack_status_), "%s", "no target/click");
    last_entity_sig_[0] = '\0';

    minecraft_class = kpmc_find_loaded_class_by_signature(env, vm, names->minecraft_sig);
    if (!minecraft_class) {
        names = &KPMC_REACH_OBF_189;
        minecraft_class = kpmc_find_loaded_class_by_signature(env, vm, names->minecraft_sig);
    }
    if (!minecraft_class) {
        fail("minecraft class not found: mcp or obf 1.8.9");
        goto cleanup;
    }
    snprintf(last_minecraft_sig_, sizeof(last_minecraft_sig_), "%s (%s)", names->minecraft_sig, names->label);

    minecraft = resolve_minecraft_instance(env, vm, minecraft_class, names->minecraft_sig);
    if (!minecraft) {
        fail("minecraft instance not found");
        goto cleanup;
    }

    player_field = env->GetFieldID(minecraft_class, names->player_field, names->player_sig);
    world_field = env->GetFieldID(minecraft_class, names->world_field, names->world_sig);
    object_mouse_over_field = env->GetFieldID(minecraft_class, names->object_mouse_over_field, names->moving_object_sig);
    pointed_entity_field = env->GetFieldID(minecraft_class, names->pointed_entity_field, names->entity_sig);
    if (env->ExceptionCheck() || !player_field || !world_field || !object_mouse_over_field || !pointed_entity_field) {
        env->ExceptionClear();
        fail("minecraft fields unresolved for selected reach profile");
        goto cleanup;
    }

    player = env->GetObjectField(minecraft, player_field);
    world = env->GetObjectField(minecraft, world_field);
    current_hit = env->GetObjectField(minecraft, object_mouse_over_field);
    if (env->ExceptionCheck() || !player || !world) {
        env->ExceptionClear();
        fail("minecraft player/world object is null");
        goto cleanup;
    }

    player_class = env->GetObjectClass(player);
    world_class = env->GetObjectClass(world);
    if (!player_class || !world_class) {
        fail("player/world class lookup failed");
        goto cleanup;
    }
    snprintf(last_player_sig_, sizeof(last_player_sig_), "%s", names->player_sig);
    snprintf(last_world_sig_, sizeof(last_world_sig_), "%s", names->world_sig);

    char player_vec_sig[128];
    snprintf(player_vec_sig, sizeof(player_vec_sig), "(F)%s", names->vec_sig);
    get_position_eyes = env->GetMethodID(player_class, names->get_position_eyes, player_vec_sig);
    get_look = env->GetMethodID(player_class, names->get_look, player_vec_sig);
    loaded_entity_list_field = env->GetFieldID(world_class, names->loaded_entity_list_field, "Ljava/util/List;");
    if (env->ExceptionCheck() || !get_position_eyes || !get_look || !loaded_entity_list_field) {
        env->ExceptionClear();
        fail("player/world methods unresolved for selected reach profile");
        goto cleanup;
    }

    eyes = env->CallObjectMethod(player, get_position_eyes, (jfloat)1.0f);
    look = env->CallObjectMethod(player, get_look, (jfloat)1.0f);
    entities = env->GetObjectField(world, loaded_entity_list_field);
    if (env->ExceptionCheck() || !eyes || !look || !entities) {
        env->ExceptionClear();
        fail("eyes/look/entities lookup failed");
        goto cleanup;
    }

    vec_class = env->GetObjectClass(eyes);
    char add_vector_sig[128];
    snprintf(add_vector_sig, sizeof(add_vector_sig), "(DDD)%s", names->vec_sig);
    add_vector = env->GetMethodID(vec_class, names->add_vector, add_vector_sig);
    if (env->ExceptionCheck() || !add_vector) {
        env->ExceptionClear();
        fail("vec3 method unresolved: addVector");
        goto cleanup;
    }

    end = env->CallObjectMethod(eyes,
                                add_vector,
                                vec3_double_field(env, look, names->vec_x) * reach_,
                                vec3_double_field(env, look, names->vec_y) * reach_,
                                vec3_double_field(env, look, names->vec_z) * reach_);
    if (env->ExceptionCheck() || !end) {
        env->ExceptionClear();
        fail("ray end vector calculation failed");
        goto cleanup;
    }

    (void)hit_vec_field;
    (void)current_hit_vec;
    (void)current_hit;

    list_class = env->FindClass("java/util/List");
    list_size = list_class ? env->GetMethodID(list_class, "size", "()I") : nullptr;
    list_get = list_class ? env->GetMethodID(list_class, "get", "(I)Ljava/lang/Object;") : nullptr;
    if (env->ExceptionCheck() || !list_class || !list_size || !list_get) {
        env->ExceptionClear();
        fail("java/util/List methods unresolved");
        goto cleanup;
    }

    entity_count = env->CallIntMethod(entities, list_size);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        fail("loadedEntityList.size failed");
        goto cleanup;
    }
    last_entity_count_ = (int)entity_count;

    for (jint i = 0; i < entity_count; i++) {
        jobject entity = env->CallObjectMethod(entities, list_get, i);
        jobject box = nullptr;
        jobject expanded_box = nullptr;
        jobject intercept = nullptr;
        jobject intercept_vec = nullptr;
        double distance = 0.0;
        bool candidate = false;

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }
        if (!entity || env->IsSameObject(entity, player)) {
            if (entity) {
                env->DeleteLocalRef(entity);
            }
            continue;
        }

        entity_class = env->GetObjectClass(entity);
        char bbox_sig[128];
        snprintf(bbox_sig, sizeof(bbox_sig), "()%s", names->aabb_sig);
        get_bounding_box = entity_class ? env->GetMethodID(entity_class, names->get_bounding_box, bbox_sig) : nullptr;
        if ((!get_bounding_box || env->ExceptionCheck()) && entity_class) {
            env->ExceptionClear();
            get_bounding_box = find_method_by_signature(env, vm, entity_class, bbox_sig, 0);
        }
        can_be_collided = entity_class ? env->GetMethodID(entity_class, names->can_be_collided, "()Z") : nullptr;
        if ((!can_be_collided || env->ExceptionCheck()) && entity_class) {
            env->ExceptionClear();
            can_be_collided = nullptr;
        }
        if (env->ExceptionCheck() || !entity_class || !get_bounding_box || (can_be_collided && !env->CallBooleanMethod(entity, can_be_collided))) {
            env->ExceptionClear();
            if (entity_class) {
                env->DeleteLocalRef(entity_class);
                entity_class = nullptr;
            }
            env->DeleteLocalRef(entity);
            continue;
        }
        snprintf(last_entity_sig_, sizeof(last_entity_sig_), "%s", names->entity_sig);

        box = env->CallObjectMethod(entity, get_bounding_box);
        aabb_class = box ? env->GetObjectClass(box) : nullptr;
        char expand_sig[128];
        char inside_sig[128];
        char intercept_sig[256];
        snprintf(expand_sig, sizeof(expand_sig), "(DDD)%s", names->aabb_sig);
        snprintf(inside_sig, sizeof(inside_sig), "(%s)Z", names->vec_sig);
        snprintf(intercept_sig, sizeof(intercept_sig), "(%s%s)%s", names->vec_sig, names->vec_sig, names->moving_object_sig);
        expand = aabb_class ? env->GetMethodID(aabb_class, names->aabb_expand, expand_sig) : nullptr;
        if ((!expand || env->ExceptionCheck()) && aabb_class) {
            env->ExceptionClear();
            expand = find_method_by_signature(env, vm, aabb_class, expand_sig, 0);
        }
        is_vec_inside = aabb_class ? env->GetMethodID(aabb_class, names->aabb_is_vec_inside, inside_sig) : nullptr;
        if ((!is_vec_inside || env->ExceptionCheck()) && aabb_class) {
            env->ExceptionClear();
            is_vec_inside = find_method_by_signature(env, vm, aabb_class, inside_sig, 0);
        }
        calculate_intercept = aabb_class ? env->GetMethodID(aabb_class,
                                                            names->aabb_calculate_intercept,
                                                            intercept_sig) : nullptr;
        if ((!calculate_intercept || env->ExceptionCheck()) && aabb_class) {
            env->ExceptionClear();
            calculate_intercept = find_method_by_signature(env, vm, aabb_class, intercept_sig, 0);
        }
        if (env->ExceptionCheck() || !box || !aabb_class || !expand || !is_vec_inside || !calculate_intercept) {
            env->ExceptionClear();
            goto loop_cleanup;
        }

        expanded_box = env->CallObjectMethod(box, expand, (jdouble)0.1, (jdouble)0.1, (jdouble)0.1);
        if (env->ExceptionCheck() || !expanded_box) {
            env->ExceptionClear();
            goto loop_cleanup;
        }

        if (env->CallBooleanMethod(expanded_box, is_vec_inside, eyes)) {
            candidate = true;
            distance = 0.0;
            intercept_vec = eyes;
        } else {
            intercept = env->CallObjectMethod(expanded_box, calculate_intercept, eyes, end);
            if (!env->ExceptionCheck() && intercept) {
                jclass intercept_class = env->GetObjectClass(intercept);
                jfieldID intercept_hit_vec_field = intercept_class ? env->GetFieldID(intercept_class, names->hit_vec_field, names->vec_sig) : nullptr;
                if (!env->ExceptionCheck() && intercept_hit_vec_field) {
                    intercept_vec = env->GetObjectField(intercept, intercept_hit_vec_field);
                    if (!env->ExceptionCheck() && intercept_vec) {
                        distance = vec3_distance(env, eyes, intercept_vec);
                        candidate = true;
                    }
                }
                env->ExceptionClear();
                if (intercept_class) {
                    env->DeleteLocalRef(intercept_class);
                }
            } else {
                env->ExceptionClear();
            }
        }

        if (candidate && distance <= max_distance) {
            candidate_count++;
        }

        if (candidate && distance <= max_distance && distance < best_distance) {
            if (best_entity) {
                env->DeleteLocalRef(best_entity);
            }
            if (best_hit_vec && !env->IsSameObject(best_hit_vec, eyes)) {
                env->DeleteLocalRef(best_hit_vec);
            }
            best_entity = env->NewLocalRef(entity);
            best_hit_vec = env->NewLocalRef(intercept_vec);
            best_distance = distance;
        }

loop_cleanup:
        if (intercept && intercept_vec && !env->IsSameObject(intercept_vec, eyes)) {
            env->DeleteLocalRef(intercept_vec);
        }
        if (intercept) {
            env->DeleteLocalRef(intercept);
        }
        if (expanded_box) {
            env->DeleteLocalRef(expanded_box);
        }
        if (aabb_class) {
            env->DeleteLocalRef(aabb_class);
            aabb_class = nullptr;
        }
        if (box) {
            env->DeleteLocalRef(box);
        }
        if (entity_class) {
            env->DeleteLocalRef(entity_class);
            entity_class = nullptr;
        }
        env->DeleteLocalRef(entity);
    }
    last_candidate_count_ = candidate_count;

    if (best_entity && best_hit_vec) {
        moving_object_class = kpmc_find_loaded_class_by_signature(env, vm, names->moving_object_sig);
        char moving_object_ctor_sig[128];
        snprintf(moving_object_ctor_sig, sizeof(moving_object_ctor_sig), "(%s%s)V", names->entity_sig, names->vec_sig);
        moving_object_ctor = moving_object_class ? env->GetMethodID(moving_object_class,
                                                                    "<init>",
                                                                    moving_object_ctor_sig) : nullptr;
        if (!env->ExceptionCheck() && moving_object_class && moving_object_ctor) {
            jobject new_hit = env->NewObject(moving_object_class, moving_object_ctor, best_entity, best_hit_vec);
            if (!env->ExceptionCheck() && new_hit) {
                env->SetObjectField(minecraft, object_mouse_over_field, new_hit);
                env->SetObjectField(minecraft, pointed_entity_field, best_entity);
                env->DeleteLocalRef(new_hit);
                ok = !env->ExceptionCheck();
                if (ok) {
                    last_had_target_ = true;
                    last_target_distance_ = (float)best_distance;
                    mark_status("target applied");
                    if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
                        last_attack_success_ = attack_target(env, names, minecraft, player, best_entity);
                    }
                    if (!symbols_logged_) {
                        kpmc_log("reach symbols resolved minecraft=%s player=%s world=%s entity=%s movingObject=%s",
                                 last_minecraft_sig_,
                                 last_player_sig_,
                                 last_world_sig_,
                                 last_entity_sig_[0] ? last_entity_sig_ : names->entity_sig,
                                 names->moving_object_sig);
                        symbols_logged_ = true;
                    }
                } else {
                    fail("set objectMouseOver/pointedEntity failed");
                }
            } else {
                env->ExceptionClear();
                fail("MovingObjectPosition new object failed");
            }
        } else {
            env->ExceptionClear();
            fail("MovingObjectPosition constructor unresolved");
        }
    } else {
        mark_status("ok no target");
        ok = true;
    }

cleanup:
    if (moving_object_class) env->DeleteLocalRef(moving_object_class);
    if (best_hit_vec && !env->IsSameObject(best_hit_vec, eyes)) env->DeleteLocalRef(best_hit_vec);
    if (best_entity) env->DeleteLocalRef(best_entity);
    if (list_class) env->DeleteLocalRef(list_class);
    if (current_hit_vec) env->DeleteLocalRef(current_hit_vec);
    if (entities) env->DeleteLocalRef(entities);
    if (end) env->DeleteLocalRef(end);
    if (look) env->DeleteLocalRef(look);
    if (eyes) env->DeleteLocalRef(eyes);
    if (vec_class) env->DeleteLocalRef(vec_class);
    if (world_class) env->DeleteLocalRef(world_class);
    if (player_class) env->DeleteLocalRef(player_class);
    if (current_hit) env->DeleteLocalRef(current_hit);
    if (world) env->DeleteLocalRef(world);
    if (player) env->DeleteLocalRef(player);
    if (minecraft) env->DeleteLocalRef(minecraft);
    if (minecraft_class) env->DeleteLocalRef(minecraft_class);
    return ok;
}

bool KpmcReachModule::attack_target(JNIEnv *env, const void *profile, jobject minecraft, jobject player, jobject target) {
    const KpmcReachNames *names = (const KpmcReachNames *)profile;
    jclass minecraft_class = nullptr;
    jclass controller_class = nullptr;
    jclass player_class = nullptr;
    jfieldID controller_field = nullptr;
    jobject controller = nullptr;
    jmethodID attack_entity = nullptr;
    jmethodID swing_item = nullptr;
    DWORD now = GetTickCount();
    bool ok = false;

    last_attack_attempted_ = true;

    if (now - last_attack_tick_ < 100) {
        snprintf(last_attack_status_, sizeof(last_attack_status_), "%s", "cooldown");
        return false;
    }

    if (!env || !minecraft || !player || !target) {
        snprintf(last_attack_status_, sizeof(last_attack_status_), "%s", "missing object");
        return false;
    }

    minecraft_class = env->GetObjectClass(minecraft);
    controller_field = minecraft_class ? env->GetFieldID(minecraft_class,
                                                         names->controller_field,
                                                         names->controller_sig) : nullptr;
    if (env->ExceptionCheck() || !controller_field) {
        env->ExceptionClear();
        snprintf(last_attack_status_, sizeof(last_attack_status_), "%s", "playerController field unresolved");
        goto cleanup;
    }

    controller = env->GetObjectField(minecraft, controller_field);
    controller_class = controller ? env->GetObjectClass(controller) : nullptr;
    char attack_sig[128];
    snprintf(attack_sig, sizeof(attack_sig), "(%s%s)V", names->player_base_sig, names->entity_sig);
    attack_entity = controller_class ? env->GetMethodID(controller_class,
                                                       names->attack_entity,
                                                       attack_sig) : nullptr;
    if ((!attack_entity || env->ExceptionCheck()) && controller_class) {
        env->ExceptionClear();
        attack_entity = find_method_by_signature(env, kpmc_get_java_vm(), controller_class, attack_sig, 0);
    }
    if (env->ExceptionCheck() || !controller || !controller_class || !attack_entity) {
        env->ExceptionClear();
        snprintf(last_attack_status_, sizeof(last_attack_status_), "%s", "attackEntity method unresolved");
        goto cleanup;
    }

    env->CallVoidMethod(controller, attack_entity, player, target);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        snprintf(last_attack_status_, sizeof(last_attack_status_), "%s", "attackEntity threw exception");
        goto cleanup;
    }

    player_class = env->GetObjectClass(player);
    swing_item = player_class ? env->GetMethodID(player_class, names->swing_item, "()V") : nullptr;
    if (!env->ExceptionCheck() && swing_item) {
        env->CallVoidMethod(player, swing_item);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    } else {
        env->ExceptionClear();
    }

    last_attack_tick_ = now;
    snprintf(last_attack_status_, sizeof(last_attack_status_), "%s", "attackEntity called");
    ok = true;

cleanup:
    if (player_class) env->DeleteLocalRef(player_class);
    if (controller_class) env->DeleteLocalRef(controller_class);
    if (controller) env->DeleteLocalRef(controller);
    if (minecraft_class) env->DeleteLocalRef(minecraft_class);
    return ok;
}

bool KpmcReachModule::fail(const char *reason) {
    snprintf(last_status_, sizeof(last_status_), "%s", reason ? reason : "unknown failure");
    return false;
}

void KpmcReachModule::mark_status(const char *status) {
    snprintf(last_status_, sizeof(last_status_), "%s", status ? status : "");
}

jmethodID KpmcReachModule::find_method_by_signature(JNIEnv *env, JavaVM *vm, jclass klass, const char *signature, int ordinal) {
    jvmtiEnv *jvmti = nullptr;
    jmethodID *methods = nullptr;
    jint method_count = 0;
    jmethodID result = nullptr;
    int seen = 0;

    if (!env || !vm || !klass || !signature) {
        return nullptr;
    }

    jvmti = kpmc_get_jvmti(vm);
    if (!jvmti) {
        return nullptr;
    }

    if (jvmti->GetClassMethods(klass, &method_count, &methods) != JVMTI_ERROR_NONE) {
        return nullptr;
    }

    for (jint i = 0; i < method_count; i++) {
        char *name = nullptr;
        char *sig = nullptr;
        char *generic = nullptr;

        if (jvmti->GetMethodName(methods[i], &name, &sig, &generic) == JVMTI_ERROR_NONE &&
            sig &&
            std::strcmp(sig, signature) == 0) {
            if (seen == ordinal) {
                result = methods[i];
            }
            seen++;
        }

        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, sig);
        kpmc_jvmti_deallocate(jvmti, generic);

        if (result) {
            break;
        }
    }

    kpmc_jvmti_deallocate(jvmti, methods);
    return result;
}

double KpmcReachModule::vec3_double_field(JNIEnv *env, jobject vec, const char *name) {
    jclass vec_class = nullptr;
    jfieldID field = nullptr;
    double value = 0.0;

    if (!env || !vec || !name) {
        return 0.0;
    }

    vec_class = env->GetObjectClass(vec);
    field = vec_class ? env->GetFieldID(vec_class, name, "D") : nullptr;
    if (!env->ExceptionCheck() && field) {
        value = env->GetDoubleField(vec, field);
    }
    env->ExceptionClear();
    if (vec_class) {
        env->DeleteLocalRef(vec_class);
    }
    return value;
}

double KpmcReachModule::vec3_distance(JNIEnv *env, jobject a, jobject b) {
    jclass vec_class = nullptr;
    jmethodID distance_to = nullptr;
    double distance = 0.0;

    if (!env || !a || !b) {
        return 0.0;
    }

    vec_class = env->GetObjectClass(a);
    distance_to = vec_class ? env->GetMethodID(vec_class, "distanceTo", "(Lnet/minecraft/util/Vec3;)D") : nullptr;
    if (!env->ExceptionCheck() && distance_to) {
        distance = env->CallDoubleMethod(a, distance_to, b);
    }
    if (env->ExceptionCheck() || !distance_to) {
        double ax;
        double ay;
        double az;
        double bx;
        double by;
        double bz;

        env->ExceptionClear();
        ax = vec3_double_field(env, a, "xCoord");
        ay = vec3_double_field(env, a, "yCoord");
        az = vec3_double_field(env, a, "zCoord");
        bx = vec3_double_field(env, b, "xCoord");
        by = vec3_double_field(env, b, "yCoord");
        bz = vec3_double_field(env, b, "zCoord");
        if (ax == 0.0 && ay == 0.0 && az == 0.0 && bx == 0.0 && by == 0.0 && bz == 0.0) {
            ax = vec3_double_field(env, a, "a");
            ay = vec3_double_field(env, a, "b");
            az = vec3_double_field(env, a, "c");
            bx = vec3_double_field(env, b, "a");
            by = vec3_double_field(env, b, "b");
            bz = vec3_double_field(env, b, "c");
        }
        distance = std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by) + (az - bz) * (az - bz));
    }
    env->ExceptionClear();
    if (vec_class) {
        env->DeleteLocalRef(vec_class);
    }
    return distance;
}

jobject KpmcReachModule::resolve_minecraft_instance(JNIEnv *env, JavaVM *vm, jclass minecraft_class, const char *minecraft_sig) {
    static const char *method_names[] = {"getMinecraft", "getInstance", "method_1551", nullptr};
    jvmtiEnv *jvmti;
    jfieldID *fields = nullptr;
    jint field_count = 0;
    jvmtiError err;
    char method_sig[KPMC_MAX_SIG + 4];
    jint i;

    if (!env || !vm || !minecraft_class || !minecraft_sig || minecraft_sig[0] == '\0') {
        return nullptr;
    }

    snprintf(method_sig, sizeof(method_sig), "()%s", minecraft_sig);

    for (i = 0; method_names[i]; i++) {
        jmethodID method = env->GetStaticMethodID(minecraft_class, method_names[i], method_sig);
        jobject instance;

        if (!method || env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }

        instance = env->CallStaticObjectMethod(minecraft_class, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }
        if (instance) {
            return instance;
        }
    }

    jvmti = kpmc_get_jvmti(vm);
    if (!jvmti) {
        return nullptr;
    }

    err = jvmti->GetClassFields(minecraft_class, &field_count, &fields);
    if (err != JVMTI_ERROR_NONE) {
        return nullptr;
    }

    for (i = 0; i < field_count; i++) {
        char *name = nullptr;
        char *signature = nullptr;
        char *generic = nullptr;
        jint modifiers = 0;
        jobject instance = nullptr;

        err = jvmti->GetFieldName(minecraft_class, fields[i], &name, &signature, &generic);
        if (err == JVMTI_ERROR_NONE &&
            signature &&
            std::strcmp(signature, minecraft_sig) == 0 &&
            jvmti->GetFieldModifiers(minecraft_class, fields[i], &modifiers) == JVMTI_ERROR_NONE &&
            (modifiers & KPMC_ACC_STATIC) != 0) {
            instance = env->GetStaticObjectField(minecraft_class, fields[i]);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                instance = nullptr;
            }
        }

        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, signature);
        kpmc_jvmti_deallocate(jvmti, generic);

        if (instance) {
            kpmc_jvmti_deallocate(jvmti, fields);
            return instance;
        }
    }

    kpmc_jvmti_deallocate(jvmti, fields);
    return nullptr;
}
