// 4.19 内核缺少 path_mount() / path_umount()（5.9 才引入）。
// 用 d_path + set_fs(KERNEL_DS) + ksys_mount/ksys_umount 给出等价实现，
// 这样 su_mount_ns.c 与 kernel_umount.c 的 extern 声明无需改动。
#include <linux/version.h>

#if LINUX_VERSION_CODE < KERNEL_VERSION(5, 9, 0)

#include <linux/dcache.h>
#include <linux/err.h>
#include <linux/fs.h>
#include <linux/mount.h>
#include <linux/namei.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/syscalls.h>
#include <linux/uaccess.h>

static char *ksu419_path_str(const struct path *path, char *buf, size_t len, int *err)
{
    char *p = d_path(path, buf, len);

    if (IS_ERR(p)) {
        *err = (int)PTR_ERR(p);
        return NULL;
    }
    *err = 0;
    return p;
}

int path_mount(const char *dev_name, struct path *path, const char *type_page,
               unsigned long flags, void *data_page)
{
    char *buf, *dir;
    mm_segment_t old_fs;
    int err, ret;

    buf = (char *)__get_free_page(GFP_KERNEL);
    if (!buf)
        return -ENOMEM;

    dir = ksu419_path_str(path, buf, PAGE_SIZE, &err);
    if (!dir) {
        free_page((unsigned long)buf);
        return err;
    }

    old_fs = get_fs();
    set_fs(KERNEL_DS);
    ret = ksys_mount((char __user *)dev_name, dir, (char __user *)type_page,
                     flags, (void __user *)data_page);
    set_fs(old_fs);

    free_page((unsigned long)buf);
    return ret;
}

int path_umount(struct path *path, int flags)
{
    char *buf, *name;
    mm_segment_t old_fs;
    int err, ret;

    if (!may_umount(path->mnt))
        return -EBUSY;

    buf = (char *)__get_free_page(GFP_KERNEL);
    if (!buf)
        return -ENOMEM;

    name = ksu419_path_str(path, buf, PAGE_SIZE, &err);
    if (!name) {
        free_page((unsigned long)buf);
        return err;
    }

    old_fs = get_fs();
    set_fs(KERNEL_DS);
    ret = ksys_umount(name, flags);
    set_fs(old_fs);

    free_page((unsigned long)buf);
    return ret;
}

#endif /* LINUX_VERSION_CODE < 5.9 */
