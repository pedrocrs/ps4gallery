#include "gallery.hpp"

#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <orbis/NetCtl.h>
#include <pthread.h>
#include <sstream>

#include <libjbc.h>

#include "graphics.h"

std::stringstream debugLogStream;

namespace {
constexpr std::uint16_t port = 1234;

void* serve(void* context)
{
    auto& gallery = *static_cast<Gallery*>(context);
    for (;;) gallery.serve_once();
}

bool console_ip(OrbisNetCtlInfo& info)
{
    in_addr address {};
    return sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_IP_ADDRESS, &info) == 0
        && inet_pton(AF_INET, info.ip_address, &address) == 1
        && address.s_addr != INADDR_ANY;
}
}

int main()
{
    // The SDK scene lives for the lifetime of this process.
    auto& scene = *new Scene2D(1920, 1080, 4);
    if (!scene.Init(32 * 1024 * 1024, 2)) return 1;
    scene.SetActiveFrameBuffer(0);

    constexpr char font[] = "/app0/assets/fonts/Gontserrat-Regular.ttf";
    FT_Face title_font {};
    FT_Face text_font {};
    if (!scene.InitFont(&title_font, font, 92) || !scene.InitFont(&text_font, font, 44)) return 1;

    // Leave the mini-app sandbox so the process can read the capture folders
    // and open a listening socket. This needs a jailbroken kernel (HEN).
    // Without it the calls fail and the app keeps its normal, limited
    // permissions, in which case the server usually cannot bind its port.
    jbc_cred cred {};
    if (jbc_get_cred(&cred) == 0) {
        jbc_cred root = cred;
        if (jbc_jailbreak_cred(&root) == 0) jbc_set_cred(&root);
    }

    sceNetCtlInit();
    Gallery gallery;
    const bool catalog_ready = gallery.load(
        {"/user/av_contents", "/user/av_contents/photo/NPXS20001",
         "/av_contents", "/av_contents/photo/NPXS20001"},
        {"/user/av_contents/video", "/user/av_contents/video/NPXS20001",
         "/av_contents/video", "/av_contents/video/NPXS20001"});
    pthread_t workers[3] {};
    char heading[] = "PS4 Gallery 1.09";
    char instruction[] = "Abra o endereco no celular ou PC na mesma rede.";
    char address[48] = {};
    char status[160] = {};
    char detail[160] = {};

    bool listening = false;
    if (gallery.start("0.0.0.0", port)) {
        for (auto& worker : workers) {
            if (pthread_create(&worker, nullptr, serve, &gallery) != 0) break;
            listening = true;
        }
    }
    if (!listening) {
        const char* error = gallery.error().empty() ? "Falha ao iniciar o servidor." : gallery.error().c_str();
        std::snprintf(status, sizeof(status), "%.68s", error);
    } else if (!catalog_ready) {
        std::snprintf(status, sizeof(status), "%.64s", gallery.catalog_error().c_str());
    } else {
        std::snprintf(status, sizeof(status), "%zu foto(s) e %zu video(s)", gallery.photo_count(), gallery.video_count());
        if (!gallery.video_error().empty()) {
            std::snprintf(detail, sizeof(detail), "Videos: %.54s", gallery.video_error().c_str());
        }
    }

    const Color background {17, 23, 34};
    const Color foreground {243, 245, 251};
    const Color blue {149, 191, 255};
    int frame = 1;
    for (;;) {
        char next_address[sizeof(address)] = {};
        if (listening) {
            OrbisNetCtlInfo info {};
            if (console_ip(info)) {
                std::snprintf(next_address, sizeof(next_address), "http://%s:%u", info.ip_address, static_cast<unsigned>(port));
            } else {
                std::snprintf(next_address, sizeof(next_address), "Conecte o PS4 a rede local.");
            }
        }
        if (frame != 1 && std::strcmp(address, next_address) == 0) {
            sceKernelUsleep(1000000);
            continue;
        }
        std::memcpy(address, next_address, sizeof(address));
        scene.FrameBufferFill(background);
        scene.DrawText(heading, title_font, 160, 300, background, foreground);
        if (listening) {
            scene.DrawText(address, text_font, 160, 470, background, blue);
            scene.DrawText(instruction, text_font, 160, 560, background, foreground);
        }
        scene.DrawText(status, text_font, 160, 670, background, foreground);
        if (detail[0]) scene.DrawText(detail, text_font, 160, 735, background, foreground);
        scene.SubmitFlip(frame);
        scene.FrameWait(frame);
        scene.FrameBufferSwap();
        ++frame;
    }
}
