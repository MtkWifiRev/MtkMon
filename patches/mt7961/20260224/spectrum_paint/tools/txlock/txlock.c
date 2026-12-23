// SPDX-License-Identifier: GPL-2.0
/* txlock: while debugfs txlock/hold is open, hold the mutex of the mt7921u
 * driver. The painting firmware answers nothing while it plays; a register
 * read that times out would make the driver reset the stick. */
#include <linux/module.h>
#include "mt792x.h"        /* headers of the loaded driver */
#include <linux/usb.h>
#include <linux/debugfs.h>
#include <linux/mutex.h>

static struct dentry *dir;
static DEFINE_MUTEX(one);          /* one user at a time */
static struct usb_device *udev;    /* referenced while the file is open */
static struct mt792x_dev *mdev;

static int find(struct usb_device *d, void *p)
{
	int i;

	if (udev || le16_to_cpu(d->descriptor.idVendor) != 0x0e8d ||
	    le16_to_cpu(d->descriptor.idProduct) != 0x7961 || !d->actconfig)
		return 0;
	for (i = 0; i < d->actconfig->desc.bNumInterfaces; i++) {
		struct usb_interface *f = d->actconfig->interface[i];
		struct mt792x_dev *m;

		if (!f->dev.driver || strcmp(f->dev.driver->name, "mt7921u"))
			continue;
		m = usb_get_intfdata(f);
		/* the pointer must match, otherwise the headers do not fit */
		if (m && m->mt76.dev == &f->dev) {
			mdev = m;
			udev = usb_get_dev(d);
			return 0;
		}
	}
	return 0;
}

static int hold_open(struct inode *i, struct file *f)
{
	int ret = -ENODEV;

	if (!mutex_trylock(&one))
		return -EBUSY;
	usb_for_each_dev(NULL, find);
	if (udev) {
		ret = mutex_lock_interruptible(&mdev->mt76.mutex);
		if (!ret)
			return 0;
		usb_put_dev(udev);
		udev = NULL;
	}
	mutex_unlock(&one);
	return ret;
}

static int hold_release(struct inode *i, struct file *f)
{
	mutex_unlock(&mdev->mt76.mutex);
	usb_put_dev(udev);
	udev = NULL;
	mutex_unlock(&one);
	return 0;
}

static const struct file_operations fops = {
	.owner = THIS_MODULE,
	.open = hold_open,
	.release = hold_release,
};

static int __init txlock_init(void)
{
	dir = debugfs_create_dir("txlock", NULL);
	debugfs_create_file("hold", 0400, dir, NULL, &fops);
	return 0;
}

static void __exit txlock_exit(void)
{
	debugfs_remove(dir);
}

module_init(txlock_init);
module_exit(txlock_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Hold the mt7921u driver mutex from user space");
