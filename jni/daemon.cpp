#include <iostream>
#include <vector>
#include <cstring>
#include <unistd.h>
#include <dirent.h>
#include <fstream>
#include <sys/uio.h>
#include <sys/socket.h>
#include <sys/un.h>
#include "offsets.h"

struct Vector3 { float x, y, z; };
struct Matrix4x4 { float m[16]; };

struct PlayerData {
    float x, y, z;
    int hp, hpMax;
    bool isDead;
    char name[32];
};

struct ESPPacket {
    int count;
    float viewMatrix[16];
    PlayerData players[10];
};

pid_t get_mlbb_pid() {
    DIR* dir = opendir("/proc");
    if (!dir) return -1;
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        int pid = atoi(entry->d_name);
        if (pid <= 0) continue;
        std::ifstream cmd("/proc/" + std::string(entry->d_name) + "/cmdline");
        std::string line;
        std::getline(cmd, line, '\0');
        if (line == "com.mobile.legends:UnityKillsMe") {
            closedir(dir);
            return pid;
        }
    }
    closedir(dir);
    return -1;
}

template<typename T>
bool vm_read(pid_t pid, uintptr_t addr, T& out) {
    if (addr < 0x10000) return false;
    struct iovec local{ &out, sizeof(T) };
    struct iovec remote{ reinterpret_cast<void*>(addr), sizeof(T) };
    return process_vm_readv(pid, &local, 1, &remote, 1, 0) == sizeof(T);
}

bool vm_read_buf(pid_t pid, uintptr_t addr, void* buf, size_t size) {
    if (addr < 0x10000) return false;
    struct iovec local{ buf, size };
    struct iovec remote{ reinterpret_cast<void*>(addr), size };
    return process_vm_readv(pid, &local, 1, &remote, 1, 0) == (ssize_t)size;
}

void read_il2cpp_string(pid_t pid, uintptr_t strPtr, char* out, int maxLen) {
    memset(out, 0, maxLen);
    if (!strPtr) return;
    int32_t len = 0;
    if (!vm_read(pid, strPtr + 0x10, len) || len <= 0 || len > 64) return;
    if (len >= maxLen) len = maxLen - 1;
    uint16_t utf16[64] = {0};
    if (vm_read_buf(pid, strPtr + 0x14, utf16, len * 2)) {
        for (int i = 0; i < len; i++) out[i] = (char)(utf16[i] & 0xFF);
    }
}

int main() {
    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path + 1, "anicrad_mlbb_esp");
    socklen_t len = offsetof(struct sockaddr_un, sun_path) + strlen("anicrad_mlbb_esp") + 1;

    if (bind(server_fd, (struct sockaddr*)&addr, len) < 0) return 1;
    listen(server_fd, 1);

    std::cout << "[Anicrad Daemon] Waiting for Overlay APK...\n";
    int client_fd = accept(server_fd, nullptr, nullptr);

    while (true) {
        pid_t pid = get_mlbb_pid();
        if (pid <= 0) { usleep(500000); continue; }

        ESPPacket pkt{};
        if (send(client_fd, &pkt, sizeof(pkt), MSG_NOSIGNAL) <= 0) {
            close(client_fd);
            client_fd = accept(server_fd, nullptr, nullptr);
        }
        usleep(16000);
    }
    return 0;
}
