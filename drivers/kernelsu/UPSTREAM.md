# SukiSU-Nova 上游移植说明

本目录 `drivers/kernelsu/` 是 [SukiSU-Nova](https://github.com/SukiSU-Nova/SukiSU-Nova) 的 `kernel/` 目录**内建（built-in）**移植到 Linux 4.19 非 GKI 内核的版本。

它不是上游完整拷贝，也不是 submodule/subtree。除本文列出的条目外，本地文件与上游基线下述 commit 的内容**逐字节一致**，因此可以直接用 diff 判断上游更新。

## 基线

| 项 | 值 |
| --- | --- |
| 上游仓库 | https://github.com/SukiSU-Nova/SukiSU-Nova |
| 基线 commit | `1439545f12bffe0263690ba862139b70ee5f20cf` |
| 基线日期 | 2026-11-17 |
| 目录映射 | 上游 `kernel/` → 本目录 |
| uapi | 上游 `kernel/include/uapi` 是指向仓库根 `uapi/` 的符号链接；本仓库复制为实体目录，内容逐字节一致 |
| 许可证 | GPL-2.0，与内核一致；公开 fork 即满足源码提供义务 |

## 规模

上游 `kernel/` 共 187 个文件，其中 4 个是开发辅助文件（`.clangd.example` 与 `.vscode/` 下 3 个），本地未同步。其余 183 个文件中：

| 类别 | 数量 |
| --- | --- |
| 与上游逐字节一致 | 165 |
| 有改动（见下表） | 18 |
| 本地新增源文件 | 2 |
| 本地新增文档（本文） | 1 |

与上游净差异约 590 行。

## 新增文件（2）

| 文件 | 作用 |
| --- | --- |
| `infra/compat_mount.c` | 4.19 回填 `path_mount()` / `path_umount()`（5.9+ 才有）。内部走 `d_path()` + `set_fs(KERNEL_DS)` + `ksys_mount()` / `ksys_umount()` |
| `selinux/ksu_selinux_419.h` | SELinux 兼容层：`selinux_policy` → `selinux_ss`、`ksu_policy_mutex`、`ksu_live_policy()`、`ksu_install_policy()` |

## 修改文件（18）

### A. 缺失 API 或结构回填

| 文件 | 4.19 缺什么 | 处理方式 |
| --- | --- | --- |
| `Kbuild` | — | 加入 `infra/compat_mount.o`；末尾追加 `-Wno-error` |
| `core/init.c` | `MODULE_IMPORT_NS` 仅 5.4+ | `#else` 改为 `#elif >= 5.4`，4.19 跳过 |
| `infra/file_wrapper.c` | `iopoll`(5.1+)、`remap_file_range`(4.20+)、`anon_inode_mnt` / `alloc_anon_inode` 未导出 | 前两者按版本裁剪；后者改用 `anon_inode_getfile()`，`ksu_file_wrapper_init()` 中缓存 `anon_inode_mnt` 的代码以 `#if 0` 关闭 |
| `infra/seccomp_cache.c` | per-filter action cache 5.9+ | 整段 `>= 5.9` 守卫；4.19 提供空实现，且不重定义 `struct seccomp_filter` |
| `infra/su_mount_ns.c` | `uapi/linux/mount.h` 5.9+ | 4.19 的 `MS_*` 由 `linux/fs.h` 提供，直接跳过该 include |
| `policy/app_profile.c` | `seccomp.filter_count`、`seccomp_filter_release` 5.9+ | 加版本守卫；4.19 走 `__put_seccomp_filter()` 完成引用计数回收 |
| `policy/allowlist.c` | `task_work_add()` 第三参在 5.8 前是 `bool` | 定义 `TWA_RESUME` 兼容宏 |
| `supercall/supercall.c` | 同上 | 同上 |
| `extension/cpu_spoof.c` | `clocksource.vdso_clock_mode` 5.2+ | `>= 5.2` 守卫 |
| `sulog/event.c` | `linux/minmax.h` 5.4+ | `>= 5.4` 守卫 |
| `supercall/dispatch.c` | 头文件间接依赖 | 补 `sched/signal.h`、`init_task.h`、`version.h` |
| `hook/arm64/patch_memory.c` | `aarch64_insn_patch_text_nosync()` 对 `_etext` 以外地址走 `vmalloc_to_page()` 触发 `BUG_ON(!page)` | 自写写入路径：`__pa_symbol()` + `FIX_TEXT_POKE0` + `set_fixmap_offset()` + `__flush_icache_range()`，可覆盖 `.text` 与相邻 `.rodata` |
| `hook/arm64/syscall_hook.c` | — | 写入后回读校验；dispatcher 未落地时 `ksu_dispatcher_nr = -1` 并不再重定向（失败仅表现为无 root，不会 panic） |

### B. SELinux 结构差异（4.19 vs 5.5+）

| 文件 | 差异 |
| --- | --- |
| `selinux/sepolicy.c` | `avtab` 的 htable 走 `flex_array_get_ptr/put_ptr`；`add_filename_trans` 按 4.19 的 `struct filename_trans` 重写；`add_type` 重建 `type_attr_map_array` / `type_val_to_struct_array` / `sym_val_to_name[SYM_TYPES]`；新增 `ksu_load_sepolicy_419()`（`policydb_write` → `security_load_policy`） |
| `selinux/rules.c` | `DEFINE_MUTEX(ksu_policy_mutex)` 替代 5.5+ 的 `policy_mutex`；`ksu_live_policy()` 取 `selinux_state.ss`；安装策略时只调 `security_load_policy()`，**绝不销毁 live 的 `selinux_state.ss`** |
| `feature/selinux_hide.c` | 顶部兼容宏：`status_lock` / `status_page` 内联在 `selinux_ss`、`hashtab_search()` 替代 `symtab_search()`、`sidtab_search()` + `context_struct_to_string()` 替代 5.2+ 接口 |

### C. 事件回调差异

| 文件 | 差异 |
| --- | --- |
| `manager/pkg_observer.c` | 4.19 的 `fsnotify_ops` 只有 `handle_event`（没有 `handle_inode_event`，文件名是 `unsigned char *`、无 `dir` / `qstr`）。新增 `ksu_handle_event_419()`，按 `packages.list` 文件名触发 `ksu_defer_track_throne()` |

## 同步上游的流程

**禁止整目录覆盖**，否则 4.19 兼容改动会被冲掉。按以下步骤：

1. 克隆上游到**家目录**（不要用 `/tmp`，WSL 实例回收时会被清空）：
   `git clone --depth 1 --filter=blob:none https://github.com/SukiSU-Nova/SukiSU-Nova ~/sukisu-up`
2. 对照基线：`diff -rq ~/sukisu-up/kernel drivers/kernelsu`，结果应恰为本文的 18 改 + 2 增 + 本文档（另加本文末尾列出的未同步文件）
3. 更新到新版本时，对每个差异文件做三方比对：
   `diff3 -m 本地文件 旧上游文件 新上游文件`
   清单外的文件可直接 `cp` 覆盖；清单内的文件只合入上游的新增逻辑，保留 5.x 兼容段与 4.19 分支
4. 编译验证：`drivers/kernelsu` 全部目标对象必须编过，链接不得出现 undefined symbol
5. 真机验证：刷入后确认 `sys.boot_completed=1`、管理器显示内置模式
6. 更新本文的基线 commit 与日期

### 为什么不使用 submodule 或 subtree

| 方案 | 不采用的原因 |
| --- | --- |
| submodule | 需要改动文件内容，submodule 是只读引用，无法承载 4.19 兼容补丁 |
| subtree | 18 个被改文件里有多个是上游高频变动区（`sepolicy.c`、`rules.c`、`file_wrapper.c`），每次 merge 必然冲突，且冲突解决结果不可复用 |

「固定上游基线 + 显式差异清单」是唯一能同时做到「可追溯」与「可增量合并」的形式。

## 未同步的上游文件

| 文件 | 原因 |
| --- | --- |
| `.clangd.example` | 开发辅助配置，仓库 `.gitignore` 的 `.*` 规则忽略，不影响构建 |
| `.vscode/` | 同上 |

## 已知限制

- 4.19 无 per-filter seccomp action cache，`ksu_seccomp_allow_cache()` 为空操作，功能不受影响，仅 seccomp 规则较多时略慢。
- `CONFIG_KSU` 依赖 `KPROBES` 与 `EXT4_FS`，本内核以 `CONFIG_KSU=y` 内建编译，无模块加载。
