#include "free_camera.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include <yr/core/string_interner.h>
#include <yr/input/input_state.h>
#include <yr/math/mat4.h>
#include <yr/scene/camera_node.h>

namespace yr::demo {

  namespace {

    constexpr float kPitchLimit = 89.0F;
    constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0F;
    constexpr float kRadToDeg = 180.0F / std::numbers::pi_v<float>;

    [[nodiscard]] float wrapDegrees(float degrees) noexcept {
      if (!std::isfinite(degrees)) {
        return 0.0F;
      }
      float wrapped = std::fmod(degrees + 180.0F, 360.0F);
      if (wrapped < 0.0F) {
        wrapped += 360.0F;
      }
      float result = wrapped - 180.0F;
      if (result >= 180.0F) {
        result -= 360.0F;
      }
      return result;
    }

    [[nodiscard]] float clampPitch(float degrees) noexcept {
      if (!std::isfinite(degrees)) {
        return 0.0F;
      }
      return std::clamp(degrees, -kPitchLimit, kPitchLimit);
    }

    [[nodiscard]] yr::render::TransformPod toTransform(const yr::math::Mat4& matrix) noexcept {
      yr::render::TransformPod pod;
      for (std::size_t index = 0; index < 16; ++index) {
        pod.m[index] = matrix.m_[index];
      }
      return pod;
    }

  } // namespace

  FreeCamera::FreeCamera() {
    yr::core::StringInterner& interner = yr::core::globalStringInterner();
    keyW_ = interner.intern("key_w");
    keyA_ = interner.intern("key_a");
    keyS_ = interner.intern("key_s");
    keyD_ = interner.intern("key_d");
    keyQ_ = interner.intern("key_q");
    keyE_ = interner.intern("key_e");
  }

  FreeCamera FreeCamera::fromCameraNode(const yr::scene::CameraNode& node) {
    FreeCamera camera;
    const yr::math::Mat4 world = node.globalTransform();
    camera.setPosition(yr::math::Vec3{world[12], world[13], world[14]});
    camera.setYawDegrees(node.yawDegrees());
    camera.setPitchDegrees(node.pitchDegrees());
    camera.setFovDegrees(node.fovDegrees());
    camera.setNearPlane(node.nearPlane());
    camera.setFarPlane(node.farPlane());
    return camera;
  }

  FreeCamera FreeCamera::fromLookAt(const yr::math::Vec3& eye, const yr::math::Vec3& target, float fovDegrees,
                                    float nearPlane, float farPlane) {
    FreeCamera camera;
    camera.setPosition(eye);
    camera.setFovDegrees(fovDegrees);
    camera.setNearPlane(nearPlane);
    camera.setFarPlane(farPlane);

    const yr::math::Vec3 delta = target - eye;
    if (delta.lengthSquared() > 1e-12F) {
      const yr::math::Vec3 dir = delta.normalized();
      camera.setYawDegrees(std::atan2(dir.x, -dir.z) * kRadToDeg);
      camera.setPitchDegrees(std::asin(std::clamp(dir.y, -1.0F, 1.0F)) * kRadToDeg);
    }
    return camera;
  }

  void FreeCamera::update(const yr::input::InputState& input, float deltaSeconds) noexcept {
    const float deltaX = input.mouseDeltaX();
    const float deltaY = input.mouseDeltaY();
    if (std::isfinite(deltaX) && std::isfinite(deltaY) && (deltaX != 0.0F || deltaY != 0.0F)) {
      setYawDegrees(yawDegrees_ + deltaX * mouseSensitivity_);
      // GLFW 屏幕坐标 Y 向下，鼠标上推时 deltaY < 0，抬头需增大 pitch。
      setPitchDegrees(pitchDegrees_ - deltaY * mouseSensitivity_);
    }

    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0F || moveSpeed_ <= 0.0F) {
      return;
    }

    const yr::math::Vec3 fwd = forward();
    yr::math::Vec3 right = yr::math::cross(fwd, yr::math::Vec3{0.0F, 1.0F, 0.0F});
    if (right.lengthSquared() < 1e-8F) {
      right = yr::math::Vec3{1.0F, 0.0F, 0.0F};
    } else {
      right = right.normalized();
    }
    constexpr yr::math::Vec3 kWorldUp{0.0F, 1.0F, 0.0F};

    yr::math::Vec3 moveDir{};
    if (input.held(keyW_)) {
      moveDir += fwd;
    }
    if (input.held(keyS_)) {
      moveDir -= fwd;
    }
    if (input.held(keyD_)) {
      moveDir += right;
    }
    if (input.held(keyA_)) {
      moveDir -= right;
    }
    if (input.held(keyE_)) {
      moveDir += kWorldUp;
    }
    if (input.held(keyQ_)) {
      moveDir -= kWorldUp;
    }

    if (moveDir.lengthSquared() > 1e-6F) {
      position_ += moveDir.normalized() * (moveSpeed_ * deltaSeconds);
    }
  }

  yr::render::CameraPod FreeCamera::toPod(float aspect) const noexcept {
    const float safeAspect = (std::isfinite(aspect) && aspect > 0.0F) ? aspect : (16.0F / 9.0F);
    const yr::math::Vec3 target = position_ + forward();

    yr::render::CameraPod pod;
    pod.eye[0] = position_.x;
    pod.eye[1] = position_.y;
    pod.eye[2] = position_.z;
    pod.proj = toTransform(yr::math::Mat4::perspective(fovDegrees_ * kDegToRad, safeAspect, nearPlane_, farPlane_));
    pod.view = toTransform(yr::math::Mat4::lookAt(position_, target, yr::math::Vec3{0.0F, 1.0F, 0.0F}));
    return pod;
  }

  void FreeCamera::setPosition(const yr::math::Vec3& position) noexcept {
    if (std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z)) {
      position_ = position;
    }
  }

  void FreeCamera::setYawDegrees(float degrees) noexcept {
    yawDegrees_ = wrapDegrees(degrees);
  }

  void FreeCamera::setPitchDegrees(float degrees) noexcept {
    pitchDegrees_ = clampPitch(degrees);
  }

  void FreeCamera::setFovDegrees(float degrees) noexcept {
    if (std::isfinite(degrees)) {
      fovDegrees_ = std::clamp(degrees, 1.0F, 179.0F);
    }
  }

  void FreeCamera::setNearPlane(float distance) noexcept {
    if (!std::isfinite(distance)) {
      return;
    }
    nearPlane_ = distance > 0.001F ? distance : 0.001F;
    if (farPlane_ <= nearPlane_) {
      farPlane_ = nearPlane_ + 0.001F;
    }
  }

  void FreeCamera::setFarPlane(float distance) noexcept {
    if (!std::isfinite(distance)) {
      return;
    }
    farPlane_ = distance > nearPlane_ ? distance : nearPlane_ + 0.001F;
  }

  void FreeCamera::setMoveSpeed(float speed) noexcept {
    if (std::isfinite(speed)) {
      moveSpeed_ = speed >= 0.0F ? speed : 0.0F;
    }
  }

  void FreeCamera::setMouseSensitivity(float degreesPerPixel) noexcept {
    if (std::isfinite(degreesPerPixel)) {
      mouseSensitivity_ = degreesPerPixel >= 0.0F ? degreesPerPixel : 0.0F;
    }
  }

  yr::math::Vec3 FreeCamera::forward() const noexcept {
    const float yaw = yawDegrees_ * kDegToRad;
    const float pitch = pitchDegrees_ * kDegToRad;
    const float horizontal = std::cos(pitch);
    return yr::math::Vec3{horizontal * std::sin(yaw), std::sin(pitch), -horizontal * std::cos(yaw)};
  }

} // namespace yr::demo
