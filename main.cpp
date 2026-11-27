// OBJ viewer in Vulkan
// Controls: left drag = rotate | scroll = zoom | O = open another OBJ | Esc = quit
// Usage: main.exe [file.obj]   (without an argument, a file picker opens)

#define NOMINMAX  // before anything that includes windows.h

#include "Engine/Window.hpp"
#include "Engine/VulkanContext.hpp"
#include "Engine/Swapchain.hpp"
#include "Engine/Pipeline.hpp"
#include "Engine/MeshBuffer.hpp"
#include "Engine/Renderer.hpp"
#include "Engine/Camera.hpp"
#include "ObjProjector/ObjLoader.hpp"

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include "ObjProjector/ObjFilePicker.hpp"
#endif

#include <filesystem>
#include <iostream>
#include <optional>

static std::optional<std::filesystem::path> pickFile(Window& window) {
#ifdef _WIN32
    return ObjFilePicker::openObj(glfwGetWin32Window(window.handle()));
#else
    (void)window;
    return std::nullopt;  // no picker outside Windows: pass the path as an argument
#endif
}

static bool loadObj(const std::filesystem::path& path, MeshBuffer& meshBuffer, Window& window) {
    auto mesh = ObjLoader::load(path);
    if (!mesh || mesh->faces.empty()) {
        std::cerr << "Cannot load (or empty file): " << path.string() << "\n";
        return false;
    }
    meshBuffer.upload(*mesh);

    std::string title = "OBJ Viewer - " + path.filename().string() + " (" +
                        std::to_string(mesh->vertices.size()) + " vertices, " +
                        std::to_string(meshBuffer.triangleCount()) + " triangles)";
    window.setTitle(title);
    std::cout << title << "\n";
    return true;
}

int main(int argc, char** argv) {
    try {
        // Creation order = dependency order.
        // C++ destroys locals in reverse order -> renderer first, window last.
        Window        window(1280, 720, "OBJ Viewer");
        VulkanContext ctx(window);
        Swapchain     swapchain(ctx, window);
        Pipeline      pipeline(ctx, swapchain.renderPass(), "shaders/vert.spv", "shaders/frag.spv");
        MeshBuffer    meshBuffer(ctx);
        Renderer      renderer(ctx, swapchain);
        Camera        camera;

        std::optional<std::filesystem::path> path;
        if (argc > 1) path = std::filesystem::path(argv[1]);
        else          path = pickFile(window);

        if (!path) {
            std::cout << "No file selected.\n";
            return 0;
        }
        loadObj(*path, meshBuffer, window);

        while (!window.shouldClose()) {
            window.pollEvents();
            camera.update(window);

            if (window.consumeOpenRequest())
                if (auto p = pickFile(window))
                    loadObj(*p, meshBuffer, window);

            renderer.drawFrame(window, pipeline, meshBuffer, camera);
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
