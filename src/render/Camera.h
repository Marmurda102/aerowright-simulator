#pragma once
// The camera in the 3D view. It circles around the design. z is up, and the wind blows along +x.

#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace aw {

// Which way to look from: yaw goes around the design (0 = at the nose), pitch is how high up. In
// degrees.
struct ViewAngles {
    float yaw = 0.0f, pitch = 0.0f;
};

namespace views {
inline constexpr ViewAngles kFront{0.0f, 0.0f};     // at the nose
inline constexpr ViewAngles kBack{180.0f, 0.0f};
inline constexpr ViewAngles kLeft{90.0f, 0.0f};     // the plane's left; the wind goes left to right
inline constexpr ViewAngles kRight{-90.0f, 0.0f};
inline constexpr ViewAngles kTop{90.0f, 90.0f};     // nose to the left, as in the tunnel's Top view
inline constexpr ViewAngles kBottom{90.0f, -90.0f};
inline constexpr ViewAngles kIsometric{45.0f, 35.264f};  // all three directions look equally short
inline constexpr ViewAngles kDimetric{45.0f, 20.0f};     // two of them do
inline constexpr ViewAngles kTrimetric{25.0f, 28.0f};    // all three are different
}  // namespace views

class OrbitCamera {
public:
    glm::vec3 target{0.1f, 0.0f, 0.0f};
    float distance = 2.2f;   // [m]
    float yaw = views::kIsometric.yaw;
    float pitch = views::kIsometric.pitch;
    float fovY = 35.0f;      // how wide it sees, up and down [deg]
    bool perspective = true; // false: things don't get smaller with distance

    [[nodiscard]] glm::vec3 position() const;
    [[nodiscard]] glm::mat4 view() const;
    [[nodiscard]] glm::mat4 projection(float aspect) const;

    void orbit(float dxPixels, float dyPixels);
    void pan(float dxPixels, float dyPixels, float viewportHeightPixels);
    void zoom(float wheelSteps);

    // Turn to look from there, smoothly.
    void lookFrom(ViewAngles angles);
    // Shows the whole design, at once or smoothly.
    void fit(const glm::vec3& centre, float radius, bool smoothly = false);
    // The design's size. Zooming and moving stay close to it, so it can't get lost.
    void setSubject(const glm::vec3& centre, float radius);
    // True when the design is too small, too close or off to the side to work on.
    [[nodiscard]] bool lostSubject() const;

    // Notes the current view, for Previous view.
    void remember();
    [[nodiscard]] bool hasPrevious() const { return !history_.empty(); }
    void previous();

    // Moves the camera on by dt seconds.
    void update(float dt);

private:
    struct State {
        glm::vec3 target{0.0f};
        float distance = 1.0f, yaw = 0.0f, pitch = 0.0f;
    };
    [[nodiscard]] State state() const { return {target, distance, yaw, pitch}; }
    void moveTo(const State& to);
    void keepNear();

    std::vector<State> history_;
    State from_, to_;
    float progress_ = 1.0f;  // of the smooth change (1 = done)
    glm::vec3 subjectCentre_{0.0f};
    float subjectRadius_ = 0.0f;  // 0 = none yet
};

}  // namespace aw
