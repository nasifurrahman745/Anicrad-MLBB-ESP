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

        // Overlay থেকে Drone View স্কেল রিসিভ করা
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

        // Drone View অ্যাপ্লাই (__offSetPos at SmoothFollow + 0x8c)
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
        usleep(16000); // ~60 FPS
    }
    return 0;
}
