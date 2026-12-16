/*
 * Zen I/O scheduler (adapted for Exynos 9810 Linux 4.9)
 * Copyright (C) 2012 Brandon Berhent <bbedward@gmail.com>
 * GPL v2
 */
#include <linux/blkdev.h>
#include <linux/elevator.h>
#include <linux/bio.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>

enum zen_data_dir { ASYNC, SYNC };

static const int sync_expire  = HZ / 4;
static const int async_expire = 2 * HZ;
static const int fifo_batch   = 16;

struct zen_data {
	struct list_head fifo_list[2];
	unsigned int batching;
	unsigned int starved;
	int fifo_expire[2];
	int fifo_batch;
};

static void zen_merged_requests(struct request_queue *q, struct request *rq,
				struct request *next)
{
	if (!list_empty(&rq->queuelist) && !list_empty(&next->queuelist)) {
		if (time_before(next->fifo_time, rq->fifo_time)) {
			list_move(&rq->queuelist, &next->queuelist);
			rq->fifo_time = next->fifo_time;
		}
	}
	rq_fifo_clear(next);
}

static void zen_add_request(struct request_queue *q, struct request *rq)
{
	struct zen_data *zdata = q->elevator->elevator_data;
	const int sync = rq_is_sync(rq);

	if (zdata->fifo_expire[sync]) {
		rq->fifo_time = jiffies + zdata->fifo_expire[sync];
		list_add_tail(&rq->queuelist, &zdata->fifo_list[sync]);
	}
}

static inline struct request *zen_choose_expired_request(struct zen_data *zdata)
{
	struct request *rq;

	if (!list_empty(&zdata->fifo_list[SYNC])) {
		rq = rq_entry_fifo(zdata->fifo_list[SYNC].next);
		if (time_after_eq(jiffies, rq->fifo_time))
			return rq;
	}
	if (!list_empty(&zdata->fifo_list[ASYNC])) {
		rq = rq_entry_fifo(zdata->fifo_list[ASYNC].next);
		if (time_after_eq(jiffies, rq->fifo_time))
			return rq;
	}
	return NULL;
}

static struct request *zen_choose_request(struct zen_data *zdata)
{
	if (!list_empty(&zdata->fifo_list[SYNC]))
		return rq_entry_fifo(zdata->fifo_list[SYNC].next);
	if (!list_empty(&zdata->fifo_list[ASYNC]))
		return rq_entry_fifo(zdata->fifo_list[ASYNC].next);
	return NULL;
}

static int zen_dispatch_requests(struct request_queue *q, int force)
{
	struct zen_data *zdata = q->elevator->elevator_data;
	struct request *rq = NULL;

	if (zdata->batching >= zdata->fifo_batch) {
		zdata->batching = 0;
		rq = zen_choose_expired_request(zdata);
	}

	if (!rq)
		rq = zen_choose_request(zdata);

	if (!rq)
		return 0;

	rq_fifo_clear(rq);
	elv_dispatch_sort(q, rq);
	zdata->batching++;
	return 1;
}

static int zen_init_queue(struct request_queue *q, struct elevator_type *e)
{
	struct zen_data *zdata;
	struct elevator_queue *eq;

	eq = elevator_alloc(q, e);
	if (!eq)
		return -ENOMEM;

	zdata = kmalloc_node(sizeof(*zdata), GFP_KERNEL, q->node);
	if (!zdata) {
		kobject_put(&eq->kobj);
		return -ENOMEM;
	}
	eq->elevator_data = zdata;

	INIT_LIST_HEAD(&zdata->fifo_list[SYNC]);
	INIT_LIST_HEAD(&zdata->fifo_list[ASYNC]);
	zdata->fifo_expire[SYNC] = sync_expire;
	zdata->fifo_expire[ASYNC] = async_expire;
	zdata->fifo_batch = fifo_batch;
	zdata->batching = 0;
	zdata->starved = 0;

	spin_lock_irq(q->queue_lock);
	q->elevator = eq;
	spin_unlock_irq(q->queue_lock);
	return 0;
}

static void zen_exit_queue(struct elevator_queue *e)
{
	struct zen_data *zdata = e->elevator_data;

	BUG_ON(!list_empty(&zdata->fifo_list[SYNC]));
	BUG_ON(!list_empty(&zdata->fifo_list[ASYNC]));
	kfree(zdata);
}

static ssize_t zen_var_show(int var, char *page)
{
	return sprintf(page, "%d\n", var);
}

static ssize_t zen_var_store(int *var, const char *page, size_t count)
{
	char *p = (char *)page;

	*var = simple_strtol(p, &p, 10);
	return count;
}

#define SHOW_FUNCTION(__FUNC, __VAR, __CONV) \
static ssize_t __FUNC(struct elevator_queue *e, char *page) \
{ \
	struct zen_data *zdata = e->elevator_data; \
	int __data = __VAR; \
	if (__CONV) \
		__data = jiffies_to_msecs(__data); \
	return zen_var_show(__data, (page)); \
}
SHOW_FUNCTION(zen_sync_expire_show, zdata->fifo_expire[SYNC], 1);
SHOW_FUNCTION(zen_async_expire_show, zdata->fifo_expire[ASYNC], 1);
SHOW_FUNCTION(zen_fifo_batch_show, zdata->fifo_batch, 0);
#undef SHOW_FUNCTION

#define STORE_FUNCTION(__FUNC, __PTR, MIN, MAX, __CONV) \
static ssize_t __FUNC(struct elevator_queue *e, const char *page, size_t count) \
{ \
	struct zen_data *zdata = e->elevator_data; \
	int __data; \
	int ret = zen_var_store(&__data, (page), count); \
	if (__data < (MIN)) __data = (MIN); \
	else if (__data > (MAX)) __data = (MAX); \
	if (__CONV) \
		*(__PTR) = msecs_to_jiffies(__data); \
	else \
		*(__PTR) = __data; \
	return ret; \
}
STORE_FUNCTION(zen_sync_expire_store, &zdata->fifo_expire[SYNC], 0, INT_MAX, 1);
STORE_FUNCTION(zen_async_expire_store, &zdata->fifo_expire[ASYNC], 0, INT_MAX, 1);
STORE_FUNCTION(zen_fifo_batch_store, &zdata->fifo_batch, 1, INT_MAX, 0);
#undef STORE_FUNCTION

#define DD_ATTR(name) \
	__ATTR(name, S_IRUGO | S_IWUSR, zen_##name##_show, zen_##name##_store)

static struct elv_fs_entry zen_attrs[] = {
	DD_ATTR(sync_expire),
	DD_ATTR(async_expire),
	DD_ATTR(fifo_batch),
	__ATTR_NULL
};

static struct elevator_type iosched_zen = {
	.ops.sq = {
		.elevator_merge_req_fn   = zen_merged_requests,
		.elevator_dispatch_fn    = zen_dispatch_requests,
		.elevator_add_req_fn     = zen_add_request,
		.elevator_init_fn        = zen_init_queue,
		.elevator_exit_fn        = zen_exit_queue,
	},
	.elevator_attrs = zen_attrs,
	.elevator_name = "zen",
	.elevator_owner = THIS_MODULE,
};

static int __init zen_init(void)
{
	return elv_register(&iosched_zen);
}

static void __exit zen_exit(void)
{
	elv_unregister(&iosched_zen);
}

module_init(zen_init);
module_exit(zen_exit);

MODULE_AUTHOR("Brandon Berhent");
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Zen I/O scheduler");
