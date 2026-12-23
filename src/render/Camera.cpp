#include "render/Camera.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace aw {
namespace {

constexpr float kMoveSeconds = 0.28f;
constexpr std::size_t kMaxHistory = 30;

struct Axes {
    glm::vec3 forward, right, up;
};
// From the angles directly, so straight down (pitch 90) works too.
Axes axesOf(float yawDeg, float pitchDeg) {
    const float y = glm::radians(yawDeg), p = glm::radians(pitchDeg);
    const glm::vec3 forward(std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), -std::sin(p));
    const glm::vec3 right(std::sin(y), -std::cos(y), 0.0f);
    return {forward, right, glm::cross(right, forward)};
}

float fitDistance(float radius, float fovY) {
    // A bounding sphere is loose for long, flat shapes like wings, so frame a bit tighter.
    return std::max(radius, 0.01f) / std::sin(glm::radians(fovY) * 0.5f) * 0.8f;
}

}  // namespace

glm::vec3 OrbitCamera::position() const { return target - axesOf(yaw, pitch).forward * distance; }

glm::mat4 OrbitCamera::view() const {
    const Axes a = axesOf(yaw, pitch);
    const glm::vec3 eye = position();
    glm::mat4 m(1.0f);
    for (int i = 0; i < 3; ++i) {
        m[i][0] = a.right[i];
        m[i][1] = a.up[i];
        m[i][2] = -a.forward[i];
    }
    m[3] = glm::vec4(-glm::dot(a.right, eye), -glm::dot(a.up, eye), glm::dot(a.forward, eye), 1.0f);
    return m;
}

glm::mat4 OrbitCamera::projection(float aspect) const {
    aspect = std::max(aspect, 0.01f);
    if (!perspective) {
        // As big on screen as the perspective view shows things at the target.
        const float h = distance * std::tan(glm::radians(fovY) * 0.5f), depth = distance * 6.0f + 10.0f;
        return glm::ortho(-h * aspect, h * aspect, -h, h, -depth, depth);
    }
    const float nearPlane = std::max(0.005f, distance * 0.01f);
    return glm::perspective(glm::radians(fovY), aspect, nearPlane, distance * 50.0f + 10.0f);
}

void OrbitCamera::orbit(float dxPixels, float dyPixels) {
    progress_ = 1.0f;
    yaw -= dxPixels * 0.3f;
    pitch = std::clamp(pitch + dyPixels * 0.3f, -90.0f, 90.0f);
}

void OrbitCamera::pan(float dxPixels, float dyPixels, float viewportHeightPixels) {
    progress_ = 1.0f;
    const float worldPerPixel = 2.0f * distance * std::tan(glm::radians(fovY) * 0.5f) / std::max(viewportHeightPixels, 1.0f);
    const Axes a = axesOf(yaw, pitch);
    target += (-a.right * dxPixels + a.up * dyPixels) * worldPerPixel;
    keepNear();
}

void OrbitCamera::zoom(float wheelSteps) {
    progress_ = 1.0f;
    // A touchpad flick can report dozens of wheel steps at once: take at most a few a frame.
    distance *= std::pow(0.88f, std::clamp(wheelSteps, -3.0f, 3.0f));
    keepNear();
}

void OrbitCamera::keepNear() {
    if (subjectRadius_ <= 0.0f) {
        distance = std::clamp(distance, 0.02f, 500.0f);
        return;
    }
    const float whole = fitDistance(subjectRadius_, fovY);
    distance = std::clamp(distance, 0.02f * whole, 3.0f * whole);
    const glm::vec3 off = target - subjectCentre_;
    const float far = glm::length(off), most = 1.5f * subjectRadius_;
    if (far > most) target = subjectCentre_ + off * (most / far);
}

void OrbitCamera::setSubject(const glm::vec3& centre, float radius) {
    subjectCentre_ = centre;
    subjectRadius_ = std::max(radius, 0.01f);
}

bool OrbitCamera::lostSubject() const {
    if (subjectRadius_ <= 0.0f) return false;
    return distance > 2.0f * fitDistance(subjectRadius_, fovY) || glm::length(target - subjectCentre_) > 1.05f * subjectRadius_;
}

void OrbitCamera::moveTo(const State& to) {
    from_ = state();
    to_ = to;
    // Turn the short way round.
    from_.yaw = to_.yaw + std::remainder(from_.yaw - to_.yaw, 360.0f);
    progress_ = 0.0f;
}

void OrbitCamera::lookFrom(ViewAngles angles) {
    State to = progress_ < 1.0f ? to_ : state();
    to.yaw = angles.yaw;
    to.pitch = angles.pitch;
    remember();
    moveTo(to);
}

void OrbitCamera::fit(const glm::vec3& centre, float radius, bool smoothly) {
    State to = progress_ < 1.0f ? to_ : state();
    to.target = centre;
    to.distance = fitDistance(radius, fovY);
    if (smoothly) {
        remember();
        moveTo(to);
        return;
    }
    history_.clear();
    progress_ = 1.0f;
    target = to.target;
    distance = to.distance;
}

void OrbitCamera::remember() {
    history_.push_back(state());
    if (history_.size() > kMaxHistory) history_.erase(history_.begin());
}

void OrbitCamera::previous() {
    if (history_.empty()) return;
    const State to = history_.back();
    history_.pop_back();
    moveTo(to);
}

void OrbitCamera::update(float dt) {
    if (progress_ >= 1.0f) return;
    progress_ = std::min(1.0f, progress_ + dt / kMoveSeconds);
    const float t = progress_ * progress_ * (3.0f - 2.0f * progress_);
    target = from_.target + (to_.target - from_.target) * t;
    distance = from_.distance * std::pow(to_.distance / std::max(from_.distance, 1e-6f), t);
    yaw = from_.yaw + (to_.yaw - from_.yaw) * t;
    pitch = from_.pitch + (to_.pitch - from_.pitch) * t;
}

}  // namespace aw
