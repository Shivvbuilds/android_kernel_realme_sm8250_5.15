// SPDX-License-Identifier: GPL-2.0-only
/*
 * Deferred initramfs module loader for spartan (RMX3371 / SM8250).
 *
 * Buffers modules listed in /late/modules.list before switch_root wipes the
 * initramfs, then loads them in-kernel once /vendor/firmware_mnt is mounted.
 * Avoids early MHI firmware timeouts for qca_cld3_wlan.ko with zero /vendor edits.
 */

#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/initrd.h>
#include <linux/kernel.h>
#include <linux/kernel_read_file.h>
#include <linux/kthread.h>
#include <linux/list.h>
#include <linux/namei.h>
#include <linux/path.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/vmalloc.h>

extern int kernel_load_module_buf(void *buf, unsigned long len, const char *args);

#define LATE_DIR	"/late"
#define LATE_LIST	"/late/modules.list"
#define FW_SENTINEL	"/vendor/firmware_mnt/image/qca6390/amss20.bin"
#define MAX_LIST_SIZE	(64 * 1024)
#define MAX_MOD_SIZE	(32 * 1024 * 1024)
#define WAIT_POLL_MS	500
#define WAIT_MAX_TRIES	240

struct late_mod_entry {
	struct list_head list;
	char *name;
	char *args;
	void *buf;
	size_t len;
};

static LIST_HEAD(late_mods);

static int spartan_late_thread(void *data)
{
	struct late_mod_entry *e, *tmp;
	struct path p;
	int i, ret;
	bool fw_ready = false;

	for (i = 0; i < WAIT_MAX_TRIES; i++) {
		if (kern_path(FW_SENTINEL, LOOKUP_FOLLOW, &p) == 0) {
			path_put(&p);
			fw_ready = true;
			break;
		}
		msleep(WAIT_POLL_MS);
	}

	if (!fw_ready)
		pr_warn("spartan_late: timed out waiting for %s; loading anyway\n",
			FW_SENTINEL);
	else
		pr_info("spartan_late: firmware ready after %d ms\n",
			i * WAIT_POLL_MS);

	/* Give ueventd, cnss-daemon (~10s), and modem DMS QMI (~12s) time to come up. */
	msleep(7500);

	list_for_each_entry_safe(e, tmp, &late_mods, list) {
		pr_info("spartan_late: loading %s (%zu bytes, args=\"%s\")\n",
			e->name, e->len, e->args ? e->args : "");
		/* kernel_load_module_buf takes ownership of e->buf and vfrees it. */
		ret = kernel_load_module_buf(e->buf, e->len, e->args);
		e->buf = NULL;
		pr_info("spartan_late: %s -> %d\n", e->name, ret);
		list_del(&e->list);
		kfree(e->name);
		kfree(e->args);
		kfree(e);
	}

	return 0;
}

static int __init spartan_late_init(void)
{
	void *list_buf = NULL;
	size_t list_len = 0;
	char *cursor, *line;
	int count = 0;
	int ret;

	wait_for_initramfs();

	ret = kernel_read_file_from_path(LATE_LIST, 0, &list_buf, MAX_LIST_SIZE,
					 &list_len, READING_UNKNOWN);
	pr_info("spartan_late: read %s -> ret=%d len=%zu\n",
		LATE_LIST, ret, list_len);
	if (ret < 0 || !list_buf)
		return 0;

	/* Ensure NUL termination for strsep(). */
	cursor = vmalloc(list_len + 1);
	if (!cursor) {
		vfree(list_buf);
		return -ENOMEM;
	}
	memcpy(cursor, list_buf, list_len);
	cursor[list_len] = '\0';
	vfree(list_buf);
	list_buf = cursor;

	while ((line = strsep(&cursor, "\n")) != NULL) {
		char *name, *args, *path;
		void *mod_buf = NULL;
		size_t mod_len = 0;
		struct late_mod_entry *e;

		line = strim(line);
		if (!*line || *line == '#')
			continue;

		name = line;
		args = strpbrk(line, " \t");
		if (args) {
			*args++ = '\0';
			args = skip_spaces(args);
		}

		path = kasprintf(GFP_KERNEL, "%s/%s", LATE_DIR, name);
		if (!path)
			continue;

		ret = kernel_read_file_from_path(path, 0, &mod_buf, MAX_MOD_SIZE,
						 &mod_len, READING_UNKNOWN);
		kfree(path);
		if (ret < 0 || !mod_buf) {
			pr_warn("spartan_late: failed to read %s (%d)\n", name, ret);
			continue;
		}

		e = kzalloc(sizeof(*e), GFP_KERNEL);
		if (!e) {
			vfree(mod_buf);
			continue;
		}
		e->name = kstrdup(name, GFP_KERNEL);
		e->args = args ? kstrdup(args, GFP_KERNEL) : NULL;
		if (!e->name || (args && !e->args)) {
			kfree(e->name);
			kfree(e->args);
			kfree(e);
			vfree(mod_buf);
			continue;
		}
		e->buf = mod_buf;
		e->len = mod_len;
		list_add_tail(&e->list, &late_mods);
		count++;
	}

	vfree(list_buf);

	if (count > 0) {
		struct task_struct *t;

		pr_info("spartan_late: buffered %d late module(s)\n", count);
		t = kthread_run(spartan_late_thread, NULL, "spartan_late");
		if (IS_ERR(t))
			pr_err("spartan_late: kthread_run failed: %ld\n", PTR_ERR(t));
	}

	return 0;
}

late_initcall_sync(spartan_late_init);
