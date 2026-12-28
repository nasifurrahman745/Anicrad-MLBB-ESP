#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

struct Vec3 { float x, y, z; };

static inline uint64_t untag(uint64_t p) {
    return p & 0x00FFFFFFFFFFFFFFULL;
}

class MemReader {
public:
    int fd = -1;
    int pid = -1;

    bool attach(const char* pkg) {
        DIR* dir = opendir("/proc");
        if (!dir) return false;
        struct dirent* ent;
        while ((ent = readdir(dir)) != nullptr) {
            if (ent->d_type != DT_DIR) continue;
            int id = atoi(ent->d_name);
            if (id <= 0) continue;
            std::ifstream f("/proc/" + std::to_string(id) + "/cmdline");
            std::string cmd;
            std::getline(f, cmd, '\0');
            if (cmd == pkg) {
                pid = id;
                break;
            }
        }
        closedir(dir);
        if (pid <= 0) return false;
        std::string mem_path = "/proc/" + std::to_string(pid) + "/mem";
        fd = open(mem_path.c_str(), O_RDWR);
        if (fd < 0) fd = open(mem_path.c_str(), O_RDONLY);
        return fd >= 0;
    }

    bool read_raw(uint64_t addr, void* buf, size_t sz) {
        addr = untag(addr);
        if (fd < 0 || addr < 0x10000000ULL || addr > 0x7FFFFFFFFFFFFFFFULL) return false;
        return pread64(fd, buf, sz, (off64_t)addr) == (ssize_t)sz;
    }

    bool write_raw(uint64_t addr, const void* buf, size_t sz) {
        addr = untag(addr);
        if (fd < 0 || addr < 0x10000000ULL || addr > 0x7FFFFFFFFFFFFFFFULL) return false;
        return pwrite64(fd, buf, sz, (off64_t)addr) == (ssize_t)sz;
    }

    template<typename T>
    T read(uint64_t addr) {
        T val{};
        read_raw(addr, &val, sizeof(T));
        return val;
    }

    uint64_t read64(uint64_t addr) {
        return untag(read<uint64_t>(addr));
    }

    std::string read_il2cpp_str(uint64_t str_ptr) {
        if (!str_ptr) return "";
        int32_t len = read<int32_t>(str_ptr + 0x10);
        if (len <= 0 || len > 48) return "";
        std::vector<uint16_t> u16(len);
        if (!read_raw(str_ptr + 0x14, u16.data(), len * 2)) return "";
        std::string out;
        out.reserve(len);
        for (int i = 0; i < len; ++i) {
            if (u16[i] >= 32 && u16[i] < 127) out.push_back((char)u16[i]);
        }
        return out;
    }
};

struct MapRegion {
    uint64_t start, end;
    std::string perm, name;
};

std::vector<MapRegion> get_maps(int pid) {
    std::vector<MapRegion> res;
    std::ifstream f("/proc/" + std::to_string(pid) + "/maps");
    std::string line;
    while (std::getline(f, line)) {
        MapRegion r;
        char perm[16] = {0}, name[256] = {0};
        if (sscanf(line.c_str(), "%lx-%lx %15s %*s %*s %*s %255s", &r.start, &r.end, perm, name) >= 3) {
            r.perm = perm;
            r.name = name;
            res.push_back(r);
        }
    }
    return res;
}

uint64_t find_static_fields(MemReader& mem, const std::vector<MapRegion>& maps, const char* class_name) {
    std::string needle;
    needle.push_back('\0');
    needle += class_name;
    needle.push_back('\0');

    uint64_t str_addr = 0;
    for (const auto& m : maps) {
        if (m.name.find("global-csharp-metadata.dat") != std::string::npos) {
            size_t sz = m.end - m.start;
            std::vector<char> buf(sz);
            if (mem.read_raw(m.start, buf.data(), sz)) {
                auto it = std::search(buf.begin(), buf.end(), needle.begin(), needle.end());
                if (it != buf.end()) {
                    str_addr = m.start + (it - buf.begin()) + 1;
                    break;
                }
            }
        }
    }
    if (!str_addr) return 0;

    for (const auto& m : maps) {
        if (m.perm.find("rw") == std::string::npos) continue;
        size_t sz = m.end - m.start;
        if (sz == 0 || sz > 100 * 1024 * 1024) continue;
        if (m.name.find("/dev/") != std::string::npos ||
            m.name.find(".so") != std::string::npos ||
            m.name.find(".dex") != std::string::npos ||
            m.name.find(".oat") != std::string::npos) continue;

        std::vector<uint8_t> buf(sz);
        if (!mem.read_raw(m.start, buf.data(), sz)) continue;

        for (size_t off = 0; off + 8 <= sz; off += 8) {
            uint64_t val = untag(*(uint64_t*)(buf.data() + off));
            if (val == str_addr) {
                uint64_t klass = (m.start + off) - 0x10;
                uint64_t sf = mem.read64(klass + 0xb8);
                if (sf > 0x100000000ULL && sf < 0x7FFFFFFFFFFFFFFFULL) {
                    return sf;
                }
            }
        }
    }
    return 0;
}

bool world_to_screen(const Vec3& pos, const float m[16], float w, float h, float& sx, float& sy) {
    float clipX = pos.x * m[0] + pos.y * m[4] + pos.z * m[8] + m[12];
    float clipY = pos.x * m[1] + pos.y * m[5] + pos.z * m[9] + m[13];
    float clipW = pos.x * m[3] + pos.y * m[7] + pos.z * m[11] + m[15];
    if (clipW < 0.01f) return false;
    float ndcX = clipX / clipW;
    float ndcY = clipY / clipW;
    sx = (w * 0.5f) * (1.0f + ndcX);
    sy = (h * 0.5f) * (1.0f - ndcY);
    return true;
}

int main() {
    std::cout << "[Kopa] Waiting for Mobile Legends...\n" << std::flush;
    MemReader mem;
    while (!mem.attach("com.mobile.legends:UnityKillsMe")) {
        sleep(2);
    }
    std::cout << "[Kopa] Attached! PID: " << mem.pid << "\n" << std::flush;

    auto maps = get_maps(mem.pid);
    uint64_t bm_sf = find_static_fields(mem, maps, "BattleManager");
    uint64_t gm_sf = find_static_fields(mem, maps, "GameMethod");
    std::cout << "[Kopa] BattleManager sf: 0x" << std::hex << bm_sf
              << " | GameMethod sf: 0x" << gm_sf << std::dec << "\n" << std::flush;

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    addr.sin_port = htons(45678);
    bind(srv, (sockaddr*)&addr, sizeof(addr));
    listen(srv, 4);
    fcntl(srv, F_SETFL, O_NONBLOCK);

    int client_fd = -1;
    float screen_w = 2400.0f, screen_h = 1080.0f;

    float drone_scale = 1.0f;
    uint64_t last_sf = 0;
    Vec3 base_offset = {0, 0, 0};
    bool has_base = false;
    bool drone_active = false;

    while (true) {
        if (client_fd < 0) {
            client_fd = accept(srv, nullptr, nullptr);
            if (client_fd >= 0) {
                fcntl(client_fd, F_SETFL, O_NONBLOCK);
                std::cout << "[Kopa] Overlay connected!\n" << std::flush;
            }
        }

        if (client_fd >= 0) {
            char rbuf[128];
            ssize_t n = recv(client_fd, rbuf, sizeof(rbuf) - 1, MSG_DONTWAIT);
            if (n > 0) {
                rbuf[n] = '\0';
                char* pos = std::strstr(rbuf, "DRONE:");
                while (pos) {
                    float val = 1.0f;
                    if (sscanf(pos + 6, "%f", &val) == 1 && val >= 1.0f && val <= 3.0f) {
                        drone_scale = val;
                    }
                    pos = std::strstr(pos + 6, "DRONE:");
                }
            }
        }

        uint64_t bm_inst = bm_sf ? mem.read64(bm_sf + 0x0) : 0;
        uint64_t smooth_follow = gm_sf ? mem.read64(gm_sf + 0x10) : 0;
        uint64_t main_cam = smooth_follow ? mem.read64(smooth_follow + 0x48) : (gm_sf ? mem.read64(gm_sf + 0x8) : 0);
        uint64_t native_cam = main_cam ? mem.read64(main_cam + 0x10) : 0;

        if (smooth_follow) {
            if (smooth_follow != last_sf) {
                Vec3 cur = mem.read<Vec3>(smooth_follow + 0x8c);
                if (std::fabs(cur.y) > 1.0f && std::fabs(cur.y) < 100.0f) {
                    base_offset = cur;
                    has_base = true;
                    last_sf = smooth_follow;
                }
            }
            if (has_base) {
                if (drone_scale > 1.01f) {
                    Vec3 scaled = {
                        base_offset.x * drone_scale,
                        base_offset.y * drone_scale,
                        base_offset.z * drone_scale
                    };
                    mem.write_raw(smooth_follow + 0x8c, &scaled, sizeof(Vec3));
                    drone_active = true;
                } else if (drone_active) {
                    mem.write_raw(smooth_follow + 0x8c, &base_offset, sizeof(Vec3));
                    drone_active = false;
                }
            }
        }

        std::ostringstream out;
        if (bm_inst && native_cam) {
            float mat[16] = {0};
            mem.read_raw(native_cam + 0xd4, mat, sizeof(mat));

            uint64_t plist = mem.read64(bm_inst + 0x70);
            uint64_t items = plist ? mem.read64(plist + 0x10) : 0;
            int32_t count = plist ? mem.read<int32_t>(plist + 0x18) : 0;
            if (count > 12) count = 12;

            for (int i = 0; i < count; ++i) {
                uint64_t p = mem.read64(items + 0x20 + i * 8);
                if (!p) continue;
                uint8_t dead = mem.read<uint8_t>(p + 0xcd);
                if (dead) continue;

                int32_t camp = mem.read<int32_t>(p + 0xd8);
                int32_t hp = mem.read<int32_t>(p + 0x1b4);
                int32_t hp_max = mem.read<int32_t>(p + 0x1b8);
                Vec3 pos = mem.read<Vec3>(p + 0x2a8);
                std::string name = mem.read_il2cpp_str(mem.read64(p + 0x928));

                float sx = 0, sy = 0;
                if (world_to_screen(pos, mat, screen_w, screen_h, sx, sy)) {
                    out << name << "," << camp << "," << hp << "," << hp_max << ","
                        << (int)sx << "," << (int)sy << ";";
                }
            }
        }

        out << "\n";
        std::string payload = out.str();

        if (client_fd >= 0) {
            if (send(client_fd, payload.c_str(), payload.size(), MSG_NOSIGNAL) < 0) {
                close(client_fd);
                client_fd = -1;
            }
        }
        usleep(16000);
    }
    return 0;
}
