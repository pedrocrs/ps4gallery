#include "gallery.hpp"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <thread>

namespace {
std::atomic<bool> running {true};
static_assert(std::atomic<bool>::is_always_lock_free);
void stop(int) { running.store(false, std::memory_order_relaxed); }
}

int main(int argc, char** argv)
{
    if (argc < 2 || argc > 3) {
        std::fprintf(stderr, "Uso: %s PASTA_DE_CAPTURAS [IPV4]\n", argv[0]);
        return 2;
    }
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    std::signal(SIGPIPE, SIG_IGN);

    Gallery gallery;
    if (!gallery.load({argv[1]}, {argv[1]})) std::fprintf(stderr, "%s\n", gallery.catalog_error().c_str());
    const char* address = argc == 3 ? argv[2] : "127.0.0.1";
    if (!gallery.start(address, 1234)) {
        std::fprintf(stderr, "%s\n", gallery.error().c_str());
        return 1;
    }
    std::printf("http://%s:1234 (%zu fotos, %zu videos)\n", address, gallery.photo_count(), gallery.video_count());
    std::fflush(stdout);
    const auto serve = [&] {
        while (running.load(std::memory_order_relaxed)) gallery.serve_once();
    };
    std::thread second(serve);
    std::thread third(serve);
    serve();
    second.join();
    third.join();
}
