#ifndef __KSU_SELINUX_419_H
#define __KSU_SELINUX_419_H

#include <linux/mutex.h>
#include <linux/version.h>

/*
 * 4.19 没有 5.5 引入的 struct selinux_policy 间接层：
 * policydb / sidtab / latest_granting 全部内联在 struct selinux_ss 里，
 * 且字段名与 5.x 的 selinux_policy 完全对应，因此直接把 struct 名别名过去。
 * 代价：不能再做 "rcu 指针交换 + 释放旧策略"，装载必须走 security_load_policy()。
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(5, 5, 0)

#include "ss/services.h"

#define selinux_policy selinux_ss

extern struct mutex ksu_policy_mutex;
#define KSU_POLICY_MUTEX ksu_policy_mutex

static inline struct selinux_policy *ksu_live_policy(void)
{
    return selinux_state.ss;
}

int ksu_load_sepolicy_419(struct selinux_policy *pol);

#define ksu_install_policy(pol)                       \
    do {                                              \
        u32 __seq = (pol)->latest_granting;           \
        (void)ksu_load_sepolicy_419(pol);             \
        ksu_destroy_sepolicy(pol);                    \
        reset_avc_cache(selinux_state.ss->latest_granting); \
        (void)__seq;                                  \
    } while (0)

#else

#define KSU_POLICY_MUTEX selinux_state.policy_mutex

static inline struct selinux_policy *ksu_live_policy(void)
{
    return rcu_dereference(selinux_state.policy);
}

#endif /* LINUX_VERSION_CODE < 5.5 */

#endif /* __KSU_SELINUX_419_H */
