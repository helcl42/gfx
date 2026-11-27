#include <gfx/gfx.h>

#include <stdio.h>
#include <string.h>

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
    printf("Clients connect with GFX_REMOTE=<this host>:<port> and --backend remote.\n");
    printf("Anyone who can connect runs GPU work here, so serve other networks only where you trust them.\n\n");
    printf("Usage: %s [options]\n", program);
    printf("  --backend [vulkan|webgpu]  GPU API to render with (default vulkan)\n");
    printf("  --listen <address>         host:port to serve (default %s, this machine only;\n", DEFAULT_ADDRESS);
    printf("                             0.0.0.0:7380 serves every network)\n");
}

int main(int argc, char** argv)
{
    GfxBackend backend = GFX_BACKEND_VULKAN;
    const char* address = DEFAULT_ADDRESS;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--backend") == 0 && i + 1 < argc) {
            const char* name = argv[++i];
            if (strcmp(name, "vulkan") == 0) {
                backend = GFX_BACKEND_VULKAN;
            } else if (strcmp(name, "webgpu") == 0) {
                backend = GFX_BACKEND_WEBGPU;
            } else {
                fprintf(stderr, "Unknown backend: %s\n", name);
                return 1;
            }
        } else if (strcmp(argv[i], "--listen") == 0 && i + 1 < argc) {
            address = argv[++i];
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
    const GfxResult result = gfxServeRemote(backend, address);
    fprintf(stderr, "Serving stopped: %s\n", gfxResultToString(result));
    return 1;
}
