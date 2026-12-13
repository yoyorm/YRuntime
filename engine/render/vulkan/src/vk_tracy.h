#pragma once

#include <yr/core/profile.h>

#include "vk_hpp.h"

#include "vk_device.h"

#if YR_ENABLE_TRACY
#include <cstdint>
#include <utility>

#include <yr/core/log.h>

// 必须严格在 "vk_hpp.h" 之后包含 TracyVulkan.hpp，确保 Vulkan 类型与宏定义先就绪。
#include <tracy/TracyVulkan.hpp>
#endif

namespace yr::render::vk {

  // Tracy Vulkan GPU 剖析上下文的薄 RAII 包装：
  // 1. 初始化顺序：须在 Device 与 uploadCommandPool 就绪后、首次 GPU 录制前调用 init()（复用一条可重置的一次性 cmd）。
  // 2. 销毁顺序：须在 device->raiiDevice().waitIdle() 之后、uploadCommandPool 与 device 销毁之前调用 destroy()，
  //    避免销毁 VkQueryPool 时设备已释放或 GPU 仍在引用。
  // 3. 空上下文防呆：若物理设备或 graphics 队列族不支持 timestamp（timestampPeriod <= 0 或 timestampValidBits == 0），
  //    ctx_ 保持 nullptr；宏通过 valid() / active 参数早退，防止对空 TracyVkCtx 解引用崩溃。
#if YR_ENABLE_TRACY
  class YrVkTracyContext {
  public:
    YrVkTracyContext() noexcept = default;
    ~YrVkTracyContext() noexcept { destroy(); }

    YrVkTracyContext(const YrVkTracyContext&) = delete;
    YrVkTracyContext& operator=(const YrVkTracyContext&) = delete;

    YrVkTracyContext(YrVkTracyContext&& other) noexcept : ctx_(std::exchange(other.ctx_, nullptr)) {}
    YrVkTracyContext& operator=(YrVkTracyContext&& other) noexcept {
      if (this != &other) {
        destroy();
        ctx_ = std::exchange(other.ctx_, nullptr);
      }
      return *this;
    }

    bool init(const ::vk::PhysicalDevice& physicalDevice, const Device& device, ::vk::CommandBuffer initCmd) {
      destroy();

      const float timestampPeriod = physicalDevice.getProperties().limits.timestampPeriod;
      const auto queueFamilies = physicalDevice.getQueueFamilyProperties();
      const std::uint32_t graphicsFamily = device.queues().graphics;
      const bool supportsTimestamps = timestampPeriod > 0.0F && graphicsFamily < queueFamilies.size() &&
                                      queueFamilies[graphicsFamily].timestampValidBits > 0;
      if (!supportsTimestamps) {
        YR_LOG_WARN("render.vk.tracy", "GPU 或 graphics 队列族不支持 timestamp 查询，跳过 Tracy GPU 剖析");
        return false;
      }

      ctx_ = TracyVkContext(static_cast<VkPhysicalDevice>(physicalDevice), static_cast<VkDevice>(device.handle()),
                            static_cast<VkQueue>(device.graphicsQueue()), static_cast<VkCommandBuffer>(initCmd));
      if (ctx_ == nullptr) {
        YR_LOG_WARN("render.vk.tracy", "TracyVkContext 创建返回空指针，跳过 Tracy GPU 剖析");
        return false;
      }
      return true;
    }

    void destroy() noexcept {
      if (ctx_ != nullptr) {
        TracyVkDestroy(ctx_);
        ctx_ = nullptr;
      }
    }

    [[nodiscard]] bool valid() const noexcept { return ctx_ != nullptr; }
    [[nodiscard]] TracyVkCtx raw() const noexcept { return ctx_; }

  private:
    TracyVkCtx ctx_{nullptr};
  };
#else
  class YrVkTracyContext {
  public:
    YrVkTracyContext() noexcept = default;
    ~YrVkTracyContext() noexcept = default;

    YrVkTracyContext(const YrVkTracyContext&) = delete;
    YrVkTracyContext& operator=(const YrVkTracyContext&) = delete;
    YrVkTracyContext(YrVkTracyContext&&) noexcept = default;
    YrVkTracyContext& operator=(YrVkTracyContext&&) noexcept = default;

    bool init(const ::vk::PhysicalDevice& /*physicalDevice*/, const Device& /*device*/,
              ::vk::CommandBuffer /*initCmd*/) noexcept {
      return false;
    }
    void destroy() noexcept {}
    [[nodiscard]] bool valid() const noexcept { return false; }
  };
#endif

} // namespace yr::render::vk

#if YR_ENABLE_TRACY

#define YR_VK_TRACY_CAT_IMPL(a, b) a##b
#define YR_VK_TRACY_CAT(a, b) YR_VK_TRACY_CAT_IMPL(a, b)

// 使用 TracyVkNamedZone 并把 (ctx).valid() 传给 active 参数：当 ctx_ 为空时 VkCtxScope 构造/析构直接跳过。
#define YR_VK_PROFILE_ZONE(ctx, cmd, name)                                                                             \
  TracyVkNamedZone((ctx).raw(), YR_VK_TRACY_CAT(__yr_vk_gpu_zone_, __LINE__), static_cast<VkCommandBuffer>(cmd), name, \
                   (ctx).valid())

#define YR_VK_PROFILE_COLLECT(ctx, cmd)                                                                                \
  do {                                                                                                                 \
    if ((ctx).valid()) {                                                                                               \
      TracyVkCollect((ctx).raw(), static_cast<VkCommandBuffer>(cmd));                                                  \
    }                                                                                                                  \
  } while (false)

#else

#define YR_VK_PROFILE_ZONE(ctx, cmd, name)                                                                             \
  do {                                                                                                                 \
    if (false) {                                                                                                       \
      static_cast<void>(ctx);                                                                                          \
      static_cast<void>(cmd);                                                                                          \
      static_cast<void>(name);                                                                                         \
    }                                                                                                                  \
  } while (false)

#define YR_VK_PROFILE_COLLECT(ctx, cmd)                                                                                \
  do {                                                                                                                 \
    if (false) {                                                                                                       \
      static_cast<void>(ctx);                                                                                          \
      static_cast<void>(cmd);                                                                                          \
    }                                                                                                                  \
  } while (false)

#endif
