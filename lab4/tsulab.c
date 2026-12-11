#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/workqueue.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/random.h>

#define WORK_COUNT 5
#define MIN_STAGES 2
#define MAX_STAGES 4
#define MIN_DELAY_MS 1000
#define MAX_DELAY_MS 2000

struct tsulab_work {
    struct work_struct work;
    unsigned int id;
    unsigned int stages;
    unsigned int delay_ms;
};

static struct workqueue_struct *tsulab_wq;

static void tsulab_work_handler(struct work_struct *work)
{
    struct tsulab_work *task =
        container_of(work, struct tsulab_work, work);
    unsigned int stage;

    pr_info("tsulab: work %u started (%u stages, %u ms per stage)\n",
            task->id, task->stages, task->delay_ms);

    for (stage = 1; stage <= task->stages; stage++) {
        pr_info("tsulab: work %u: stage %u/%u started\n",
                task->id, stage, task->stages);

        /* Sleeping is allowed in a workqueue handler. */
        msleep(task->delay_ms);

        pr_info("tsulab: work %u: stage %u/%u completed\n",
                task->id, stage, task->stages);
    }

    pr_info("tsulab: work %u completed\n", task->id);
    kfree(task);
}

static int __init tsulab_init(void)
{
    unsigned int i;

    pr_info("tsulab: loading module\n");

    /* Create a private workqueue with at most two active workers. */
    tsulab_wq = alloc_workqueue("tsulab_workqueue", WQ_UNBOUND, 2);
    if (!tsulab_wq) {
        pr_err("tsulab: cannot create workqueue\n");
        return -ENOMEM;
    }

    for (i = 0; i < WORK_COUNT; i++) {
        struct tsulab_work *task;

        task = kmalloc(sizeof(*task), GFP_KERNEL);
        if (!task) {
            pr_err("tsulab: memory allocation failed for work %u\n", i + 1);
            flush_workqueue(tsulab_wq);
            destroy_workqueue(tsulab_wq);
            tsulab_wq = NULL;
            return -ENOMEM;
        }

        task->id = i + 1;
        task->stages = MIN_STAGES +
            (get_random_u32() % (MAX_STAGES - MIN_STAGES + 1));
        task->delay_ms = MIN_DELAY_MS +
            (get_random_u32() % (MAX_DELAY_MS - MIN_DELAY_MS + 1));

        INIT_WORK(&task->work, tsulab_work_handler);

        if (!queue_work(tsulab_wq, &task->work)) {
            pr_err("tsulab: could not queue work %u\n", task->id);
            kfree(task);
        } else {
            pr_info("tsulab: work %u queued\n", task->id);
        }
    }

    pr_info("tsulab: all works have been queued; init returns immediately\n");
    return 0;
}

static void __exit tsulab_exit(void)
{
    if (tsulab_wq) {
        pr_info("tsulab: unloading; waiting for queued works\n");

        /* Finish all queued/running work before destroying the queue. */
        flush_workqueue(tsulab_wq);
        destroy_workqueue(tsulab_wq);
        tsulab_wq = NULL;
    }

    pr_info("tsulab: all works completed or accounted for; module unloaded\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Student");
MODULE_DESCRIPTION("TSU Linux kernel module using workqueues");
