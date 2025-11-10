#define _GNU_SOURCE
#include <stdio.h>
#include <sched.h>
#include <stdlib.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <wait.h>
#include <memory.h>
#include <syscall.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/types.h>
#include "util.h"
#include "netns.h"
#include <sys/capability.h>
#include <seccomp.h>
#include <signal.h>
#include <json-c/json.h>

static void prepare_procfs();
static void prepare_mntns(char *rootfs);
static void prepare_cgroups();
static void drop_capabilities();
static void apply_seccomp_profile(const char *profile_path);
static void copy_file_to_rootfs(const char *src, const char *rootfs);

struct params {
    int fd[2];
    char **argv;
    char *seccomp_profile;
};


static void parse_args(int argc, char **argv, struct params *params) {

#define NEXT_ARG() do { argc--; argv++; } while (0)
    NEXT_ARG(); // skip binary

    params->seccomp_profile = NULL;

    while (argc > 0) {
        if (strcmp(argv[0], "--seccomp") == 0) {
            NEXT_ARG();
            if (argc < 1)
                die("Missing argument for --seccomp\n");
            params->seccomp_profile = argv[0];
            NEXT_ARG();
            continue;
        }
        break;
    }

    if (argc < 1) {
        printf("Nothing to do!\n");
        exit(0);
    }

    params->argv = argv;
#undef NEXT_ARG
}

static void copy_file_to_rootfs(const char *src, const char *rootfs) {
    char dest_path[256];
    snprintf(dest_path, sizeof(dest_path), "%s/seccomp_profile.json", rootfs);

    FILE *srcf = fopen(src, "rb");
    if (!srcf)
        die("Failed to open source seccomp profile %s: %m\n", src);

    FILE *dstf = fopen(dest_path, "wb");
    if (!dstf)
        die("Failed to open destination file %s: %m\n", dest_path);

    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), srcf)) > 0) {
        if (fwrite(buf, 1, n, dstf) != n)
            die("Failed to write to %s: %m\n", dest_path);
    }

    fclose(srcf);
    fclose(dstf);
}



#define STACKSIZE (1024*1024)
static char cmd_stack[STACKSIZE];

void await_setup(int pipe){
    // We're done once we read something from the pipe
    char buf[2];
    if (read(pipe, buf, 2) != 2)
        die("Failed to read from pipe: %m\n");
}

static int cmd_exec(void *arg){
    // Kill the cmd process if the isolate process dies
    if (prctl(PR_SET_PDEATHSIG, SIGKILL))
        die("cannot PR_SET_PDEATHSIG for child process: %m\n");

    struct params *params = (struct params*) arg;
    await_setup(params->fd[0]);

    printf("[+] Mounting rootfs\n");
    prepare_mntns("rootfs");
    
    // Assuming, 0 in the current namespace maps to
    // a non-privileged UID in the parent namespace,
    // drop superuser privileges if any by enforcing
    // the exec'ed process runs with UID 0.
    if (setgid(0) == -1)
        die("Failed to setgid: %m\n");
    if (setuid(0) == -1)
        die("Failed to setuid: %m\n");

    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0))
        die("Failed to set PR_SET_NO_NEW_PRIVS: %m\n");
    
    printf("[+] Applying new cap set\n");
    drop_capabilities();

    if (params->seccomp_profile) {
        const char *profile_path = "/seccomp_profile.json";
        printf("[+] Applying seccomp profile from %s\n", profile_path);
        apply_seccomp_profile(profile_path);

        // Delete profile from rootfs
        if (unlink(profile_path) == -1)
            perror("Warning: failed to remove seccomp profile");
    }

    char **argv = params->argv;
    char *cmd = argv[0];
    printf("===========%s============\n", cmd);
    if (execvp(cmd, argv) == -1)
        die("Failed to exec %s: %m\n", cmd);

    die("");
    return 1;
}

static void write_file(char path[256], char line[256]){
    FILE *f = fopen(path, "w");

    if (f == NULL) {
        die("Failed to open file %s: %m\n", path);
    }

    if (fwrite(line, 1, strlen(line), f) < strlen(line)) {
        die("Failed to write to file %s:\n", path);
    }

    if (fclose(f) != 0) {
        die("Failed to close file %s: %m\n", path);
    }
}

static void prepare_userns(int pid){
    char path[100];
    char line[100];

    int uid = 1000;

    sprintf(path, "/proc/%d/uid_map", pid);
    sprintf(line, "0 %d 1\n", uid);
    write_file(path, line);

    sprintf(path, "/proc/%d/setgroups", pid);
    sprintf(line, "deny\n");
    write_file(path, line);

    sprintf(path, "/proc/%d/gid_map", pid);
    sprintf(line, "0 %d 1\n", uid);
    write_file(path, line);
}

static void prepare_mntns(char *rootfs){
    const char *mnt = rootfs;

    if (mount(rootfs, mnt, "ext4", MS_BIND, ""))
        die("Failed to mount %s at %s: %m\n", rootfs, mnt);

    if (chdir(mnt))
        die("Failed to chdir to rootfs mounted at %s: %m\n", mnt);

    const char *put_old = ".put_old";
    if (mkdir(put_old, 0777) && errno != EEXIST)
        die("Failed to mkdir put_old %s: %m\n", put_old);

    if (syscall(SYS_pivot_root, ".", put_old))
        die("Failed to pivot_root from %s to %s: %m\n", rootfs, put_old);

    if (chdir("/"))
        die("Failed to chdir to new root: %m\n");

    prepare_procfs();

    if (umount2(put_old, MNT_DETACH))
        die("Failed to umount put_old %s: %m\n", put_old);
}

static void prepare_procfs(){
    if (mkdir("/proc", 0555) && errno != EEXIST)
        die("Failed to mkdir /proc: %m\n");

    if (mount("proc", "/proc", "proc", 0, ""))
        die("Failed to mount proc: %m\n");
}

static void prepare_cgroups(int pid){
    // Create and mount cgroup2 dirs
    if (mkdir("/sys", 0755) && errno != EEXIST)
        die("Failed to mkdir /sys: %m\n");
    if (mkdir("/sys/fs", 0755) && errno != EEXIST)
        die("Failed to mkdir /sys/fs: %m\n");
    if (mkdir("/sys/fs/cgroup", 0755) && errno != EEXIST)
        die("Failed to mkdir /sys/fs/cgroup: %m\n"); 
    if (mount("cgroup2", "/sys/fs/cgroup", "cgroup2", 0, "") && errno != EBUSY)
        die("Failed to mount cgroup2: %m\n");

    // Create cgroup test \ set limits
    const char *test_dir = "/sys/fs/cgroup/test";
    if (mkdir(test_dir, 0755) && errno != EEXIST)
        die("Failed to mkdir %s: %m\n", test_dir);
    
    char path[256];
    // Memory: max 100 mb
    snprintf(path, sizeof(path), "%s/memory.max", test_dir);
    write_file(path, "100M\n");
    // Max 10 forks
    snprintf(path, sizeof(path), "%s/pids.max", test_dir);
    write_file(path, "10\n");
    // Max CPU usage = 50% ("50000 100000") 
    snprintf(path, sizeof(path), "%s/cpu.max", test_dir);
    write_file(path, "50000 100000\n"); 

    // Add process to cgroup
    snprintf(path, sizeof(path), "%s/cgroup.procs", test_dir);
    char pidstr[32];
    snprintf(pidstr, sizeof(pidstr), "%d\n", pid);
    write_file(path, pidstr);
}

static void prepare_netns(int cmd_pid){
    char *veth = "veth0";
    char *vpeer = "veth1";
    char *veth_addr = "10.1.1.1";
    char *vpeer_addr = "10.1.1.2";
    char *netmask = "255.255.255.0";

    int sock_fd = create_socket(
            PF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);

    create_veth(sock_fd, veth, vpeer);

    if_up(veth, veth_addr, netmask);

    int mynetns = get_netns_fd(getpid());
    int child_netns = get_netns_fd(cmd_pid);

    move_if_to_pid_netns(sock_fd, vpeer, child_netns);

    if (setns(child_netns, CLONE_NEWNET))
        die("Failed to setns for command at pid %d: %m\n", cmd_pid);

    if_up(vpeer, vpeer_addr, netmask);

    if (setns(mynetns, CLONE_NEWNET))
        die("Failed to restore previous net namespace: %m\n");

    close(sock_fd);
}

static void drop_capabilities() {
    cap_t caps;
    cap_value_t cap_list[] = {
        CAP_CHOWN,
        CAP_DAC_OVERRIDE,
        CAP_FSETID,
        CAP_FOWNER,
        CAP_MKNOD,
        CAP_NET_BIND_SERVICE,
        CAP_SETGID,
        CAP_SETUID,
        CAP_SETPCAP,
        CAP_NET_RAW,
        CAP_SYS_CHROOT,
        CAP_KILL,
        CAP_AUDIT_WRITE
    };

    caps = cap_init();

    if (cap_set_flag(caps, CAP_PERMITTED, sizeof(cap_list)/sizeof(cap_list[0]), cap_list, CAP_SET) == -1)
        perror("cap_set_flag permitted");
    if (cap_set_flag(caps, CAP_EFFECTIVE, sizeof(cap_list)/sizeof(cap_list[0]), cap_list, CAP_SET) == -1)
        perror("cap_set_flag effective");
    if (cap_set_flag(caps, CAP_INHERITABLE, sizeof(cap_list)/sizeof(cap_list[0]), cap_list, CAP_SET) == -1)
        perror("cap_set_flag inheritable");

    if (cap_set_proc(caps) == -1) {
        perror("cap_set_proc");
        exit(EXIT_FAILURE);
    }

    cap_free(caps);
}

static void apply_seccomp_profile(const char *profile_path) {
    FILE *f = fopen(profile_path, "r");
    if (!f)
        die("Failed to open seccomp profile %s: %m\n", profile_path);

    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *data = malloc(len + 1);
    fread(data, 1, len, f);
    data[len] = '\0';
    fclose(f);

    struct json_object *root = json_tokener_parse(data);
    if (!root)
        die("Failed to parse seccomp profile %s\n", profile_path);

    const char *default_action_str =
        json_object_get_string(json_object_object_get(root, "defaultAction"));

    uint32_t default_action = SCMP_ACT_ERRNO(EPERM);
    if (default_action_str && strcmp(default_action_str, "SCMP_ACT_ALLOW") == 0)
        default_action = SCMP_ACT_ALLOW;
    else if (default_action_str && strcmp(default_action_str, "SCMP_ACT_KILL") == 0)
        default_action = SCMP_ACT_KILL;

    scmp_filter_ctx ctx = seccomp_init(default_action);
    if (!ctx)
        die("Failed to init seccomp\n");

    struct json_object *syscalls_arr;
    if (json_object_object_get_ex(root, "syscalls", &syscalls_arr)) {
        int n_syscalls = json_object_array_length(syscalls_arr);
        for (int i = 0; i < n_syscalls; i++) {
            struct json_object *entry = json_object_array_get_idx(syscalls_arr, i);
            const char *action_str =
                json_object_get_string(json_object_object_get(entry, "action"));

            uint32_t action = SCMP_ACT_ALLOW;
            if (strcmp(action_str, "SCMP_ACT_ERRNO") == 0)
                action = SCMP_ACT_ERRNO(EPERM);
            else if (strcmp(action_str, "SCMP_ACT_KILL") == 0)
                action = SCMP_ACT_KILL;

            struct json_object *names =
                json_object_object_get(entry, "names");
            int n_names = json_object_array_length(names);

            for (int j = 0; j < n_names; j++) {
                const char *name = json_object_get_string(json_object_array_get_idx(names, j));
                int syscall_nr = seccomp_syscall_resolve_name(name);
                if (syscall_nr == __NR_SCMP_ERROR)
                    fprintf(stderr, "Warning: unknown syscall %s\n", name);
                else
                    seccomp_rule_add(ctx, action, syscall_nr, 0);
            }
        }
    }

    if (seccomp_load(ctx))
        die("Failed to load seccomp filter\n");

    seccomp_release(ctx);
    json_object_put(root);
    free(data);
}

int main(int argc, char **argv){

    struct params params;
    memset(&params, 0, sizeof(struct params));

    parse_args(argc, argv, &params);

    if (params.seccomp_profile) {
        copy_file_to_rootfs(params.seccomp_profile, "rootfs");
    }

    // Create pipe to communicate between main and command process
    if (pipe(params.fd) < 0)
        die("Failed to create pipe: %m");

    // Set clone flags, then clone command process
    int clone_flags =
            SIGCHLD |
            CLONE_NEWUTS | CLONE_NEWUSER |
            CLONE_NEWNS | CLONE_NEWPID | CLONE_NEWNET;
    int cmd_pid = clone(
        cmd_exec, cmd_stack + STACKSIZE, clone_flags, &params);

    if (cmd_pid < 0)
        die("Failed to clone: %m\n");

    // Get the writable end of the pipe
    int pipe = params.fd[1];

    printf("[+] Creating new PID map\n");
    prepare_userns(cmd_pid);
    printf("[+] Applying cgroup restrictions\n");
    prepare_cgroups(cmd_pid);
    printf("[+] Creating new network interfaces\n");
    prepare_netns(cmd_pid);

    // Signal to the command process we're done with setup
    if (write(pipe, "OK", 2) != 2)
        die("Failed to write to pipe: %m");
    if (close(pipe))
        die("Failed to close pipe: %m");

    if (waitpid(cmd_pid, NULL, 0) == -1)
        die("Failed to wait pid %d: %m\n", cmd_pid);

    return 0;
}
