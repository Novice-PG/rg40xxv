/* vpad-test: create temporary gamepad + volume uinput devices for testing. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

static int make_dev(const char *name)
{
    int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) { perror("uinput"); return -1; }
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_SYN);
    ioctl(fd, UI_SET_EVBIT, EV_ABS);
    for (int k = 1; k < 768; k++) ioctl(fd, UI_SET_KEYBIT, k);
    const int axes[] = {ABS_X, ABS_Y, ABS_RX, ABS_RY};
    for (int i = 0; i < 4; i++) {
        struct uinput_abs_setup as;
        memset(&as, 0, sizeof(as));
        as.code = axes[i];
        as.absinfo.minimum = -32768;
        as.absinfo.maximum = 32767;
        ioctl(fd, UI_SET_ABSBIT, axes[i]);
        ioctl(fd, UI_ABS_SETUP, &as);
    }
    struct uinput_setup us;
    memset(&us, 0, sizeof(us));
    snprintf(us.name, sizeof(us.name), "%s", name);
    us.id.bustype = BUS_USB;
    us.id.vendor = 0x1234;
    us.id.product = 0x5678;
    us.id.version = 1;
    if (ioctl(fd, UI_DEV_SETUP, &us) < 0 ||
        ioctl(fd, UI_DEV_CREATE) < 0) {
        perror("create");
        close(fd);
        return -1;
    }
    return fd;
}

static int find_event(const char *want, char *out, size_t outsz)
{
    for (int tries = 0; tries < 50; tries++) {
        DIR *d = opendir("/sys/class/input");
        if (d) {
            struct dirent *de;
            while ((de = readdir(d))) {
                if (strncmp(de->d_name, "event", 5)) continue;
                char np[300], name[128] = "";
                snprintf(np, sizeof(np), "/sys/class/input/%.32s/device/name", de->d_name);
                FILE *f = fopen(np, "r");
                if (!f) continue;
                if (fgets(name, sizeof(name), f)) {
                    name[strcspn(name, "\n")] = 0;
                }
                fclose(f);
                if (!strcmp(name, want)) {
                    snprintf(out, outsz, "/dev/input/%.32s", de->d_name);
                    closedir(d);
                    return 0;
                }
            }
            closedir(d);
        }
        usleep(100000);
    }
    return -1;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s script\n", argv[0]); return 2; }
    int gfd = make_dev("vpad-test");
    int vfd = make_dev("vvol-test");
    if (gfd < 0 || vfd < 0) return 1;
    char gpath[128] = "", vpath[128] = "";
    if (find_event("vpad-test", gpath, sizeof(gpath)) < 0 ||
        find_event("vvol-test", vpath, sizeof(vpath)) < 0) {
        fprintf(stderr, "event node not found\n");
        return 1;
    }
    FILE *pf = fopen("/tmp/vpad.gp.path", "w");
    if (pf) { fprintf(pf, "%s\n", gpath); fclose(pf); }
    pf = fopen("/tmp/vpad.vol.path", "w");
    if (pf) { fprintf(pf, "%s\n", vpath); fclose(pf); }
    fprintf(stderr, "devices %s %s\n", gpath, vpath);
    usleep(2500000);

    FILE *sf = fopen(argv[1], "r");
    if (!sf) { perror("script"); return 1; }
    char line[256];
    while (fgets(line, sizeof(line), sf)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        char dev;
        int code, value, delay = 50;
        if (sscanf(line, " %c %d %d %d", &dev, &code, &value, &delay) < 3) continue;
        int fd = dev == 'v' ? vfd : gfd; /* 'a' also uses gfd */
        struct input_event ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = dev == 'a' ? EV_ABS : EV_KEY;
        ev.code = code; ev.value = value;
        (void)write(fd, &ev, sizeof(ev));
        memset(&ev, 0, sizeof(ev));
        ev.type = EV_SYN; ev.code = SYN_REPORT; ev.value = 0;
        (void)write(fd, &ev, sizeof(ev));
        usleep((useconds_t)delay * 1000);
    }
    fclose(sf);
    sleep(1);
    ioctl(gfd, UI_DEV_DESTROY);
    ioctl(vfd, UI_DEV_DESTROY);
    close(gfd);
    close(vfd);
    return 0;
}
