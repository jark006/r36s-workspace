#include "r36s_runtime.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <span>
#include <utility>
#include <string_view>
#include <vector>

#include <Eigen/QR>
#include <absl/container/btree_map.h>
#include <absl/strings/str_cat.h>
#include <cgltf.h>
#include <glm/gtc/matrix_transform.hpp>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <pl_mpeg.h>
#include <stb_image.h>
#include <stb_image_write.h>

#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

namespace {

constexpr int width = 640;
constexpr int height = 480;
using Path = std::filesystem::path;

bool check_image()
{
    constexpr std::array<unsigned char, 6> pixels{255, 0, 0, 0, 128, 0};
    std::vector<unsigned char> png;
    const auto append = [](void *output, void *data, int size) {
        auto &bytes = *static_cast<std::vector<unsigned char> *>(output);
        const auto *begin = static_cast<const unsigned char *>(data);
        bytes.insert(bytes.end(), begin, begin + size);
    };
    if (!stbi_write_png_to_func(append, &png, 2, 1, 3, pixels.data(), 6)) {
        return false;
    }
    int image_width{}, image_height{}, channels{};
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> decoded{
        stbi_load_from_memory(png.data(), static_cast<int>(png.size()), &image_width, &image_height, &channels, 3),
        stbi_image_free};
    if (!decoded || image_width != 2 || image_height != 1 ||
        !std::equal(pixels.begin(), pixels.end(), decoded.get())) {
        return false;
    }

    cv::Mat gray;
    cv::cvtColor(cv::Mat(1, 2, CV_8UC3, decoded.get()), gray, cv::COLOR_RGB2GRAY);
    return gray.at<unsigned char>(0, 0) == 76 && gray.at<unsigned char>(0, 1) == 75;
}

bool check_audio(const Path &path)
{
    int channels{}, rate{};
    short *samples{};
    const int frames = stb_vorbis_decode_filename(path.c_str(), &channels, &rate, &samples);
    const std::unique_ptr<short, decltype(&std::free)> pcm{samples, std::free};
    return pcm && frames == 2205 && channels == 1 && rate == 22050 &&
        std::ranges::any_of(std::span{pcm.get(), static_cast<size_t>(frames)},
                            [](short value) { return value > 1000; });
}

bool check_math()
{
    Eigen::Matrix<float, 3, 2> design;
    design << 1, 0, 1, 1, 1, 2;
    const Eigen::Vector3f samples{2, 5, 8};
    const Eigen::Vector2f fit = design.colPivHouseholderQr().solve(samples);

    absl::btree_map<std::string_view, int> attributes;
    attributes.emplace("POSITION", 0);
    attributes.emplace("NORMAL", 1);
    const auto attribute_name = absl::StrCat("NOR", "MAL");
    return fit.isApprox(Eigen::Vector2f{2, 3}) && attributes.at(std::string_view{attribute_name}) == 1 &&
        !attributes.contains("COLOR_0");
}

bool draw_model(const Path &path, cv::Mat &image)
{
    cgltf_data *parsed{};
    const cgltf_options options{};
    if (cgltf_parse_file(&options, path.c_str(), &parsed) != cgltf_result_success) {
        return false;
    }
    const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> model{parsed, cgltf_free};
    if (cgltf_load_buffers(&options, model.get(), path.c_str()) != cgltf_result_success ||
        cgltf_validate(model.get()) != cgltf_result_success || model->meshes_count != 1 ||
        model->meshes[0].primitives_count != 1) {
        return false;
    }
    const auto &primitive = model->meshes[0].primitives[0];
    const auto *positions = cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
    if (!positions || positions->count != 3 || positions->type != cgltf_type_vec3) {
        return false;
    }

    const auto transform = glm::rotate(glm::mat4{1.0f}, glm::radians(20.0f), glm::vec3{0, 0, 1});
    std::array<cv::Point, 3> triangle{};
    for (size_t index = 0; index < triangle.size(); ++index) {
        std::array<float, 3> vertex{};
        if (!cgltf_accessor_read_float(positions, index, vertex.data(), vertex.size())) {
            return false;
        }
        const auto screen = transform * glm::vec4{vertex[0], vertex[1], vertex[2], 1};
        triangle[index] = {480 + cvRound(100 * screen.x), 240 - cvRound(100 * screen.y)};
    }
    cv::fillConvexPoly(image, triangle.data(), static_cast<int>(triangle.size()),
                       cv::Scalar{32, 224, 188}, cv::LINE_AA);
    return image.at<cv::Vec3b>(240, 480)[1] == 224;
}

bool draw_video(const Path &path, cv::Mat &image)
{
    const std::unique_ptr<plm_t, decltype(&plm_destroy)> video{
        plm_create_with_filename(path.c_str()), plm_destroy};
    if (!video) {
        return false;
    }
    plm_set_audio_enabled(video.get(), false);
    auto *frame = plm_decode_video(video.get());
    if (!frame || frame->width != 160 || frame->height != 120) {
        return false;
    }

    cv::Mat rgb(120, 160, CV_8UC3);
    plm_frame_to_rgb(frame, rgb.data, 160 * 3);
    cv::Scalar mean, deviation;
    cv::meanStdDev(rgb, mean, deviation);
    cv::resize(rgb, image(cv::Rect{16, 132, 288, 216}), cv::Size{288, 216}, 0, 0, cv::INTER_LINEAR);
    return deviation[0] > 20;
}

bool capture(SDL_Renderer &renderer, const char *path)
{
    int output_width{}, output_height{};
    if (SDL_GetRendererOutputSize(&renderer, &output_width, &output_height) != 0) {
        return false;
    }
    const r36s::SdlPtr<SDL_Surface, SDL_FreeSurface> frame{
        SDL_CreateRGBSurfaceWithFormat(0, output_width, output_height, 32, SDL_PIXELFORMAT_RGBA32)};
    return frame &&
        SDL_RenderReadPixels(&renderer, nullptr, SDL_PIXELFORMAT_RGBA32, frame->pixels, frame->pitch) == 0 &&
        SDL_SaveBMP(frame.get(), path) == 0;
}

bool present(const cv::Mat &image)
{
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        return false;
    }
    Uint32 window_flags = SDL_WINDOW_SHOWN;
#ifdef R36S_TARGET
    window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    constexpr Uint32 renderer_flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC;
#else
    constexpr Uint32 renderer_flags = 0; // Also supports the dummy video driver used by host smoke tests.
#endif
    const r36s::SdlPtr<SDL_Window, SDL_DestroyWindow> window{
        SDL_CreateWindow("R36S Media Test", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                         width, height, window_flags)};
    if (!window) {
        return false;
    }
    const r36s::SdlPtr<SDL_Renderer, SDL_DestroyRenderer> renderer{
        SDL_CreateRenderer(window.get(), -1, renderer_flags)};
    const r36s::SdlPtr<SDL_Surface, SDL_FreeSurface> source{
        SDL_CreateRGBSurfaceWithFormatFrom(image.data, width, height, 24,
                                           static_cast<int>(image.step), SDL_PIXELFORMAT_RGB24)};
    if (!renderer || !source) {
        return false;
    }
    const r36s::SdlPtr<SDL_Texture, SDL_DestroyTexture> texture{
        SDL_CreateTextureFromSurface(renderer.get(), source.get())};
    SDL_RendererInfo renderer_info{};
    if (!texture || SDL_GetRendererInfo(renderer.get(), &renderer_info) != 0) {
        return false;
    }
    std::printf("display: %s / %s\n", SDL_GetCurrentVideoDriver(), renderer_info.name);

    const auto options = r36s::run_options();
    r36s::InputDevice input;
    int remaining = options.frames;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                return true;
            }
            input.handle_event(event);
        }
        const auto &buttons = input.end_frame();
        if (buttons.pressed[r36s::Action::Back] || buttons.pressed[r36s::Action::Quit]) {
            return true;
        }
        if (SDL_RenderCopy(renderer.get(), texture.get(), nullptr, nullptr) != 0) {
            return false;
        }
        const bool last_frame = remaining > 0 && --remaining == 0;
        if (last_frame && options.screenshot && !capture(*renderer, options.screenshot)) {
            return false;
        }
        SDL_RenderPresent(renderer.get());
        if (last_frame) {
            return true;
        }
        if (!(renderer_info.flags & SDL_RENDERER_PRESENTVSYNC)) {
            SDL_Delay(16);
        }
    }
}

} // namespace

int main(int argc, char **argv)
{
    const bool self_test = argc == 2 && std::string_view{argv[1]} == "--self-test";
    if (argc != 1 && !self_test) {
        std::printf("usage: %s [--self-test]\n", argv[0]);
        return argc == 2 && std::string_view{argv[1]} == "--help" ? 0 : 2;
    }

    const r36s::SdlSession sdl;
    const std::unique_ptr<char, decltype(&SDL_free)> base{SDL_GetBasePath(), SDL_free};
    if (!sdl || !base) {
        return 1;
    }
    const Path assets{base.get()};
    cv::Mat image(height, width, CV_8UC3, cv::Scalar{12, 20, 32});
    const std::array results{
        std::pair{"stb image and OpenCV", check_image()},
        std::pair{"stb Vorbis", check_audio(assets / "test-tone.ogg")},
        std::pair{"cgltf and GLM", draw_model(assets / "triangle.gltf", image)},
        std::pair{"pl_mpeg", draw_video(assets / "test-pattern.mpg", image)},
        std::pair{"Eigen and Abseil", check_math()},
    };
    bool ok = true;
    for (const auto &[name, passed] : results) {
        std::printf("%s: %s\n", name, passed ? "PASS" : "FAIL");
        ok &= passed;
    }
    if (ok && !self_test && !present(image)) {
        std::fprintf(stderr, "display: %s\n", SDL_GetError());
        ok = false;
    }
    return ok ? 0 : 1;
}
