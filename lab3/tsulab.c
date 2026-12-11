
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/timekeeping.h>

#define PROC_NAME "tsulab"

static struct proc_dir_entry *proc_file;

static ssize_t procfile_read(
    struct file *file,
    char __user *buffer,
    size_t buffer_length,
    loff_t *offset)
{
    char message[100];
    size_t length;
    size_t count;
    unsigned long long uptime;

    uptime = ktime_get_boottime_seconds();

    length = scnprintf(
        message,
        sizeof(message),
        "System uptime: %llu seconds\n",
        uptime
    );

    if (*offset >= length)
        return 0;

    count = min(buffer_length, length - (size_t)*offset);

    if (copy_to_user(buffer, message + *offset, count))
        return -EFAULT;

    *offset += count;
    return count;
}

static const struct proc_ops proc_file_ops = {
    .proc_read = procfile_read,
};

static int __init tsulab_init(void)
{
    pr_info("Welcome to the Tomsk State University\n");

    proc_file = proc_create(
        PROC_NAME,
        0444,
        NULL,
        &proc_file_ops
    );

    if (!proc_file) {
        pr_err("Cannot create /proc/tsulab\n");
        return -ENOMEM;
    }

    return 0;
}

static void __exit tsulab_exit(void)
{
    proc_remove(proc_file);
    pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Student");
MODULE_DESCRIPTION("TSU Linux kernel module");
