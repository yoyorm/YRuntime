#pragma once

#include <yr/core/string_id.h>
#include <yr/math/vec3.h>
#include <yr/render/snapshot.h>

namespace yr::input {
  class InputState;
}

namespace yr::scene {
  class CameraNode;
}

namespace yr::demo {

  // 自由漫游相机：负责位姿、镜头参数与 CameraPod 生成
  class FreeCamera {
  public:
    FreeCamera();

    [[nodiscard]] static FreeCamera fromCameraNode(const yr::scene::CameraNode& node);
    [[nodiscard]] static FreeCamera fromLookAt(const yr::math::Vec3& eye, const yr::math::Vec3& target,
                                               float fovDegrees, float nearPlane, float farPlane);

    // 根据本帧输入与步长推进旋转和位移；调用方决定何时允许响应输入
    void update(const yr::input::InputState& input, float deltaSeconds) noexcept;

    [[nodiscard]] yr::render::CameraPod toPod(float aspect) const noexcept;

    [[nodiscard]] const yr::math::Vec3& position() const noexcept { return position_; }
    void setPosition(const yr::math::Vec3& position) noexcept;

    [[nodiscard]] float yawDegrees() const noexcept { return yawDegrees_; }
    void setYawDegrees(float degrees) noexcept;

    [[nodiscard]] float pitchDegrees() const noexcept { return pitchDegrees_; }
    void setPitchDegrees(float degrees) noexcept;

    [[nodiscard]] float fovDegrees() const noexcept { return fovDegrees_; }
    void setFovDegrees(float degrees) noexcept;

    [[nodiscard]] float nearPlane() const noexcept { return nearPlane_; }
    void setNearPlane(float distance) noexcept;

    [[nodiscard]] float farPlane() const noexcept { return farPlane_; }
    void setFarPlane(float distance) noexcept;

    [[nodiscard]] float moveSpeed() const noexcept { return moveSpeed_; }
    void setMoveSpeed(float speed) noexcept;

    [[nodiscard]] float mouseSensitivity() const noexcept { return mouseSensitivity_; }
    void setMouseSensitivity(float degreesPerPixel) noexcept;

    [[nodiscard]] yr::math::Vec3 forward() const noexcept;

  private:
    yr::math::Vec3 position_{};
    float yawDegrees_ = 0.0F;
    float pitchDegrees_ = 0.0F;
    float fovDegrees_ = 60.0F;
    float nearPlane_ = 0.1F;
    float farPlane_ = 300.0F;
    float moveSpeed_ = 2.0F;
    float mouseSensitivity_ = 0.12F;

    yr::core::StringId keyW_;
    yr::core::StringId keyA_;
    yr::core::StringId keyS_;
    yr::core::StringId keyD_;
    yr::core::StringId keyQ_;
    yr::core::StringId keyE_;
  };

} // namespace yr::demo
