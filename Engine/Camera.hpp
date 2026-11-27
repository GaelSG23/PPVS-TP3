#pragma once

#include "Glm.hpp"
#include "Window.hpp"

#include <algorithm>

// Sent to the vertex shader as a push constant
struct CameraMatrices {
    glm::mat4 mvp;
    glm::mat4 model;
};

// Orbit camera: left drag = rotate the model, scroll = zoom.
class Camera {
public:
    void update(Window& window) {
        double x, y;
        window.cursorPos(x, y);
        bool pressed = window.leftMouseDown();
        if (pressed && dragging_) {
            yaw_   += static_cast<float>(x - lastX_) * 0.01f;
            pitch_ += static_cast<float>(y - lastY_) * 0.01f;
            pitch_ = std::clamp(pitch_, -1.5f, 1.5f);
        }
        dragging_ = pressed;
        lastX_ = x;
        lastY_ = y;

        float scroll = window.consumeScroll();
        if (scroll != 0.0f)
            distance_ = std::clamp(distance_ * (scroll > 0 ? 0.9f : 1.1f), 0.5f, 50.0f);
    }

    CameraMatrices matrices(float aspect) const {
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), pitch_, glm::vec3(1, 0, 0));
        model = glm::rotate(model, yaw_, glm::vec3(0, 1, 0));

        glm::mat4 view = glm::lookAt(glm::vec3(0, 0, distance_), glm::vec3(0), glm::vec3(0, 1, 0));

        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.01f, 100.0f);
        proj[1][1] *= -1;  // Vulkan: Y points down

        return {proj * view * model, model};
    }

private:
    float yaw_ = 0.6f, pitch_ = 0.4f, distance_ = 5.0f;
    double lastX_ = 0, lastY_ = 0;
    bool dragging_ = false;
};
