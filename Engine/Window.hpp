#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <stdexcept>
#include <string>
#include <utility>

// GLFW window + input (mouse, keyboard, resize).
class Window {
public:
    Window(int width, int height, const std::string& title) {
        if (!glfwInit())
            throw std::runtime_error("glfwInit failed");

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        handle_ = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
        if (!handle_) {
            glfwTerminate();
            throw std::runtime_error("cannot create window");
        }

        glfwSetWindowUserPointer(handle_, this);
        glfwSetFramebufferSizeCallback(handle_, [](GLFWwindow* w, int, int) {
            self(w)->resized_ = true;
        });
        glfwSetKeyCallback(handle_, [](GLFWwindow* w, int key, int, int action, int) {
            if (action != GLFW_PRESS) return;
            if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(w, GLFW_TRUE);
            if (key == GLFW_KEY_O) self(w)->openRequested_ = true;
        });
        glfwSetScrollCallback(handle_, [](GLFWwindow* w, double, double dy) {
            self(w)->scroll_ += static_cast<float>(dy);
        });
    }

    ~Window() {
        glfwDestroyWindow(handle_);
        glfwTerminate();
    }

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    GLFWwindow* handle() const { return handle_; }
    bool shouldClose() const   { return glfwWindowShouldClose(handle_); }
    void pollEvents()          { glfwPollEvents(); }
    void setTitle(const std::string& title) { glfwSetWindowTitle(handle_, title.c_str()); }

    VkExtent2D framebufferSize() const {
        int w, h;
        glfwGetFramebufferSize(handle_, &w, &h);
        return {static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
    }

    // Blocks while the window is minimized (size 0)
    void waitWhileMinimized() const {
        VkExtent2D size = framebufferSize();
        while (size.width == 0 || size.height == 0) {
            glfwWaitEvents();
            size = framebufferSize();
        }
    }

    // "consume" = returns the value and resets it
    bool  consumeResized()     { return std::exchange(resized_, false); }
    bool  consumeOpenRequest() { return std::exchange(openRequested_, false); }
    float consumeScroll()      { return std::exchange(scroll_, 0.0f); }

    bool leftMouseDown() const {
        return glfwGetMouseButton(handle_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    }
    void cursorPos(double& x, double& y) const { glfwGetCursorPos(handle_, &x, &y); }

private:
    static Window* self(GLFWwindow* w) { return static_cast<Window*>(glfwGetWindowUserPointer(w)); }

    GLFWwindow* handle_ = nullptr;
    bool resized_ = false;
    bool openRequested_ = false;
    float scroll_ = 0.0f;
};
