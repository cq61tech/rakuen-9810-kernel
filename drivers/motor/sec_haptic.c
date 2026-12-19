/*
 * sec haptic driver for common code
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#define pr_fmt(fmt) "[VIB] " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/hrtimer.h>
#include <linux/platform_device.h>
#include <linux/err.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <linux/regulator/consumer.h>
#include <linux/sec_sysfs.h>
#include <linux/kobject.h>
#include <linux/sysfs.h>
#include <linux/sec_haptic.h>
#if defined(CONFIG_SSP_MOTOR_CALLBACK)
#include <linux/ssp_motorcallback.h>
#endif

static struct sec_haptic_drvdata *pddata;

/* Rakuen9810 Force Home Haptic & Bixby Key Control */
unsigned int rakuen_home_mode = 0; /* 0:stock, 1:oneui_home+haptic, 2:haptic_only, 3:rkm_remap */
unsigned int rakuen_home_aod_wake = 1;
unsigned int rakuen_bixby_mode = 0; /* 0:stock, 1:direct_keycode, 2:rkm_intercept */
unsigned int rakuen_bixby_keycode = 212; /* KEY_CAMERA */
unsigned int rakuen_bixby_haptic = 1;
unsigned int rakuen_bixby_screen_off = 1;

static unsigned int rakuen_home_haptic_press_en = 1;
static unsigned int rakuen_home_haptic_release_en = 1;
static unsigned int rakuen_home_press_intensity = 9000;
static unsigned int rakuen_home_release_intensity = 7500;
static unsigned int rakuen_home_press_duration = 14;
static unsigned int rakuen_home_release_duration = 10;
static unsigned int rakuen_home_press_freq = 1850;
static unsigned int rakuen_home_release_freq = 2200;
static unsigned int rakuen_home_overdrive = 1;
static unsigned int rakuen_bixby_haptic_intensity = 6500;
static unsigned int rakuen_bixby_haptic_duration = 10;

static bool rakuen_vib_saved;
static int rakuen_saved_ratio;
static u32 rakuen_saved_period;
static u32 rakuen_saved_max_duty;
static int rakuen_saved_freq_num;
static u32 rakuen_saved_intensity;

static void rakuen_haptic_restore_locked(struct sec_haptic_drvdata *ddata)
{
	if (!rakuen_vib_saved)
		return;
	ddata->ratio = rakuen_saved_ratio;
	ddata->period = rakuen_saved_period;
	ddata->max_duty = rakuen_saved_max_duty;
	ddata->freq_num = rakuen_saved_freq_num;
	ddata->intensity = rakuen_saved_intensity;
	rakuen_vib_saved = false;
}


static int sec_haptic_set_frequency(struct sec_haptic_drvdata *ddata,
	int num)
{
	if (num >= 0 && num < ddata->multi_frequency) {
		ddata->period = ddata->multi_freq_period[num];
		ddata->duty = ddata->max_duty = ddata->multi_freq_duty[num];
		ddata->intensity = MAX_INTENSITY;
		ddata->freq_num = num;
	} else if (num >= HAPTIC_ENGINE_FREQ_MIN && num <= HAPTIC_ENGINE_FREQ_MAX) {
		ddata->period = MULTI_FREQ_DIVIDER / num;
		ddata->duty = ddata->max_duty = (ddata->period * ddata->ratio) / 100;
		ddata->intensity = MAX_INTENSITY;
		ddata->freq_num = num;
	} else {
		pr_err("%s out of range %d\n", __func__, num);
		return -EINVAL;
	}

	return 0;
}

static int sec_haptic_set_intensity(struct sec_haptic_drvdata *ddata,
	int intensity)
{
	int duty = ddata->period >> 1;

	if (intensity < -(MAX_INTENSITY) || MAX_INTENSITY < intensity) {
		pr_err("%s out of range %d\n", __func__, intensity);
		return -EINVAL;
	}

	if (intensity == MAX_INTENSITY)
		duty = ddata->max_duty;
	else if (intensity == -(MAX_INTENSITY))
		duty = ddata->period - ddata->max_duty;
	else if (intensity != 0)
		duty += (ddata->max_duty - duty) * intensity / MAX_INTENSITY;
	else if (intensity == 0)
		return ddata->set_intensity(ddata->data, duty);

	ddata->intensity = intensity;
	ddata->duty = duty;

	return ddata->set_intensity(ddata->data, duty);
}

static int sec_haptic_enable(struct sec_haptic_drvdata *ddata, bool en)
{
	int ret = ddata->enable(ddata->data, en);

#if defined(CONFIG_SSP_MOTOR_CALLBACK)
	if (en && ddata->intensity > 0)
		setSensorCallback(true, ddata->timeout);
	else
		setSensorCallback(false, 0);
#endif

	return ret;
}

static void sec_haptic_set_overdrive(struct sec_haptic_drvdata *ddata, bool en)
{
	ddata->ratio = en ? ddata->overdrive_ratio : ddata->normal_ratio;
}

static int sec_haptic_boost(struct sec_haptic_drvdata *ddata, bool en)
{
	return ddata->boost(ddata->data, en);
}

static void sec_haptic_engine_run_packet(struct sec_haptic_drvdata *ddata,
		struct vib_packet packet)
{
	int frequency = packet.freq;
	int intensity = packet.intensity;
	int overdrive = packet.overdrive;

	if (!ddata->f_packet_en) {
		pr_err("haptic packet is empty\n");
		return;
	}

	sec_haptic_set_overdrive(ddata, overdrive);
	sec_haptic_set_frequency(ddata, frequency);
	if (intensity) {
		sec_haptic_set_intensity(ddata, intensity);
		if (!ddata->packet_running) {
			pr_info("[haptic engine] motor run\n");
			sec_haptic_enable(ddata, true);
		}
		ddata->packet_running = true;
	} else {
		if (ddata->packet_running) {
			pr_info("[haptic engine] motor stop\n");
			sec_haptic_enable(ddata, false);
		}
		ddata->packet_running = false;
		sec_haptic_set_intensity(ddata, intensity);
	}

	pr_info("%s [%d] freq:%d, intensity:%d, time:%d ratio: %d\n", __func__,
		ddata->packet_cnt, frequency, intensity, ddata->timeout, ddata->ratio);
}

static void timed_output_enable(struct sec_haptic_drvdata *ddata, unsigned int value)
{
	struct hrtimer *timer = &ddata->timer;
	int ret = 0;

	kthread_flush_worker(&ddata->kworker);
	ret = hrtimer_cancel(timer);

	value = min_t(int, value, (int)ddata->max_timeout);

	if (value) {
		mutex_lock(&ddata->mutex);
		rakuen_haptic_restore_locked(ddata);
		if (ddata->f_packet_en) {
			ddata->packet_running = false;
			ddata->timeout = ddata->test_pac[0].time;
			sec_haptic_engine_run_packet(ddata, ddata->test_pac[0]);
		} else {
			ddata->timeout = value;

			ret = sec_haptic_set_intensity(ddata, ddata->intensity);
			if (ret)
				pr_err("%s: error to enable pwm %d\n", __func__, ret);

			ret = sec_haptic_enable(ddata, true);
			if (ret)
				pr_err("%s: error to enable i2c reg %d\n", __func__, ret);

			if (ddata->multi_frequency)
				pr_info("%d %u %ums\n", ddata->freq_num, ddata->duty, ddata->timeout);
			else
				pr_info("%u %ums\n", ddata->duty, ddata->timeout);
		}

		mutex_unlock(&ddata->mutex);
		hrtimer_start(timer,
			ns_to_ktime((u64)ddata->timeout * NSEC_PER_MSEC),
			HRTIMER_MODE_REL);
	} else {
		mutex_lock(&ddata->mutex);
		rakuen_haptic_restore_locked(ddata);
		ddata->f_packet_en = false;
		ddata->packet_cnt = 0;
		ddata->packet_size = 0;
		sec_haptic_enable(ddata, false);
		sec_haptic_set_intensity(ddata, 0);

		pr_info("off\n");
		mutex_unlock(&ddata->mutex);
	}
}

static enum hrtimer_restart haptic_timer_func(struct hrtimer *timer)
{
	struct sec_haptic_drvdata *ddata
		= container_of(timer, struct sec_haptic_drvdata, timer);

	pr_info("%s\n", __func__);
	kthread_queue_work(&ddata->kworker, &ddata->kwork);
	return HRTIMER_NORESTART;
}

static void sec_haptic_work(struct kthread_work *work)
{
	struct sec_haptic_drvdata *ddata
		= container_of(work, struct sec_haptic_drvdata, kwork);
	struct hrtimer *timer = &ddata->timer;

	mutex_lock(&ddata->mutex);

	if (ddata->f_packet_en) {
		ddata->packet_cnt++;
		if (ddata->packet_cnt < ddata->packet_size) {
			sec_haptic_engine_run_packet(ddata, ddata->test_pac[ddata->packet_cnt]);
			ddata->timeout = ddata->test_pac[ddata->packet_cnt].time;
			hrtimer_start(timer, ns_to_ktime((u64)ddata->timeout * NSEC_PER_MSEC),
					HRTIMER_MODE_REL);

			goto unlock_without_vib_off;
		} else {
			ddata->f_packet_en = false;
			ddata->packet_cnt = 0;
			ddata->packet_size = 0;
		}
	}

	sec_haptic_enable(ddata, false);
	sec_haptic_set_intensity(ddata, 0);
	rakuen_haptic_restore_locked(ddata);

	pr_info("timer off\n");

unlock_without_vib_off:
	mutex_unlock(&ddata->mutex);
}

static ssize_t duty_store(struct device *dev,
	struct device_attribute *devattr, const char *buf, size_t count)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);

	int ret;
	u16 duty;

	ret = kstrtou16(buf, 0, &duty);
	if (ret != 0) {
		dev_err(dev, "fail to get duty.\n");
		return count;
	}
	ddata->duty = ddata->max_duty = ddata->multi_freq_duty[0] = duty;
	ddata->intensity = MAX_INTENSITY;

	return count;
}

static ssize_t duty_show(struct device *dev,
			struct device_attribute *attr, char *buf)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);

	return snprintf(buf, VIB_BUFSIZE,
		"duty: %u\n", ddata->duty);
}

static ssize_t period_store(struct device *dev,
	struct device_attribute *devattr, const char *buf, size_t count)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);

	int ret;
	u16 period;

	ret = kstrtou16(buf, 0, &period);
	if (ret != 0) {
		dev_err(dev, "fail to get period.\n");
		return count;
	}
	ddata->period = ddata->multi_freq_period[0] = period;

	return count;
}

static ssize_t period_show(struct device *dev,
			struct device_attribute *attr, char *buf)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);

	return snprintf(buf, VIB_BUFSIZE,
		"period: %u\n", ddata->period);
}

/* below nodes is SAMSUNG specific nodes */
static DEVICE_ATTR_RW(duty);
static DEVICE_ATTR_RW(period);

static struct attribute *sec_haptic_attributes[] = {
	&dev_attr_duty.attr,
	&dev_attr_period.attr,
	NULL,
};

static struct attribute_group sec_haptic_attr_group = {
	.attrs = sec_haptic_attributes,
};

static ssize_t intensity_store(struct device *dev,
	struct device_attribute *devattr, const char *buf, size_t count)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);
	int intensity = 0, ret = 0;

	ret = kstrtoint(buf, 0, &intensity);
	if (ret) {
		pr_err("fail to get intensity\n");
		return -EINVAL;
	}

	pr_info("%s %d\n", __func__, intensity);

	if ((intensity < 0) || (intensity > MAX_INTENSITY)) {
		pr_err("[VIB]: %s out of range\n", __func__);
		return -EINVAL;
	}

	ddata->intensity = intensity;

	return count;
}

static ssize_t intensity_show(struct device *dev,
			struct device_attribute *attr, char *buf)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);

	return snprintf(buf, VIB_BUFSIZE,
		"intensity: %u\n", ddata->intensity);
}

static ssize_t force_touch_intensity_store(struct device *dev,
		struct device_attribute *devattr, const char *buf, size_t count)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);
	int intensity = 0, ret = 0;

	ret = kstrtoint(buf, 0, &intensity);
	if (ret) {
		pr_err("fail to get intensity\n");
		return -EINVAL;
	}

	pr_info("%s %d\n", __func__, intensity);

	if ((intensity < 0) || (intensity > MAX_INTENSITY)) {
		pr_err("[VIB]: %s out of range\n", __func__);
		return -EINVAL;
	}

	ddata->force_touch_intensity = intensity;

	return count;
}
static ssize_t force_touch_intensity_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);

	return snprintf(buf, VIB_BUFSIZE,
		"force touch intensity: %u\n", ddata->force_touch_intensity);
}

static ssize_t multi_freq_store(struct device *dev,
	struct device_attribute *devattr, const char *buf, size_t count)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);
	int num, ret;

	ret = kstrtoint(buf, 0, &num);
	if (ret) {
		pr_err("fail to get frequency\n");
		return -EINVAL;
	}

	pr_info("%s %d\n", __func__, num);

	ret = sec_haptic_set_frequency(ddata, num);
	if (ret)
		return ret;

	return count;
}

static ssize_t multi_freq_show(struct device *dev,
			struct device_attribute *attr, char *buf)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);

	return snprintf(buf, VIB_BUFSIZE,
		"frequency: %d\n", ddata->freq_num);
}

static ssize_t haptic_engine_store(struct device *dev,
	struct device_attribute *devattr, const char *buf, size_t count)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);
	int i = 0, _data = 0, tmp = 0;

	if (sscanf(buf, "%6d", &_data) != 1)
		return count;

	if (_data > PACKET_MAX_SIZE * VIB_PACKET_MAX)
		pr_info("%s, [%d] packet size over\n", __func__, _data);
	else {
		ddata->packet_size = _data / VIB_PACKET_MAX;
		ddata->packet_cnt = 0;
		ddata->f_packet_en = true;

		buf = strstr(buf, " ");

		for (i = 0; i < ddata->packet_size; i++) {
			for (tmp = 0; tmp < VIB_PACKET_MAX; tmp++) {
				if (buf == NULL) {
					pr_err("%s, buf is NULL, Please check packet data again\n",
							__func__);
					ddata->f_packet_en = false;
					return count;
				}

				if (sscanf(buf++, "%6d", &_data) != 1) {
					pr_err("%s, packet data error, Please check packet data again\n",
							__func__);
					ddata->f_packet_en = false;
					return count;
				}

				switch (tmp) {
				case VIB_PACKET_TIME:
					ddata->test_pac[i].time = _data;
					break;
				case VIB_PACKET_INTENSITY:
					ddata->test_pac[i].intensity = _data;
					break;
				case VIB_PACKET_FREQUENCY:
					ddata->test_pac[i].freq = _data;
					break;
				case VIB_PACKET_OVERDRIVE:
					ddata->test_pac[i].overdrive = _data;
					break;
				}
				buf = strstr(buf, " ");
			}
		}
	}

	return count;
}

static ssize_t haptic_engine_show(struct device *dev,
			struct device_attribute *attr, char *buf)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);
	int i = 0;
	size_t size = 0;

	for (i = 0; i < ddata->packet_size && ddata->f_packet_en &&
			((4 * VIB_BUFSIZE + size) < PAGE_SIZE); i++) {
		size += snprintf(&buf[size], VIB_BUFSIZE, "%u,", ddata->test_pac[i].time);
		size += snprintf(&buf[size], VIB_BUFSIZE, "%u,", ddata->test_pac[i].intensity);
		size += snprintf(&buf[size], VIB_BUFSIZE, "%u,", ddata->test_pac[i].freq);
		size += snprintf(&buf[size], VIB_BUFSIZE, "%u,", ddata->test_pac[i].overdrive);
	}

	return size;
}

static ssize_t enable_show(struct device *dev, struct device_attribute *attr,
			   char *buf)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);
	struct hrtimer *timer = &ddata->timer;
	int remaining = 0;

	if (hrtimer_active(timer)) {
		ktime_t remain = hrtimer_get_remaining(timer);
		struct timeval t = ktime_to_timeval(remain);

		remaining = t.tv_sec * 1000 + t.tv_usec / 1000;
	}
	return sprintf(buf, "%d\n", remaining);
}

static ssize_t enable_store(struct device *dev, struct device_attribute *attr,
			    const char *buf, size_t size)
{
	struct sec_haptic_drvdata *ddata = dev_get_drvdata(dev);
	int value;
	int ret;

	ret = kstrtoint(buf, 0, &value);
	if (ret != 0)
		return -EINVAL;

	timed_output_enable(ddata, value);
	return size;
}

static DEVICE_ATTR_RW(haptic_engine);
static DEVICE_ATTR_RW(multi_freq);
static DEVICE_ATTR_RW(intensity);
static DEVICE_ATTR_RW(force_touch_intensity);
static DEVICE_ATTR_RW(enable);

static struct attribute *timed_output_attributes[] = {
	&dev_attr_intensity.attr,
	&dev_attr_force_touch_intensity.attr,
	&dev_attr_enable.attr,
	NULL,
};

static struct attribute_group timed_output_attr_group = {
	.attrs = timed_output_attributes,
};

static struct attribute *multi_freq_attributes[] = {
	&dev_attr_haptic_engine.attr,
	&dev_attr_multi_freq.attr,
	NULL,
};

static struct attribute_group multi_freq_attr_group = {
	.attrs = multi_freq_attributes,
};

int sec_haptic_register(struct sec_haptic_drvdata *ddata)
{
	struct task_struct *kworker_task;
	int ret = 0;

	mutex_init(&ddata->mutex);
	kthread_init_worker(&ddata->kworker);
	kworker_task = kthread_run(kthread_worker_fn,
		   &ddata->kworker, "sec_haptic");
	if (IS_ERR(kworker_task)) {
		pr_err("Failed to create message pump task\n");
		ret = -ENOMEM;
		goto err_kthread;
	}

	kthread_init_work(&ddata->kwork, sec_haptic_work);
	hrtimer_init(&ddata->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	ddata->timer.function = haptic_timer_func;

	ddata->to_class = class_create(THIS_MODULE, "timed_output");
	if (IS_ERR(ddata->to_class)) {
		ret = PTR_ERR(ddata->to_class);
		goto err_class_create;
	}
	ddata->to_dev = device_create(ddata->to_class, NULL,
		MKDEV(0, 0), ddata, "vibrator");
	if (IS_ERR(ddata->dev)) {
		ret = PTR_ERR(ddata->dev);
		goto err_device_create;
	}
	ret = sysfs_create_group(&ddata->to_dev->kobj, &timed_output_attr_group);
	if (ret) {
		ret = -ENODEV;
		pr_err("Failed to create sysfs %d\n", ret);
		goto err_sysfs;
	}
	if (ddata->multi_frequency) {
		ret = sysfs_create_group(&ddata->to_dev->kobj, &multi_freq_attr_group);
		if (ret) {
			ret = -ENODEV;
			pr_err("Failed to create sysfs %d\n", ret);
			goto err_sysfs2;
		}
	}
	ddata->dev = sec_device_create(ddata, "motor");
	if (IS_ERR(ddata->dev)) {
		ret = -ENODEV;
		pr_err("Failed to create device %d\n", ret);
		goto exit_sec_devices;
	}
	ret = sysfs_create_group(&ddata->dev->kobj, &sec_haptic_attr_group);
	if (ret) {
		ret = -ENODEV;
		pr_err("Failed to create sysfs %d\n", ret);
		goto err_sysfs3;
	}

	pddata = ddata;

	return ret;

err_sysfs3:
	sysfs_remove_group(&ddata->dev->kobj, &sec_haptic_attr_group);
exit_sec_devices:
	sysfs_remove_group(&ddata->to_dev->kobj, &multi_freq_attr_group);
err_sysfs2:
	sysfs_remove_group(&ddata->to_dev->kobj, &timed_output_attr_group);
err_sysfs:
	sec_device_destroy(ddata->dev->devt);
err_device_create:
err_class_create:
err_kthread:
	return ret;
}

int sec_haptic_unregister(struct sec_haptic_drvdata *ddata)
{
	sec_haptic_boost(ddata, BOOST_OFF);
	sysfs_remove_group(&ddata->dev->kobj, &sec_haptic_attr_group);
	sysfs_remove_group(&ddata->to_dev->kobj, &multi_freq_attr_group);
	sysfs_remove_group(&ddata->to_dev->kobj, &timed_output_attr_group);
	sec_device_destroy(ddata->dev->devt);
	sec_haptic_enable(ddata, false);
	device_destroy(ddata->to_class, MKDEV(0, 0));
	class_destroy(ddata->to_class);
	pddata = NULL;
	kfree(ddata);
	return 0;
}

extern int haptic_homekey_press(void)
{
	struct sec_haptic_drvdata *ddata = pddata;
	struct hrtimer *timer;

	if (ddata == NULL)
		return -1;
	timer = &ddata->timer;

	sec_haptic_boost(ddata, BOOST_ON);

	mutex_lock(&ddata->mutex);
	ddata->timeout = HOMEKEY_DURATION;
	sec_haptic_enable(ddata, true);

	pr_info("%s freq:%d, intensity:%d, time:%d\n", __func__,
			HOMEKEY_PRESS_FREQ, ddata->force_touch_intensity, ddata->timeout);
	mutex_unlock(&ddata->mutex);

	hrtimer_start(timer,
		ns_to_ktime((u64)ddata->timeout * NSEC_PER_MSEC),
		HRTIMER_MODE_REL);

	return 0;
}

extern int haptic_homekey_release(void)
{
	struct sec_haptic_drvdata *ddata = pddata;
	struct hrtimer *timer;

	if (ddata == NULL)
		return -1;
	timer = &ddata->timer;

	mutex_lock(&ddata->mutex);
	ddata->timeout = HOMEKEY_DURATION;
	sec_haptic_enable(ddata, true);

	pr_info("%s freq:%d, intensity:%d, time:%d\n", __func__,
			HOMEKEY_RELEASE_FREQ, ddata->force_touch_intensity, ddata->timeout);
	mutex_unlock(&ddata->mutex);

	hrtimer_start(timer,
		ns_to_ktime((u64)ddata->timeout * NSEC_PER_MSEC),
		HRTIMER_MODE_REL);

	return 0;
}


static void rakuen_haptic_play_pulse(int intensity, int duration_ms, int freq, int overdrive)
{
	struct sec_haptic_drvdata *ddata = pddata;

	if (!ddata || intensity <= 0 || duration_ms <= 0)
		return;

	if (intensity > MAX_INTENSITY)
		intensity = MAX_INTENSITY;
	if (duration_ms > 100)
		duration_ms = 100;

	hrtimer_cancel(&ddata->timer);
	kthread_flush_worker(&ddata->kworker);

	sec_haptic_boost(ddata, BOOST_ON);
	mutex_lock(&ddata->mutex);

	if (!rakuen_vib_saved) {
		rakuen_saved_ratio = ddata->ratio;
		rakuen_saved_period = ddata->period;
		rakuen_saved_max_duty = ddata->max_duty;
		rakuen_saved_freq_num = ddata->freq_num;
		rakuen_saved_intensity = ddata->intensity;
		rakuen_vib_saved = true;
	}

	ddata->f_packet_en = false;
	ddata->packet_cnt = 0;
	ddata->packet_size = 0;

	if (overdrive && ddata->overdrive_ratio > 0)
		ddata->ratio = ddata->overdrive_ratio;
	else if (ddata->normal_ratio > 0)
		ddata->ratio = ddata->normal_ratio;

	if (freq >= HAPTIC_ENGINE_FREQ_MIN && freq <= HAPTIC_ENGINE_FREQ_MAX) {
		sec_haptic_set_frequency(ddata, freq);
	} else if (ddata->multi_frequency > 0) {
		sec_haptic_set_frequency(ddata, 0);
	}

	ddata->timeout = duration_ms;
	sec_haptic_set_intensity(ddata, intensity);
	sec_haptic_enable(ddata, true);
	mutex_unlock(&ddata->mutex);

	hrtimer_start(&ddata->timer,
			ns_to_ktime((u64)duration_ms * NSEC_PER_MSEC),
			HRTIMER_MODE_REL);
}

void rakuen_haptic_homekey_press(void)
{
	if (!rakuen_home_haptic_press_en)
		return;
	rakuen_haptic_play_pulse(rakuen_home_press_intensity,
			rakuen_home_press_duration,
			rakuen_home_press_freq,
			rakuen_home_overdrive);
}

void rakuen_haptic_homekey_release(void)
{
	if (!rakuen_home_haptic_release_en)
		return;
	rakuen_haptic_play_pulse(rakuen_home_release_intensity,
			rakuen_home_release_duration,
			rakuen_home_release_freq,
			rakuen_home_overdrive);
}

void rakuen_haptic_bixby(int pressed)
{
	if (!rakuen_bixby_haptic || !pressed)
		return;
	rakuen_haptic_play_pulse(rakuen_bixby_haptic_intensity,
			rakuen_bixby_haptic_duration,
			rakuen_home_press_freq,
			rakuen_home_overdrive);
}

#define RAKUEN_UINT_ATTR(_name, _var, _min, _max) static ssize_t _name##_show(struct kobject *kobj, 		struct kobj_attribute *attr, char *buf) { 	return snprintf(buf, PAGE_SIZE, "%u\n", _var); } static ssize_t _name##_store(struct kobject *kobj, 		struct kobj_attribute *attr, const char *buf, size_t count) { 	unsigned int val; 	if (kstrtouint(buf, 0, &val)) 		return -EINVAL; 	if (val < (_min) || val > (_max)) 		return -EINVAL; 	_var = val; 	return count; } static struct kobj_attribute rakuen_attr_##_name = 	__ATTR(_name, 0644, _name##_show, _name##_store)

RAKUEN_UINT_ATTR(home_mode, rakuen_home_mode, 0, 3);
RAKUEN_UINT_ATTR(home_aod_wake, rakuen_home_aod_wake, 0, 1);
RAKUEN_UINT_ATTR(home_haptic_press_en, rakuen_home_haptic_press_en, 0, 1);
RAKUEN_UINT_ATTR(home_haptic_release_en, rakuen_home_haptic_release_en, 0, 1);
RAKUEN_UINT_ATTR(home_press_intensity, rakuen_home_press_intensity, 0, MAX_INTENSITY);
RAKUEN_UINT_ATTR(home_release_intensity, rakuen_home_release_intensity, 0, MAX_INTENSITY);
RAKUEN_UINT_ATTR(home_press_duration, rakuen_home_press_duration, 1, 80);
RAKUEN_UINT_ATTR(home_release_duration, rakuen_home_release_duration, 1, 80);
RAKUEN_UINT_ATTR(home_overdrive, rakuen_home_overdrive, 0, 1);
RAKUEN_UINT_ATTR(bixby_mode, rakuen_bixby_mode, 0, 2);
RAKUEN_UINT_ATTR(bixby_keycode, rakuen_bixby_keycode, 1, 767);
RAKUEN_UINT_ATTR(bixby_haptic, rakuen_bixby_haptic, 0, 1);
RAKUEN_UINT_ATTR(bixby_screen_off, rakuen_bixby_screen_off, 0, 1);
RAKUEN_UINT_ATTR(bixby_haptic_intensity, rakuen_bixby_haptic_intensity, 0, MAX_INTENSITY);
RAKUEN_UINT_ATTR(bixby_haptic_duration, rakuen_bixby_haptic_duration, 1, 60);

static ssize_t home_press_freq_show(struct kobject *kobj,
		struct kobj_attribute *attr, char *buf)
{
	return snprintf(buf, PAGE_SIZE, "%u\n", rakuen_home_press_freq);
}

static ssize_t home_press_freq_store(struct kobject *kobj,
		struct kobj_attribute *attr, const char *buf, size_t count)
{
	unsigned int val;

	if (kstrtouint(buf, 0, &val))
		return -EINVAL;
	if (val != 0 && (val < HAPTIC_ENGINE_FREQ_MIN || val > HAPTIC_ENGINE_FREQ_MAX))
		return -EINVAL;
	rakuen_home_press_freq = val;
	return count;
}
static struct kobj_attribute rakuen_attr_home_press_freq =
	__ATTR(home_press_freq, 0644, home_press_freq_show, home_press_freq_store);

static ssize_t home_release_freq_show(struct kobject *kobj,
		struct kobj_attribute *attr, char *buf)
{
	return snprintf(buf, PAGE_SIZE, "%u\n", rakuen_home_release_freq);
}

static ssize_t home_release_freq_store(struct kobject *kobj,
		struct kobj_attribute *attr, const char *buf, size_t count)
{
	unsigned int val;

	if (kstrtouint(buf, 0, &val))
		return -EINVAL;
	if (val != 0 && (val < HAPTIC_ENGINE_FREQ_MIN || val > HAPTIC_ENGINE_FREQ_MAX))
		return -EINVAL;
	rakuen_home_release_freq = val;
	return count;
}
static struct kobj_attribute rakuen_attr_home_release_freq =
	__ATTR(home_release_freq, 0644, home_release_freq_show, home_release_freq_store);

static ssize_t home_test_store(struct kobject *kobj,
		struct kobj_attribute *attr, const char *buf, size_t count)
{
	unsigned int val;

	if (kstrtouint(buf, 0, &val))
		return -EINVAL;
	if (val == 1) {
		rakuen_haptic_homekey_press();
	} else if (val == 2) {
		rakuen_haptic_homekey_release();
	} else if (val == 3) {
		rakuen_haptic_homekey_press();
		msleep(rakuen_home_press_duration + 75);
		rakuen_haptic_homekey_release();
	}
	return count;
}
static struct kobj_attribute rakuen_attr_home_test =
	__ATTR(home_test, 0200, NULL, home_test_store);

static struct attribute *rakuen_keys_attrs[] = {
	&rakuen_attr_home_mode.attr,
	&rakuen_attr_home_aod_wake.attr,
	&rakuen_attr_home_haptic_press_en.attr,
	&rakuen_attr_home_haptic_release_en.attr,
	&rakuen_attr_home_press_intensity.attr,
	&rakuen_attr_home_release_intensity.attr,
	&rakuen_attr_home_press_duration.attr,
	&rakuen_attr_home_release_duration.attr,
	&rakuen_attr_home_press_freq.attr,
	&rakuen_attr_home_release_freq.attr,
	&rakuen_attr_home_overdrive.attr,
	&rakuen_attr_home_test.attr,
	&rakuen_attr_bixby_mode.attr,
	&rakuen_attr_bixby_keycode.attr,
	&rakuen_attr_bixby_haptic.attr,
	&rakuen_attr_bixby_screen_off.attr,
	&rakuen_attr_bixby_haptic_intensity.attr,
	&rakuen_attr_bixby_haptic_duration.attr,
	NULL,
};

static struct attribute_group rakuen_keys_attr_group = {
	.attrs = rakuen_keys_attrs,
};

static int __init rakuen_keys_sysfs_init(void)
{
	struct kobject *kobj = kobject_create_and_add("rakuen_keys", kernel_kobj);

	if (!kobj)
		return -ENOMEM;
	return sysfs_create_group(kobj, &rakuen_keys_attr_group);
}
late_initcall(rakuen_keys_sysfs_init);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("sec haptic driver");
