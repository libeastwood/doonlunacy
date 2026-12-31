#pragma once

#ifdef __linux__
#include <cstdlib>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace BattleObserver {
// One private directory per SDL session. A request grants one frame of
// credit. No backlog, no waiting for a reader and no partial frame reads.
class Mailbox {
    int dir = -1;
public:
    explicit Mailbox(const char* path) {
        if (!path || *path != '/') return;
        int fd = open(path, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
        if (fd < 0) return;
        struct stat st{};
        if (fstat(fd, &st) == 0 && st.st_uid == geteuid() && !(st.st_mode & 0077))
            dir = fd;
        else close(fd);
    }
    Mailbox(const Mailbox&) = delete;
    Mailbox& operator=(const Mailbox&) = delete;
    ~Mailbox() { if (dir >= 0) close(dir); }

    template<class Encode>
    bool pump(Encode encode) {
        if (dir < 0) return true;
        struct stat marker{};
        const bool fresh = fstatat(dir, "reset", &marker, AT_SYMLINK_NOFOLLOW) == 0;
        if (fresh) {
            unlinkat(dir, "next", 0);
            unlinkat(dir, "frame", 0);
            if (unlinkat(dir, "reset", 0) != 0) return false;
        } else if (unlinkat(dir, "next", 0) != 0) return true;

        const std::string frame = encode(fresh);
        int fd = openat(dir, "writing", O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (fd < 0) return false;
        size_t done = 0;
        while (done < frame.size()) {
            const auto count = write(fd, frame.data()+done, frame.size()-done);
            if (count <= 0) break;
            done += count;
        }
        if (close(fd) == 0 && done == frame.size() &&
            renameat(dir, "writing", dir, "frame") == 0) return true;
        unlinkat(dir, "writing", 0);
        return false;
    }
};
}
#endif
