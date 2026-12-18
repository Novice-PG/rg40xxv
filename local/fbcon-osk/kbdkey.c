/* kbdkey: temporarily inject keyboard keys into the active VT (test helper). */
#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static void emit(int fd, int type, int code, int val)
{
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.code = code;
    ev.value = val;
    (void)write(fd, &ev, sizeof(ev));
}

int main(int argc, char **argv)
{
    int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) { perror("uinput"); return 1; }
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_SYN);
    for (int k = 1; k < 249; k++) ioctl(fd, UI_SET_KEYBIT, k);
    struct uinput_setup us;
    memset(&us, 0, sizeof(us));
    snprintf(us.name, sizeof(us.name), "kbdkey-test");
    us.id.bustype = BUS_USB;
    ioctl(fd, UI_DEV_SETUP, &us);
    if (ioctl(fd, UI_DEV_CREATE) < 0) { perror("create"); return 1; }
    usleep(250000);
    emit(fd, EV_KEY, KEY_LEFTCTRL, 1);
    emit(fd, EV_KEY, KEY_C, 1);
    emit(fd, EV_SYN, SYN_REPORT, 0);
    usleep(60000);
    emit(fd, EV_KEY, KEY_C, 0);
    emit(fd, EV_SYN, SYN_REPORT, 0);
    usleep(60000);
    emit(fd, EV_KEY, KEY_L, 1);
    emit(fd, EV_SYN, SYN_REPORT, 0);
    usleep(60000);
    emit(fd, EV_KEY, KEY_L, 0);
    emit(fd, EV_KEY, KEY_LEFTCTRL, 0);
    emit(fd, EV_SYN, SYN_REPORT, 0);
    usleep(200000);
    ioctl(fd, UI_DEV_DESTROY);
    close(fd);
    return 0;
}
