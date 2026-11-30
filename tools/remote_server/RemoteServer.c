#include <gfx/gfx.h>

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

#define DEFAULT_ADDRESS "127.0.0.1:7380"

static void logCallback(GfxLogLevel level, const char* message, void* userData)
{
    (void)userData;
    if (level == GFX_LOG_LEVEL_DEBUG) {
        return;
    }
    FILE* stream = level == GFX_LOG_LEVEL_ERROR ? stderr : stdout;
    fprintf(stream, "%s\n", message);
    fflush(stream);
}

static void printHelp(const char* program)
{
    printf("Runs the gfx calls of remote-backend clients on this machine's GPU.\n");
    printf("Clients connect with --backend remote --remote <this host>:<port>, or GFX_REMOTE set to the same.\n");
    printf("Whoever connects with the token runs GPU work here; it travels unencrypted, so serve only networks you trust.\n\n");
    printf("Usage: %s [options]\n", program);
    printf("  --backend [vulkan|webgpu]  GPU API to render with (default vulkan)\n");
    printf("  --listen <address>         host:port to serve (default %s, this machine only;\n", DEFAULT_ADDRESS);
    printf("                             0.0.0.0:7380 serves every network)\n");
    printf("  --token <token>            Refuse clients without this token (default: take any client)\n");
}

int main(int argc, char** argv)
{
    GfxRemoteServerDescriptor descriptor = {
        .sType = GFX_STRUCTURE_TYPE_REMOTE_SERVER_DESCRIPTOR,
        .backend = GFX_BACKEND_VULKAN,
        .address = DEFAULT_ADDRESS,
    };
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--backend") == 0 && i + 1 < argc) {
            const char* name = argv[++i];
            if (strcmp(name, "vulkan") == 0) {
                descriptor.backend = GFX_BACKEND_VULKAN;
            } else if (strcmp(name, "webgpu") == 0) {
                descriptor.backend = GFX_BACKEND_WEBGPU;
            } else {
                fprintf(stderr, "Unknown backend: %s\n", name);
                return 1;
            }
        } else if (strcmp(argv[i], "--listen") == 0 && i + 1 < argc) {
            descriptor.address = argv[++i];
        } else if (strcmp(argv[i], "--token") == 0 && i + 1 < argc) {
            descriptor.token = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0) {
            printHelp(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            printHelp(argv[0]);
            return 1;
        }
    }

    gfxSetLogCallback(logCallback, NULL);
    GfxRemoteServer server = NULL;
    const GfxResult result = gfxCreateRemoteServer(&descriptor, &server);
    if (result != GFX_RESULT_SUCCESS) {
        fprintf(stderr, "Cannot serve %s: %s\n", descriptor.address, gfxResultToString(result));
        return 1;
    }
    // Serves until the process is stopped
    for (;;) {
#ifdef _WIN32
        Sleep(INFINITE);
#else
        pause();
#endif
    }
}
