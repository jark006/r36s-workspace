#include "diagnostic.hpp"

#include <cstdio>
#include <string_view>
#include <cstring>

enum Mode {
    SCENE,
    TEXT,
    BENCH,
    PIPELINE
};

static void usage(FILE *stream, const char *program)
{
    fprintf(stream, "Usage: %s [--probe scene|text|bench|pipeline] [--font PATH]\n"
                    "       %s --self-test\n"
                    "  scene  interactive 3D diagnostic (default)\n"
                    "  text   inspect the TrueType font and 2D batch\n"
                    "  bench  measure render, present and texture upload costs\n"
                    "  pipeline  measure runtime 2D batching and 3D render targets\n"
                    "  --font applies to text, bench and pipeline\n",
            program, program);
}

int main(int argc, char **argv)
{
    if (argc == 2 && std::string_view{argv[1]} == "--self-test") {
        const int scene_result = scene_self_test();
        const int probe_result = probe_self_test();
        return scene_result || probe_result;
    }
    if (argc == 2 && (std::string_view{argv[1]} == "--help" || std::string_view{argv[1]} == "-h")) {
        usage(stdout, argv[0]);
        return 0;
    }

    Mode mode = SCENE;
    const char *font = nullptr;
    for (int index = 1; index < argc; ++index) {
        if (std::string_view{argv[index]} == "--probe" && index + 1 < argc) {
            const char *probe = argv[++index];
            if (std::string_view{probe} == "scene") {
                mode = SCENE;
            } else if (std::string_view{probe} == "text") {
                mode = TEXT;
            } else if (std::string_view{probe} == "bench") {
                mode = BENCH;
            } else if (std::string_view{probe} == "pipeline") {
                mode = PIPELINE;
            } else {
                fprintf(stderr, "Unknown probe: %s\n", probe);
                return 2;
            }
        } else if (std::string_view{argv[index]} == "--font" && index + 1 < argc) {
            font = argv[++index];
        } else {
            usage(stderr, argv[0]);
            return 2;
        }
    }
    if (mode == SCENE && font != nullptr) {
        fprintf(stderr, "--font requires --probe text, bench or pipeline\n");
        return 2;
    }
    if (mode == PIPELINE) {
        return pipeline_run(font);
    }
    return mode == SCENE ? scene_run() : probe_run(mode == BENCH, font);
}
