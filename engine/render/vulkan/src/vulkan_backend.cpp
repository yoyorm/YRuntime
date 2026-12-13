#include <yr/render/vk/vulkan_backend.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <yr/core/log.h>
#include <yr/core/profile.h>
#include <yr/math/mat4.h>
#include <yr/math/vec3.h>
#include <yr/render/snapshot_io.h>

#include "platform_window.h"
#include "vk_command_pool.h"
#include "vk_depth_buffer.h"
#include "vk_device.h"
#include "vk_frame_sync.h"
#include "vk_instance.h"
#include "vk_mesh_pipeline.h"
#include "vk_shadow_pipeline.h"
#include "vk_surface.h"
#include "vk_swapchain.h"
#include "vk_tracy.h"

namespace yr::render {

  namespace {

    constexpr std::array<float, 4> kClearColor{0.10F, 0.18F, 0.30F, 1.0F};
    constexpr std::uint32_t kFramesInFlight = 2;
    constexpr ::vk::Format kDepthFormat = ::vk::Format::eD32Sfloat;
    constexpr std::uint32_t kShadowSize = 2048;

    struct LightUniform {
      std::array<float, 4> positionType;   // xyz position, w type
      std::array<float, 4> directionRange; // xyz direction, w range
      std::array<float, 4> colorIntensity; // xyz color, w intensity
    };
    static_assert(sizeof(LightUniform) == 48);

    struct ShadowUniform {
      std::array<float, 16> viewProj;
      std::array<float, 4> params; // bias, texelSize, enabled, pad
    };
    static_assert(sizeof(ShadowUniform) == 80);

    struct FrameUniforms {
      std::array<float, 16> view;
      std::array<float, 16> proj;
      std::array<float, 4> eye;
      std::array<float, 4> lightCount; // x = count
      std::array<LightUniform, 8> lights;
      ShadowUniform shadow;
    };
    static_assert(sizeof(FrameUniforms) == 624);
    static_assert(sizeof(TransformPod) == sizeof(math::Mat4));

    [[nodiscard]] math::Mat4 toMat4(const TransformPod& transform) noexcept {
      return std::bit_cast<math::Mat4>(transform);
    }

    [[nodiscard]] std::uint32_t findMemoryType(const ::vk::PhysicalDevice& physicalDevice, std::uint32_t typeBits,
                                               ::vk::MemoryPropertyFlags properties) {
      const ::vk::PhysicalDeviceMemoryProperties memoryProperties = physicalDevice.getMemoryProperties();
      for (std::uint32_t index = 0; index < memoryProperties.memoryTypeCount; ++index) {
        if ((typeBits & (1U << index)) != 0 &&
            (memoryProperties.memoryTypes[index].propertyFlags & properties) == properties) {
          return index;
        }
      }
      throw std::runtime_error("没有符合要求的 Vulkan memory type");
    }

  } // namespace

  namespace {

    struct InputContext {
      InputCallbacks callbacks;
    };

    [[nodiscard]] int toGlfwKey(Key key) noexcept {
      switch (key) {
      case Key::W:
        return GLFW_KEY_W;
      case Key::A:
        return GLFW_KEY_A;
      case Key::S:
        return GLFW_KEY_S;
      case Key::D:
        return GLFW_KEY_D;
      case Key::Q:
        return GLFW_KEY_Q;
      case Key::E:
        return GLFW_KEY_E;
      case Key::Left:
        return GLFW_KEY_LEFT;
      case Key::Right:
        return GLFW_KEY_RIGHT;
      case Key::Up:
        return GLFW_KEY_UP;
      case Key::Down:
        return GLFW_KEY_DOWN;
      case Key::Space:
        return GLFW_KEY_SPACE;
      case Key::Escape:
        return GLFW_KEY_ESCAPE;
      case Key::Enter:
        return GLFW_KEY_ENTER;
      case Key::Unknown:
        return GLFW_KEY_UNKNOWN;
      }
      return GLFW_KEY_UNKNOWN;
    }

    [[nodiscard]] Key toProjectKey(int key) noexcept {
      switch (key) {
      case GLFW_KEY_W:
        return Key::W;
      case GLFW_KEY_A:
        return Key::A;
      case GLFW_KEY_S:
        return Key::S;
      case GLFW_KEY_D:
        return Key::D;
      case GLFW_KEY_Q:
        return Key::Q;
      case GLFW_KEY_E:
        return Key::E;
      case GLFW_KEY_LEFT:
        return Key::Left;
      case GLFW_KEY_RIGHT:
        return Key::Right;
      case GLFW_KEY_UP:
        return Key::Up;
      case GLFW_KEY_DOWN:
        return Key::Down;
      case GLFW_KEY_SPACE:
        return Key::Space;
      case GLFW_KEY_ESCAPE:
        return Key::Escape;
      case GLFW_KEY_ENTER:
        return Key::Enter;
      default:
        return Key::Unknown;
      }
    }

    [[nodiscard]] KeyAction toKeyAction(int action) noexcept {
      switch (action) {
      case GLFW_RELEASE:
        return KeyAction::kRelease;
      case GLFW_REPEAT:
        return KeyAction::kRepeat;
      case GLFW_PRESS:
      default:
        return KeyAction::kPress;
      }
    }

    [[nodiscard]] KeyMods toKeyMods(int mods) noexcept {
      KeyMods out = 0;
      if ((mods & GLFW_MOD_SHIFT) != 0) {
        out |= static_cast<KeyMods>(KeyMod::kShift);
      }
      if ((mods & GLFW_MOD_CONTROL) != 0) {
        out |= static_cast<KeyMods>(KeyMod::kControl);
      }
      if ((mods & GLFW_MOD_ALT) != 0) {
        out |= static_cast<KeyMods>(KeyMod::kAlt);
      }
      if ((mods & GLFW_MOD_SUPER) != 0) {
        out |= static_cast<KeyMods>(KeyMod::kSuper);
      }
      return out;
    }

    [[nodiscard]] MouseButton toMouseButton(int button) noexcept {
      switch (button) {
      case GLFW_MOUSE_BUTTON_LEFT:
        return MouseButton::kLeft;
      case GLFW_MOUSE_BUTTON_RIGHT:
        return MouseButton::kRight;
      case GLFW_MOUSE_BUTTON_MIDDLE:
        return MouseButton::kMiddle;
      default:
        return MouseButton::kOther;
      }
    }

    void keyThunk(GLFWwindow* window, int key, int /*scancode*/, int action, int mods) {
      auto* context = static_cast<InputContext*>(glfwGetWindowUserPointer(window));
      if (context == nullptr || !context->callbacks.key) {
        return;
      }
      const Key projectKey = toProjectKey(key);
      if (projectKey == Key::Unknown) {
        return;
      }
      context->callbacks.key(projectKey, toKeyAction(action), toKeyMods(mods));
    }

    void mouseButtonThunk(GLFWwindow* window, int button, int action, int mods) {
      auto* context = static_cast<InputContext*>(glfwGetWindowUserPointer(window));
      if (context == nullptr || !context->callbacks.mouseButton) {
        return;
      }
      double x = 0.0;
      double y = 0.0;
      glfwGetCursorPos(window, &x, &y);
      context->callbacks.mouseButton(toMouseButton(button), toKeyAction(action), toKeyMods(mods), x, y);
    }

    void cursorPosThunk(GLFWwindow* window, double x, double y) {
      auto* context = static_cast<InputContext*>(glfwGetWindowUserPointer(window));
      if (context != nullptr && context->callbacks.cursorPos) {
        context->callbacks.cursorPos(x, y);
      }
    }

    void scrollThunk(GLFWwindow* window, double dx, double dy) {
      auto* context = static_cast<InputContext*>(glfwGetWindowUserPointer(window));
      if (context != nullptr && context->callbacks.scroll) {
        context->callbacks.scroll(dx, dy);
      }
    }

    void characterThunk(GLFWwindow* window, unsigned int codepoint) {
      auto* context = static_cast<InputContext*>(glfwGetWindowUserPointer(window));
      if (context != nullptr && context->callbacks.character) {
        context->callbacks.character(static_cast<char32_t>(codepoint));
      }
    }

  } // namespace

  struct VulkanBackend::Impl {
    struct GpuMesh {
      ::vk::raii::DeviceMemory memory{nullptr};
      ::vk::raii::Buffer buffer{nullptr};
      std::uint32_t indexCount = 0;
      std::uint32_t vertexBytes = 0;
    };

    struct GpuMaterial {
      std::array<float, 4> baseColorFactor{};
      float metallic = 0.0F;
      float roughness = 1.0F;
      float normalScale = 1.0F;
      std::array<float, 3> emissive{};
      float alphaCutoff = 0.5F;
      MaterialAlphaMode alphaMode = MaterialAlphaMode::kOpaque;
      std::array<std::uint64_t, 4> textureHandles{};
      ::vk::raii::DescriptorSet descriptorSet{nullptr};
    };

    struct GpuTexture {
      ::vk::raii::DeviceMemory memory{nullptr};
      ::vk::raii::Image image{nullptr};
      ::vk::raii::ImageView view{nullptr};
    };

    struct FrameBuffer {
      ::vk::raii::DeviceMemory memory{nullptr};
      ::vk::raii::Buffer buffer{nullptr};
      void* mapped = nullptr;
    };

    // 输入上下文先于 window 声明：窗口先销毁，user pointer 不会悬垂到 window 生命周期之后。
    InputContext input;
    bool inputInstalled = false;

    // 声明顺序遵循依赖：window → instance → surface → device → swapchain/depth → pipeline → command/sync.
    std::optional<vk::Window> window;
    std::optional<vk::Instance> instance;
    std::optional<vk::Surface> surface;
    std::optional<vk::Device> device;
    std::optional<vk::Swapchain> swapchain;
    std::vector<vk::DepthBuffer> depthBuffers;
    std::optional<vk::MeshPipeline> meshPipeline;
    std::optional<vk::ShadowPipeline> shadowPipeline;
    // 固定 2048^2 的方向光阴影 map；只随 device 生命周期重建。
    std::optional<vk::DepthBuffer> shadowMap;
    std::optional<::vk::raii::Sampler> shadowSampler;
    std::optional<vk::CommandPool> commandPool;
    std::optional<vk::FrameSync> frameSync;
    std::optional<vk::CommandPool> uploadCommandPool;
    vk::YrVkTracyContext tracyVk;
    std::optional<::vk::raii::Sampler> sampler;

    std::array<FrameBuffer, kFramesInFlight> frameBuffers;
    std::optional<::vk::raii::DescriptorPool> descriptorPool;
    std::vector<::vk::raii::DescriptorSet> descriptorSets;

    std::unordered_map<std::uint64_t, GpuMesh> meshes;
    std::unordered_map<std::uint64_t, GpuMaterial> materials;
    std::unordered_map<std::uint64_t, GpuTexture> textures;
    std::array<std::vector<GpuMesh>, kFramesInFlight> pendingMeshes;
    std::array<std::vector<GpuTexture>, kFramesInFlight> pendingTextures;
    // 顺序：baseColor, normal, metallicRoughness, emissive。
    std::vector<GpuTexture> defaultTextures;
    std::array<bool, kFramesInFlight> depthInitialized{};

    std::uint32_t frameSlot_ = 0;
    BackendStats stats{};
    std::uint32_t lastValidationErrors = 0;

    void createDepthBuffers() {
      depthBuffers.clear();
      depthBuffers.reserve(kFramesInFlight);
      for (std::uint32_t slot = 0; slot < kFramesInFlight; ++slot) {
        depthBuffers.emplace_back(*device, swapchain->extent(), kDepthFormat);
      }
      depthInitialized.fill(false);
    }

    void createFrameResources() {
      const ::vk::raii::Device& raiiDevice = device->raiiDevice();
      for (FrameBuffer& frame : frameBuffers) {
        ::vk::BufferCreateInfo bufferInfo{};
        bufferInfo.setSize(sizeof(FrameUniforms))
            .setUsage(::vk::BufferUsageFlagBits::eUniformBuffer)
            .setSharingMode(::vk::SharingMode::eExclusive);
        frame.buffer = ::vk::raii::Buffer(raiiDevice, bufferInfo);
        const ::vk::MemoryRequirements requirements = frame.buffer.getMemoryRequirements();
        ::vk::MemoryAllocateInfo allocateInfo{};
        allocateInfo.setAllocationSize(requirements.size)
            .setMemoryTypeIndex(findMemoryType(device->physicalDevice(), requirements.memoryTypeBits,
                                               ::vk::MemoryPropertyFlagBits::eHostVisible |
                                                   ::vk::MemoryPropertyFlagBits::eHostCoherent));
        frame.memory = ::vk::raii::DeviceMemory(raiiDevice, allocateInfo);
        frame.buffer.bindMemory(*frame.memory, 0);
        frame.mapped = frame.memory.mapMemory(0, sizeof(FrameUniforms));
      }

      const std::array<::vk::DescriptorPoolSize, 2> poolSizes{{
          {::vk::DescriptorType::eUniformBuffer, kFramesInFlight},
          // per-material set 含 4 个 sampler；256 材质 × 4 留有余量。
          {::vk::DescriptorType::eCombinedImageSampler, 1024},
      }};
      ::vk::DescriptorPoolCreateInfo poolInfo{};
      poolInfo.setFlags(::vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
          .setMaxSets(kFramesInFlight + 256)
          .setPoolSizes(poolSizes);
      descriptorPool.emplace(raiiDevice, poolInfo);

      const std::array<::vk::DescriptorSetLayout, kFramesInFlight> layouts{meshPipeline->descriptorSetLayout(),
                                                                           meshPipeline->descriptorSetLayout()};
      ::vk::DescriptorSetAllocateInfo allocateInfo{};
      allocateInfo.setDescriptorPool(**descriptorPool).setSetLayouts(layouts);
      descriptorSets = raiiDevice.allocateDescriptorSets(allocateInfo);

      for (std::uint32_t slot = 0; slot < kFramesInFlight; ++slot) {
        const ::vk::DescriptorBufferInfo bufferInfo{*frameBuffers[slot].buffer, 0, sizeof(FrameUniforms)};
        ::vk::WriteDescriptorSet frameWrite{};
        frameWrite.setDstSet(*descriptorSets[slot])
            .setDstBinding(0)
            .setDescriptorType(::vk::DescriptorType::eUniformBuffer)
            .setBufferInfo(bufferInfo);
        const ::vk::DescriptorImageInfo shadowInfo{**shadowSampler, shadowMap->imageView(),
                                                   ::vk::ImageLayout::eShaderReadOnlyOptimal};
        ::vk::WriteDescriptorSet shadowWrite{};
        shadowWrite.setDstSet(*descriptorSets[slot])
            .setDstBinding(1)
            .setDescriptorType(::vk::DescriptorType::eCombinedImageSampler)
            .setImageInfo(shadowInfo);
        const std::array<::vk::WriteDescriptorSet, 2> writes{frameWrite, shadowWrite};
        raiiDevice.updateDescriptorSets(writes, {});
      }
    }

    // 一次性把 shadow map 从 UNDEFINED 转到 shaderRead；之后只在 shadow pass 与 shaderRead 之间往返。
    void transitionShadowToShaderRead() {
      const ::vk::CommandBuffer cmd = commandPool->commandBuffer(0);
      cmd.reset();
      ::vk::CommandBufferBeginInfo beginInfo{};
      beginInfo.setFlags(::vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
      cmd.begin(beginInfo);
      ::vk::ImageMemoryBarrier2 barrier{};
      barrier.setSrcStageMask(::vk::PipelineStageFlagBits2::eNone)
          .setSrcAccessMask(::vk::AccessFlagBits2::eNone)
          .setDstStageMask(::vk::PipelineStageFlagBits2::eFragmentShader)
          .setDstAccessMask(::vk::AccessFlagBits2::eShaderSampledRead)
          .setOldLayout(::vk::ImageLayout::eUndefined)
          .setNewLayout(::vk::ImageLayout::eShaderReadOnlyOptimal)
          .setSrcQueueFamilyIndex(::vk::QueueFamilyIgnored)
          .setDstQueueFamilyIndex(::vk::QueueFamilyIgnored)
          .setImage(shadowMap->image())
          .setSubresourceRange(::vk::ImageSubresourceRange{::vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1});
      ::vk::DependencyInfo dependency{};
      dependency.setImageMemoryBarriers(barrier);
      cmd.pipelineBarrier2(dependency);
      cmd.end();
      ::vk::CommandBufferSubmitInfo commandBufferInfo{};
      commandBufferInfo.setCommandBuffer(cmd);
      ::vk::SubmitInfo2 submitInfo{};
      submitInfo.setCommandBufferInfos(commandBufferInfo);
      device->graphicsQueue().submit2(submitInfo, nullptr);
      device->graphicsQueue().waitIdle();
    }

    [[nodiscard]] bool validTextureData(const TextureUpload& upload) const {
      if (upload.width == 0 || upload.height == 0 ||
          upload.width > device->physicalDevice().getProperties().limits.maxImageDimension2D ||
          upload.height > device->physicalDevice().getProperties().limits.maxImageDimension2D ||
          upload.width > std::numeric_limits<std::size_t>::max() / upload.height / 4) {
        YR_LOG_WARN("render.vk.texture", "忽略尺寸非法的 baseColor 纹理");
        return false;
      }
      const std::size_t byteCount = static_cast<std::size_t>(upload.width) * upload.height * 4;
      if (upload.rgba8.size() != byteCount) {
        YR_LOG_WARN("render.vk.texture", "忽略字节数非法的 baseColor 纹理");
        return false;
      }
      return true;
    }

    [[nodiscard]] std::vector<GpuTexture> createGpuTextures(const std::vector<TextureUpload>& uploads) {
      struct StagingBuffer {
        ::vk::raii::DeviceMemory memory{nullptr};
        ::vk::raii::Buffer buffer{nullptr};
      };

      if (uploads.empty()) {
        return {};
      }
      const ::vk::raii::Device& raiiDevice = device->raiiDevice();
      std::vector<StagingBuffer> stagingBuffers;
      std::vector<GpuTexture> gpuTextures;
      stagingBuffers.reserve(uploads.size());
      gpuTextures.reserve(uploads.size());
      {
        YR_PROFILE_ZONE_N("Vulkan::createGpuTextures.AllocCopy");
        for (const TextureUpload& upload : uploads) {
          stagingBuffers.emplace_back();
          StagingBuffer& staging = stagingBuffers.back();
          ::vk::BufferCreateInfo bufferInfo{};
          bufferInfo.setSize(upload.rgba8.size())
              .setUsage(::vk::BufferUsageFlagBits::eTransferSrc)
              .setSharingMode(::vk::SharingMode::eExclusive);
          staging.buffer = ::vk::raii::Buffer(raiiDevice, bufferInfo);
          const ::vk::MemoryRequirements bufferRequirements = staging.buffer.getMemoryRequirements();
          ::vk::MemoryAllocateInfo bufferAllocateInfo{};
          bufferAllocateInfo.setAllocationSize(bufferRequirements.size)
              .setMemoryTypeIndex(findMemoryType(device->physicalDevice(), bufferRequirements.memoryTypeBits,
                                                 ::vk::MemoryPropertyFlagBits::eHostVisible |
                                                     ::vk::MemoryPropertyFlagBits::eHostCoherent));
          staging.memory = ::vk::raii::DeviceMemory(raiiDevice, bufferAllocateInfo);
          staging.buffer.bindMemory(*staging.memory, 0);
          void* mapped = staging.memory.mapMemory(0, upload.rgba8.size());
          std::memcpy(mapped, upload.rgba8.data(), upload.rgba8.size());
          staging.memory.unmapMemory();

          gpuTextures.emplace_back();
          GpuTexture& texture = gpuTextures.back();
          const ::vk::Format format = upload.colorSpace == TextureColorSpace::kLinear ? ::vk::Format::eR8G8B8A8Unorm
                                                                                      : ::vk::Format::eR8G8B8A8Srgb;
          ::vk::ImageCreateInfo imageInfo{};
          imageInfo.setImageType(::vk::ImageType::e2D)
              .setFormat(format)
              .setExtent(::vk::Extent3D{upload.width, upload.height, 1})
              .setMipLevels(1)
              .setArrayLayers(1)
              .setSamples(::vk::SampleCountFlagBits::e1)
              .setTiling(::vk::ImageTiling::eOptimal)
              .setUsage(::vk::ImageUsageFlagBits::eTransferDst | ::vk::ImageUsageFlagBits::eSampled)
              .setSharingMode(::vk::SharingMode::eExclusive)
              .setInitialLayout(::vk::ImageLayout::eUndefined);
          texture.image = ::vk::raii::Image(raiiDevice, imageInfo);
          const ::vk::MemoryRequirements imageRequirements = texture.image.getMemoryRequirements();
          ::vk::MemoryAllocateInfo imageAllocateInfo{};
          imageAllocateInfo.setAllocationSize(imageRequirements.size)
              .setMemoryTypeIndex(findMemoryType(device->physicalDevice(), imageRequirements.memoryTypeBits,
                                                 ::vk::MemoryPropertyFlagBits::eDeviceLocal));
          texture.memory = ::vk::raii::DeviceMemory(raiiDevice, imageAllocateInfo);
          texture.image.bindMemory(*texture.memory, 0);

          ::vk::ImageViewCreateInfo viewInfo{};
          viewInfo.setImage(*texture.image)
              .setViewType(::vk::ImageViewType::e2D)
              .setFormat(format)
              .setSubresourceRange(::vk::ImageSubresourceRange{::vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
          texture.view = ::vk::raii::ImageView(raiiDevice, viewInfo);
        }
      }

      const ::vk::CommandBuffer cmd = uploadCommandPool->commandBuffer(0);
      cmd.reset();
      ::vk::CommandBufferBeginInfo beginInfo{};
      beginInfo.setFlags(::vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
      cmd.begin(beginInfo);
      for (std::size_t index = 0; index < uploads.size(); ++index) {
        GpuTexture& texture = gpuTextures[index];
        const TextureUpload& upload = uploads[index];
        const ::vk::ImageSubresourceRange range{::vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1};
        ::vk::ImageMemoryBarrier2 toTransfer{};
        toTransfer.setSrcStageMask(::vk::PipelineStageFlagBits2::eNone)
            .setSrcAccessMask(::vk::AccessFlagBits2::eNone)
            .setDstStageMask(::vk::PipelineStageFlagBits2::eTransfer)
            .setDstAccessMask(::vk::AccessFlagBits2::eTransferWrite)
            .setOldLayout(::vk::ImageLayout::eUndefined)
            .setNewLayout(::vk::ImageLayout::eTransferDstOptimal)
            .setSrcQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setDstQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setImage(*texture.image)
            .setSubresourceRange(range);
        ::vk::DependencyInfo dependency{};
        dependency.setImageMemoryBarriers(toTransfer);
        cmd.pipelineBarrier2(dependency);

        const ::vk::BufferImageCopy copyRegion{0,
                                               0,
                                               0,
                                               ::vk::ImageSubresourceLayers{::vk::ImageAspectFlagBits::eColor, 0, 0, 1},
                                               ::vk::Offset3D{0, 0, 0},
                                               ::vk::Extent3D{upload.width, upload.height, 1}};
        cmd.copyBufferToImage(*stagingBuffers[index].buffer, *texture.image, ::vk::ImageLayout::eTransferDstOptimal,
                              copyRegion);

        ::vk::ImageMemoryBarrier2 toShaderRead{};
        toShaderRead.setSrcStageMask(::vk::PipelineStageFlagBits2::eTransfer)
            .setSrcAccessMask(::vk::AccessFlagBits2::eTransferWrite)
            .setDstStageMask(::vk::PipelineStageFlagBits2::eFragmentShader)
            .setDstAccessMask(::vk::AccessFlagBits2::eShaderSampledRead)
            .setOldLayout(::vk::ImageLayout::eTransferDstOptimal)
            .setNewLayout(::vk::ImageLayout::eShaderReadOnlyOptimal)
            .setSrcQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setDstQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setImage(*texture.image)
            .setSubresourceRange(range);
        dependency.setImageMemoryBarriers(toShaderRead);
        cmd.pipelineBarrier2(dependency);
      }
      cmd.end();
      {
        YR_PROFILE_ZONE_N("Vulkan::createGpuTextures.WaitIdle");
        ::vk::CommandBufferSubmitInfo commandBufferInfo{};
        commandBufferInfo.setCommandBuffer(cmd);
        ::vk::SubmitInfo2 submitInfo{};
        submitInfo.setCommandBufferInfos(commandBufferInfo);
        device->graphicsQueue().submit2(submitInfo, nullptr);
        device->graphicsQueue().waitIdle();
      }

      return gpuTextures;
    }

    void uploadTextures(const std::vector<TextureUpload>& uploads) {
      YR_PROFILE_ZONE_N("Vulkan::uploadTextures");
      if (uploads.empty()) {
        return;
      }
      std::vector<TextureUpload> validUploads;
      std::vector<std::uint64_t> handles;
      std::unordered_set<std::uint64_t> seen;
      validUploads.reserve(uploads.size());
      handles.reserve(uploads.size());
      for (const TextureUpload& upload : uploads) {
        if (!upload.texture.isValid() || textures.contains(upload.texture.value) ||
            !seen.insert(upload.texture.value).second) {
          continue;
        }
        if (!validTextureData(upload)) {
          continue;
        }
        validUploads.push_back(upload);
        handles.push_back(upload.texture.value);
      }
      std::vector<GpuTexture> gpuTextures = createGpuTextures(validUploads);
      for (std::size_t index = 0; index < gpuTextures.size(); ++index) {
        const std::size_t byteCount = validUploads[index].rgba8.size();
        textures.emplace(handles[index], std::move(gpuTextures[index]));
        ++stats.uploaded_assets;
        stats.upload_bytes += byteCount;
      }
    }

    void createDefaultTextures() {
      defaultTextures.clear();
      const auto makeUpload = [](TextureColorSpace colorSpace, std::array<std::uint8_t, 4> pixel) {
        TextureUpload upload;
        upload.width = 1;
        upload.height = 1;
        upload.colorSpace = colorSpace;
        upload.rgba8.assign(pixel.begin(), pixel.end());
        return upload;
      };
      const std::array<TextureUpload, 4> uploads{
          makeUpload(TextureColorSpace::kSrgb, {255, 255, 255, 255}),
          makeUpload(TextureColorSpace::kLinear, {128, 128, 255, 255}),
          makeUpload(TextureColorSpace::kLinear, {255, 255, 255, 255}),
          makeUpload(TextureColorSpace::kSrgb, {255, 255, 255, 255}),
      };
      std::vector<GpuTexture> uploaded = createGpuTextures(std::vector<TextureUpload>(uploads.begin(), uploads.end()));
      if (uploaded.size() != uploads.size()) {
        throw std::runtime_error("默认纹理创建失败");
      }
      defaultTextures = std::move(uploaded);
    }

    void updateFrameUniforms(std::uint32_t slot, const RenderSnapshot& snapshot) {
      FrameUniforms uniforms{};
      const CameraPod& camera = snapshot.camera;
      uniforms.view = toMat4(camera.view).m_;
      uniforms.proj = toMat4(camera.proj).m_;
      uniforms.eye = {camera.eye[0], camera.eye[1], camera.eye[2], 1.0F};

      const std::uint32_t count = std::min<std::uint32_t>(snapshot.lightCount, RenderSnapshot::kMaxLights);
      uniforms.lightCount = {static_cast<float>(count), 0.0F, 0.0F, 0.0F};
      for (std::uint32_t index = 0; index < count; ++index) {
        const LightPod& source = snapshot.lights[index];
        LightUniform& target = uniforms.lights[index];
        target.positionType = {source.position[0], source.position[1], source.position[2],
                               source.type == LightType::kPoint ? 1.0F : 0.0F};
        target.directionRange = {source.direction[0], source.direction[1], source.direction[2], source.range};
        target.colorIntensity = {source.color[0], source.color[1], source.color[2], source.intensity};
      }
      uniforms.shadow.viewProj = toMat4(snapshot.shadow.viewProj).m_;
      uniforms.shadow.params = {snapshot.shadow.bias, snapshot.shadow.texelSize,
                                snapshot.shadow.enabled != 0 ? 1.0F : 0.0F, 0.0F};
      std::memcpy(frameBuffers[slot].mapped, &uniforms, sizeof(uniforms));
    }

    void uploadMesh(const MeshUpload& upload) {
      YR_PROFILE_ZONE_N("Vulkan::uploadMesh");
      if (!upload.mesh.isValid() || meshes.contains(upload.mesh.value)) {
        return;
      }
      if (upload.vertices.empty() || upload.indices.empty()) {
        ++stats.missing_assets;
        return;
      }

      const std::size_t vertexBytes = upload.vertices.size() * sizeof(MeshVertexPod);
      const std::size_t indexBytes = upload.indices.size() * sizeof(std::uint32_t);
      const std::size_t totalBytes = vertexBytes + indexBytes;
      if (vertexBytes > std::numeric_limits<std::uint32_t>::max() ||
          upload.indices.size() > std::numeric_limits<std::uint32_t>::max()) {
        ++stats.missing_assets;
        return;
      }

      GpuMesh mesh;
      const ::vk::raii::Device& raiiDevice = device->raiiDevice();
      ::vk::BufferCreateInfo bufferInfo{};
      bufferInfo.setSize(totalBytes)
          .setUsage(::vk::BufferUsageFlagBits::eVertexBuffer | ::vk::BufferUsageFlagBits::eIndexBuffer)
          .setSharingMode(::vk::SharingMode::eExclusive);
      mesh.buffer = ::vk::raii::Buffer(raiiDevice, bufferInfo);
      const ::vk::MemoryRequirements requirements = mesh.buffer.getMemoryRequirements();
      ::vk::MemoryAllocateInfo allocateInfo{};
      allocateInfo.setAllocationSize(requirements.size)
          .setMemoryTypeIndex(
              findMemoryType(device->physicalDevice(), requirements.memoryTypeBits,
                             ::vk::MemoryPropertyFlagBits::eHostVisible | ::vk::MemoryPropertyFlagBits::eHostCoherent));
      mesh.memory = ::vk::raii::DeviceMemory(raiiDevice, allocateInfo);
      mesh.buffer.bindMemory(*mesh.memory, 0);
      void* mapped = mesh.memory.mapMemory(0, totalBytes);
      std::memcpy(mapped, upload.vertices.data(), vertexBytes);
      std::memcpy(static_cast<std::byte*>(mapped) + vertexBytes, upload.indices.data(), indexBytes);
      mesh.memory.unmapMemory();
      mesh.indexCount = static_cast<std::uint32_t>(upload.indices.size());
      mesh.vertexBytes = static_cast<std::uint32_t>(vertexBytes);
      meshes.emplace(upload.mesh.value, std::move(mesh));
      ++stats.uploaded_assets;
      stats.upload_bytes += totalBytes;
    }

    [[nodiscard]] const GpuTexture& resolveTexture(std::uint64_t handle, std::size_t slot) const {
      if (handle != 0) {
        const auto it = textures.find(handle);
        if (it != textures.end()) {
          return it->second;
        }
      }
      return defaultTextures[slot];
    }

    void uploadMaterial(const MaterialUpload& upload) {
      if (!upload.material.isValid() || materials.contains(upload.material.value)) {
        return;
      }
      GpuMaterial material;
      std::copy(std::begin(upload.baseColorFactor), std::end(upload.baseColorFactor), material.baseColorFactor.begin());
      material.metallic = upload.metallic;
      material.roughness = upload.roughness;
      material.normalScale = upload.normalScale;
      material.emissive = {upload.emissiveFactor[0], upload.emissiveFactor[1], upload.emissiveFactor[2]};
      material.alphaCutoff = upload.alphaCutoff;
      material.alphaMode = upload.alphaMode;
      material.textureHandles = {upload.baseColorTexture.value, upload.normalTexture.value,
                                 upload.metallicRoughnessTexture.value, upload.emissiveTexture.value};

      const ::vk::raii::Device& raiiDevice = device->raiiDevice();
      const ::vk::DescriptorSetLayout layout = meshPipeline->textureDescriptorSetLayout();
      ::vk::DescriptorSetAllocateInfo allocateInfo{};
      allocateInfo.setDescriptorPool(**descriptorPool).setSetLayouts(layout);
      auto allocatedSets = raiiDevice.allocateDescriptorSets(allocateInfo);
      // 材质 descriptor set 不随材质释放单独 free；材质单次加载，pool 在 shutdown 统一销毁。
      material.descriptorSet = std::move(allocatedSets.front());

      std::array<::vk::DescriptorImageInfo, 4> imageInfos{};
      std::array<::vk::WriteDescriptorSet, 4> writes{};
      for (std::size_t slot = 0; slot < imageInfos.size(); ++slot) {
        imageInfos[slot] =
            ::vk::DescriptorImageInfo{**sampler, *resolveTexture(material.textureHandles[slot], slot).view,
                                      ::vk::ImageLayout::eShaderReadOnlyOptimal};
        writes[slot]
            .setDstSet(*material.descriptorSet)
            .setDstBinding(static_cast<std::uint32_t>(slot))
            .setDescriptorType(::vk::DescriptorType::eCombinedImageSampler)
            .setImageInfo(imageInfos[slot]);
      }
      raiiDevice.updateDescriptorSets(writes, {});
      materials.emplace(upload.material.value, std::move(material));
      ++stats.uploaded_assets;
    }

    void processResourceChanges(const RenderSnapshot& snapshot) {
      YR_PROFILE_ZONE_N("Vulkan::processResourceChanges");
      for (AssetHandle handle : snapshot.releases.meshes) {
        auto it = meshes.find(handle.value);
        if (it != meshes.end()) {
          // frameSlot_ is the slot about to be used; the previous frame used the other slot.
          // With two frames in flight, retain the mesh until that previous slot's fence is waited.
          const std::uint32_t pendingSlot = (frameSlot_ + kFramesInFlight - 1) % kFramesInFlight;
          pendingMeshes[pendingSlot].push_back(std::move(it->second));
          meshes.erase(it);
          ++stats.released_assets;
        }
      }
      for (AssetHandle handle : snapshot.releases.materials) {
        if (materials.erase(handle.value) != 0) {
          ++stats.released_assets;
        }
      }
      for (AssetHandle handle : snapshot.releases.textures) {
        auto it = textures.find(handle.value);
        if (it != textures.end()) {
          const std::uint32_t pendingSlot = (frameSlot_ + kFramesInFlight - 1) % kFramesInFlight;
          pendingTextures[pendingSlot].push_back(std::move(it->second));
          textures.erase(it);
          ++stats.released_assets;
        }
      }
      for (const MeshUpload& upload : snapshot.uploads.meshes) {
        uploadMesh(upload);
      }
      uploadTextures(snapshot.uploads.textures);
      for (const MaterialUpload& upload : snapshot.uploads.materials) {
        uploadMaterial(upload);
      }
    }

    void shutdown() {
      if (!instance.has_value()) {
        return;
      }
      if (device.has_value()) {
        device->raiiDevice().waitIdle();
      }
      tracyVk.destroy();
      meshes.clear();
      materials.clear();
      textures.clear();
      for (auto& pending : pendingMeshes) {
        pending.clear();
      }
      for (auto& pending : pendingTextures) {
        pending.clear();
      }
      defaultTextures.clear();
      descriptorSets.clear();
      descriptorPool.reset();
      sampler.reset();
      shadowSampler.reset();
      shadowMap.reset();
      uploadCommandPool.reset();
      for (FrameBuffer& frame : frameBuffers) {
        if (frame.mapped != nullptr && device.has_value()) {
          frame.memory.unmapMemory();
          frame.mapped = nullptr;
        }
      }
      frameSync.reset();
      commandPool.reset();
      shadowPipeline.reset();
      meshPipeline.reset();
      depthBuffers.clear();
      swapchain.reset();
      for (FrameBuffer& frame : frameBuffers) {
        frame.buffer = nullptr;
        frame.memory = nullptr;
      }
      device.reset();
      surface.reset();
      const vk::DebugStats debugStats = instance->debugStats();
      lastValidationErrors = debugStats.errors;
      instance.reset();
      if (window.has_value()) {
        glfwSetWindowUserPointer(window->nativeHandle(), nullptr);
      }
      input.callbacks = {};
      inputInstalled = false;
      window.reset();
      stats = BackendStats{};
      YR_LOG_INFO("render.vk.backend", "shutdown validation_errors=" + std::to_string(debugStats.errors) +
                                           " validation_warnings=" + std::to_string(debugStats.warnings));
    }

    void installInputCallbacks() {
      if (!window.has_value() || inputInstalled) {
        return;
      }
      GLFWwindow* const handle = window->nativeHandle();
      glfwSetWindowUserPointer(handle, &input);
      glfwSetKeyCallback(handle, &keyThunk);
      glfwSetMouseButtonCallback(handle, &mouseButtonThunk);
      glfwSetCursorPosCallback(handle, &cursorPosThunk);
      glfwSetScrollCallback(handle, &scrollThunk);
      glfwSetCharCallback(handle, &characterThunk);
      inputInstalled = true;
    }

    bool tryRecreate() {
      try {
        device->raiiDevice().waitIdle();
        swapchain->recreate(*device, *surface, *window);
        depthBuffers.clear();
        createDepthBuffers();
        if (meshPipeline.has_value()) {
          meshPipeline->recreate(swapchain->format(), kDepthFormat);
        } else {
          meshPipeline.emplace(*device, swapchain->format(), kDepthFormat);
        }
        frameSync.reset();
        frameSync.emplace(*device, kFramesInFlight, swapchain->imageCount());
        frameSlot_ = 0;
        for (auto& pending : pendingMeshes) {
          pending.clear();
        }
        for (auto& pending : pendingTextures) {
          pending.clear();
        }
        YR_LOG_INFO("render.vk.backend", "swapchain 已重建 " + std::to_string(swapchain->extent().width) + "x" +
                                             std::to_string(swapchain->extent().height) +
                                             " imageCount=" + std::to_string(swapchain->imageCount()));
        return true;
      } catch (const std::exception& error) {
        YR_LOG_ERROR("render.vk.backend", std::string("swapchain 重建失败：") + error.what());
        return false;
      }
    }

    void renderFrame(const RenderSnapshot& snapshot) {
      if (!window.has_value() || !surface.has_value() || !device.has_value() || !swapchain.has_value() ||
          !meshPipeline.has_value() || !commandPool.has_value() || !frameSync.has_value()) {
        return;
      }

      const std::uint32_t slot = frameSlot_;
      const ::vk::raii::Device& raiiDevice = device->raiiDevice();
      {
        YR_PROFILE_ZONE_N("Vulkan::waitForFences");
        const ::vk::Result waitResult =
            raiiDevice.waitForFences(frameSync->inFlight(slot), ::vk::True, std::numeric_limits<std::uint64_t>::max());
        if (waitResult != ::vk::Result::eSuccess) {
          YR_LOG_ERROR("render.vk.backend", "waitForFences 失败：" + ::vk::to_string(waitResult));
          return;
        }
      }
      // This slot's fence has completed, so resources deferred to it are no longer in use.
      pendingMeshes[slot].clear();
      pendingTextures[slot].clear();
      updateFrameUniforms(slot, snapshot);

      bool acquiredSuboptimal = false;
      std::uint32_t imageIndex = 0;
      {
        YR_PROFILE_ZONE_N("Vulkan::acquireNextImage");
        const ::vk::ResultValue<std::uint32_t> acquired = swapchain->raiiHandle().acquireNextImage(
            std::numeric_limits<std::uint64_t>::max(), frameSync->imageAvailable(slot), nullptr);
        if (acquired.result == ::vk::Result::eErrorOutOfDateKHR) {
          (void)tryRecreate();
          return;
        }
        if (acquired.result != ::vk::Result::eSuccess && acquired.result != ::vk::Result::eSuboptimalKHR) {
          YR_LOG_ERROR("render.vk.backend", "acquireNextImage 失败：" + ::vk::to_string(acquired.result));
          return;
        }
        acquiredSuboptimal = acquired.result == ::vk::Result::eSuboptimalKHR;
        imageIndex = acquired.value;
      }

      raiiDevice.resetFences(frameSync->inFlight(slot));
      const ::vk::Image image = swapchain->image(imageIndex);
      const ::vk::Extent2D extent = swapchain->extent();
      const ::vk::CommandBuffer cmd = commandPool->commandBuffer(slot);
      cmd.reset();
      cmd.begin(::vk::CommandBufferBeginInfo{});

      // 阴影 pass 先于主 pass：只写 shadow map，不参与 BackendStats。
      // 限制：depth-only，不做材质采样/alpha mask（当前 Sponza/ToyCar 无 MASK 材质），只支持方向光。
      if (snapshot.shadow.enabled != 0 && shadowMap.has_value() && shadowPipeline.has_value()) {
        YR_PROFILE_ZONE_N("Vulkan::recordShadowPass");
        YR_VK_PROFILE_ZONE(tracyVk, cmd, "GPU::ShadowPass");
        const ::vk::ImageSubresourceRange shadowRange{::vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1};
        ::vk::ImageMemoryBarrier2 toShadowDepth{};
        toShadowDepth.setSrcStageMask(::vk::PipelineStageFlagBits2::eFragmentShader)
            .setSrcAccessMask(::vk::AccessFlagBits2::eShaderSampledRead)
            .setDstStageMask(::vk::PipelineStageFlagBits2::eEarlyFragmentTests |
                             ::vk::PipelineStageFlagBits2::eLateFragmentTests)
            .setDstAccessMask(::vk::AccessFlagBits2::eDepthStencilAttachmentRead |
                              ::vk::AccessFlagBits2::eDepthStencilAttachmentWrite)
            .setOldLayout(::vk::ImageLayout::eShaderReadOnlyOptimal)
            .setNewLayout(::vk::ImageLayout::eDepthAttachmentOptimal)
            .setSrcQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setDstQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setImage(shadowMap->image())
            .setSubresourceRange(shadowRange);
        ::vk::DependencyInfo shadowDependency{};
        shadowDependency.setImageMemoryBarriers(toShadowDepth);
        cmd.pipelineBarrier2(shadowDependency);

        ::vk::RenderingAttachmentInfo shadowDepthAttachment{};
        shadowDepthAttachment.setImageView(shadowMap->imageView())
            .setImageLayout(::vk::ImageLayout::eDepthAttachmentOptimal)
            .setLoadOp(::vk::AttachmentLoadOp::eClear)
            .setStoreOp(::vk::AttachmentStoreOp::eStore)
            .setClearValue(::vk::ClearValue{::vk::ClearDepthStencilValue{1.0F, 0}});
        ::vk::RenderingInfo shadowRenderingInfo{};
        shadowRenderingInfo.setRenderArea(::vk::Rect2D{{0, 0}, {kShadowSize, kShadowSize}})
            .setLayerCount(1)
            .setColorAttachmentCount(0)
            .setPDepthAttachment(&shadowDepthAttachment);
        cmd.beginRendering(shadowRenderingInfo);
        cmd.bindPipeline(::vk::PipelineBindPoint::eGraphics, shadowPipeline->handle());
        // 正高度视口：与 shader 里 ndc.xy * 0.5 + 0.5 的 uv 约定一致。
        cmd.setViewport(0, ::vk::Viewport{0.0F, 0.0F, static_cast<float>(kShadowSize), static_cast<float>(kShadowSize),
                                          0.0F, 1.0F});
        cmd.setScissor(0, ::vk::Rect2D{{0, 0}, {kShadowSize, kShadowSize}});
        for (const DrawItem& item : snapshot.items) {
          const auto meshIt = meshes.find(item.mesh.value);
          if (meshIt == meshes.end()) {
            continue;
          }
          const GpuMesh& mesh = meshIt->second;
          const std::array<::vk::Buffer, 1> vertexBuffers{*mesh.buffer};
          const std::array<::vk::DeviceSize, 1> offsets{0};
          cmd.bindVertexBuffers(0, vertexBuffers, offsets);
          cmd.bindIndexBuffer(*mesh.buffer, mesh.vertexBytes, ::vk::IndexType::eUint32);
          vk::ShadowPushConstants push{};
          push.model = toMat4(item.world).m_;
          push.lightViewProj = toMat4(snapshot.shadow.viewProj).m_;
          cmd.pushConstants<vk::ShadowPushConstants>(shadowPipeline->layout(), ::vk::ShaderStageFlagBits::eVertex, 0,
                                                     push);
          cmd.drawIndexed(mesh.indexCount, 1, 0, 0, 0);
        }
        cmd.endRendering();

        ::vk::ImageMemoryBarrier2 toShaderRead{};
        toShaderRead
            .setSrcStageMask(::vk::PipelineStageFlagBits2::eEarlyFragmentTests |
                             ::vk::PipelineStageFlagBits2::eLateFragmentTests)
            .setSrcAccessMask(::vk::AccessFlagBits2::eDepthStencilAttachmentRead |
                              ::vk::AccessFlagBits2::eDepthStencilAttachmentWrite)
            .setDstStageMask(::vk::PipelineStageFlagBits2::eFragmentShader)
            .setDstAccessMask(::vk::AccessFlagBits2::eShaderSampledRead)
            .setOldLayout(::vk::ImageLayout::eDepthAttachmentOptimal)
            .setNewLayout(::vk::ImageLayout::eShaderReadOnlyOptimal)
            .setSrcQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setDstQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setImage(shadowMap->image())
            .setSubresourceRange(shadowRange);
        shadowDependency.setImageMemoryBarriers(toShaderRead);
        cmd.pipelineBarrier2(shadowDependency);
      }

      {
        YR_PROFILE_ZONE_N("Vulkan::recordMainPass");
        const ::vk::ImageSubresourceRange colorRange{::vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1};
        ::vk::ImageMemoryBarrier2 toColorAttachment{};
        toColorAttachment.setSrcStageMask(::vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setSrcAccessMask(::vk::AccessFlagBits2::eNone)
            .setDstStageMask(::vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setDstAccessMask(::vk::AccessFlagBits2::eColorAttachmentWrite)
            .setOldLayout(::vk::ImageLayout::eUndefined)
            .setNewLayout(::vk::ImageLayout::eColorAttachmentOptimal)
            .setSrcQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setDstQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setImage(image)
            .setSubresourceRange(colorRange);
        ::vk::DependencyInfo dependency{};
        dependency.setImageMemoryBarriers(toColorAttachment);
        cmd.pipelineBarrier2(dependency);

        if (!depthInitialized[slot]) {
          ::vk::ImageMemoryBarrier2 toDepthAttachment{};
          toDepthAttachment.setSrcStageMask(::vk::PipelineStageFlagBits2::eNone)
              .setSrcAccessMask(::vk::AccessFlagBits2::eNone)
              .setDstStageMask(::vk::PipelineStageFlagBits2::eEarlyFragmentTests |
                               ::vk::PipelineStageFlagBits2::eLateFragmentTests)
              .setDstAccessMask(::vk::AccessFlagBits2::eDepthStencilAttachmentRead |
                                ::vk::AccessFlagBits2::eDepthStencilAttachmentWrite)
              .setOldLayout(::vk::ImageLayout::eUndefined)
              .setNewLayout(::vk::ImageLayout::eDepthAttachmentOptimal)
              .setSrcQueueFamilyIndex(::vk::QueueFamilyIgnored)
              .setDstQueueFamilyIndex(::vk::QueueFamilyIgnored)
              .setImage(depthBuffers[slot].image())
              .setSubresourceRange(::vk::ImageSubresourceRange{::vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1});
          dependency.setImageMemoryBarriers(toDepthAttachment);
          cmd.pipelineBarrier2(dependency);
        }

        {
          YR_VK_PROFILE_ZONE(tracyVk, cmd, "GPU::MainPass");
          ::vk::RenderingAttachmentInfo colorAttachment{};
          colorAttachment.setImageView(swapchain->imageView(imageIndex))
              .setImageLayout(::vk::ImageLayout::eColorAttachmentOptimal)
              .setLoadOp(::vk::AttachmentLoadOp::eClear)
              .setStoreOp(::vk::AttachmentStoreOp::eStore)
              .setClearValue(::vk::ClearValue{::vk::ClearColorValue{kClearColor}});
          ::vk::RenderingAttachmentInfo depthAttachment{};
          depthAttachment.setImageView(depthBuffers[slot].imageView())
              .setImageLayout(::vk::ImageLayout::eDepthAttachmentOptimal)
              .setLoadOp(::vk::AttachmentLoadOp::eClear)
              .setStoreOp(::vk::AttachmentStoreOp::eDontCare)
              .setClearValue(::vk::ClearValue{::vk::ClearDepthStencilValue{1.0F, 0}});
          ::vk::RenderingInfo renderingInfo{};
          renderingInfo.setRenderArea(::vk::Rect2D{{0, 0}, extent})
              .setLayerCount(1)
              .setColorAttachments(colorAttachment)
              .setPDepthAttachment(&depthAttachment);
          cmd.beginRendering(renderingInfo);
          cmd.bindPipeline(::vk::PipelineBindPoint::eGraphics, meshPipeline->handle());
          const std::array<::vk::DescriptorSet, 1> boundSets{*descriptorSets[slot]};
          cmd.bindDescriptorSets(::vk::PipelineBindPoint::eGraphics, meshPipeline->layout(), 0, boundSets, {});
          cmd.setViewport(0, ::vk::Viewport{0.0F, static_cast<float>(extent.height), static_cast<float>(extent.width),
                                            -static_cast<float>(extent.height), 0.0F, 1.0F});
          cmd.setScissor(0, ::vk::Rect2D{{0, 0}, extent});

          for (const DrawItem& item : snapshot.items) {
            const auto meshIt = meshes.find(item.mesh.value);
            const auto materialIt = materials.find(item.material.value);
            if (meshIt == meshes.end() || materialIt == materials.end()) {
              ++stats.missing_assets;
              continue;
            }
            const GpuMesh& mesh = meshIt->second;
            const GpuMaterial& material = materialIt->second;
            if (!*material.descriptorSet) {
              ++stats.missing_assets;
              continue;
            }
            const std::array<::vk::DescriptorSet, 1> materialSets{*material.descriptorSet};
            cmd.bindDescriptorSets(::vk::PipelineBindPoint::eGraphics, meshPipeline->layout(), 1, materialSets, {});
            const std::array<::vk::Buffer, 1> vertexBuffers{*mesh.buffer};
            const std::array<::vk::DeviceSize, 1> offsets{0};
            cmd.bindVertexBuffers(0, vertexBuffers, offsets);
            cmd.bindIndexBuffer(*mesh.buffer, mesh.vertexBytes, ::vk::IndexType::eUint32);

            vk::MeshPushConstants push{};
            push.model = toMat4(item.world).m_;
            push.baseColorFactor = material.baseColorFactor;
            push.emissiveNormalScale = {material.emissive[0], material.emissive[1], material.emissive[2],
                                        material.normalScale};
            push.materialParams = {material.metallic, material.roughness, material.alphaCutoff,
                                   material.alphaMode == MaterialAlphaMode::kMask ? 1.0F : 0.0F};
            cmd.pushConstants<vk::MeshPushConstants>(
                meshPipeline->layout(), ::vk::ShaderStageFlagBits::eVertex | ::vk::ShaderStageFlagBits::eFragment, 0,
                push);
            cmd.drawIndexed(mesh.indexCount, 1, 0, 0, 0);
            ++stats.draw_calls;
            stats.triangles += mesh.indexCount / 3;
          }
          cmd.endRendering();
        }

        ::vk::ImageMemoryBarrier2 toPresent{};
        toPresent.setSrcStageMask(::vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setSrcAccessMask(::vk::AccessFlagBits2::eColorAttachmentWrite)
            .setDstStageMask(::vk::PipelineStageFlagBits2::eNone)
            .setDstAccessMask(::vk::AccessFlagBits2::eNone)
            .setOldLayout(::vk::ImageLayout::eColorAttachmentOptimal)
            .setNewLayout(::vk::ImageLayout::ePresentSrcKHR)
            .setSrcQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setDstQueueFamilyIndex(::vk::QueueFamilyIgnored)
            .setImage(image)
            .setSubresourceRange(colorRange);
        dependency.setImageMemoryBarriers(toPresent);
        cmd.pipelineBarrier2(dependency);
      }
      YR_VK_PROFILE_COLLECT(tracyVk, cmd);
      cmd.end();

      {
        YR_PROFILE_ZONE_N("Vulkan::submit");
        ::vk::SemaphoreSubmitInfo waitSemaphore{};
        waitSemaphore.setSemaphore(frameSync->imageAvailable(slot))
            .setStageMask(::vk::PipelineStageFlagBits2::eColorAttachmentOutput);
        ::vk::CommandBufferSubmitInfo commandBufferInfo{};
        commandBufferInfo.setCommandBuffer(cmd);
        ::vk::SemaphoreSubmitInfo signalSemaphore{};
        signalSemaphore.setSemaphore(frameSync->renderFinished(imageIndex))
            .setStageMask(::vk::PipelineStageFlagBits2::eColorAttachmentOutput);
        ::vk::SubmitInfo2 submitInfo{};
        submitInfo.setWaitSemaphoreInfos(waitSemaphore)
            .setCommandBufferInfos(commandBufferInfo)
            .setSignalSemaphoreInfos(signalSemaphore);
        device->graphicsQueue().submit2(submitInfo, frameSync->inFlight(slot));
      }
      depthInitialized[slot] = true;

      const ::vk::SwapchainKHR swapchainHandle = swapchain->handle();
      const ::vk::Semaphore renderFinished = frameSync->renderFinished(imageIndex);
      const ::vk::PresentInfoKHR presentInfo{1, &renderFinished, 1, &swapchainHandle, &imageIndex, nullptr, nullptr};
      ::vk::Result presentResult = ::vk::Result::eSuccess;
      {
        YR_PROFILE_ZONE_N("Vulkan::presentKHR");
        presentResult = device->presentQueue().presentKHR(presentInfo);
      }
      frameSlot_ = (frameSlot_ + 1) % frameSync->framesInFlight();

      if (presentResult != ::vk::Result::eSuccess && presentResult != ::vk::Result::eSuboptimalKHR &&
          presentResult != ::vk::Result::eErrorOutOfDateKHR) {
        YR_LOG_ERROR("render.vk.backend", "presentKHR 失败：" + ::vk::to_string(presentResult));
        return;
      }
      if (acquiredSuboptimal || presentResult == ::vk::Result::eErrorOutOfDateKHR ||
          presentResult == ::vk::Result::eSuboptimalKHR) {
        (void)tryRecreate();
      }
    }
  };

  VulkanBackend::VulkanBackend() : impl_(std::make_unique<Impl>()) {}

  VulkanBackend::~VulkanBackend() {
    shutdown();
  }

  bool VulkanBackend::initialize(const BackendConfig& /*config*/) {
    try {
      impl_->window.emplace();
      impl_->installInputCallbacks();
      impl_->instance.emplace();
      impl_->surface.emplace(*impl_->instance, *impl_->window);
      impl_->device.emplace(*impl_->instance, *impl_->surface);
      impl_->swapchain.emplace(*impl_->device, *impl_->surface, *impl_->window);
      impl_->createDepthBuffers();
      impl_->meshPipeline.emplace(*impl_->device, impl_->swapchain->format(), kDepthFormat);
      impl_->shadowPipeline.emplace(*impl_->device, kDepthFormat);
      impl_->shadowMap.emplace(*impl_->device, ::vk::Extent2D{kShadowSize, kShadowSize}, kDepthFormat);
      ::vk::SamplerCreateInfo shadowSamplerInfo{};
      shadowSamplerInfo.setMagFilter(::vk::Filter::eNearest)
          .setMinFilter(::vk::Filter::eNearest)
          .setMipmapMode(::vk::SamplerMipmapMode::eNearest)
          .setAddressModeU(::vk::SamplerAddressMode::eClampToEdge)
          .setAddressModeV(::vk::SamplerAddressMode::eClampToEdge)
          .setAddressModeW(::vk::SamplerAddressMode::eClampToEdge)
          .setMinLod(0.0F)
          .setMaxLod(0.0F);
      impl_->shadowSampler.emplace(impl_->device->raiiDevice(), shadowSamplerInfo);
      impl_->commandPool.emplace(*impl_->device, kFramesInFlight);
      impl_->frameSync.emplace(*impl_->device, kFramesInFlight, impl_->swapchain->imageCount());
      ::vk::SamplerCreateInfo samplerInfo{};
      samplerInfo.setMagFilter(::vk::Filter::eLinear)
          .setMinFilter(::vk::Filter::eLinear)
          .setMipmapMode(::vk::SamplerMipmapMode::eLinear)
          .setAddressModeU(::vk::SamplerAddressMode::eRepeat)
          .setAddressModeV(::vk::SamplerAddressMode::eRepeat)
          .setAddressModeW(::vk::SamplerAddressMode::eRepeat)
          .setMinLod(0.0F)
          .setMaxLod(0.0F);
      impl_->sampler.emplace(impl_->device->raiiDevice(), samplerInfo);
      impl_->uploadCommandPool.emplace(*impl_->device, 1);
      impl_->tracyVk.init(impl_->device->physicalDevice(), *impl_->device, impl_->uploadCommandPool->commandBuffer(0));
      impl_->createFrameResources();
      impl_->createDefaultTextures();
      impl_->transitionShadowToShaderRead();
    } catch (const std::exception& error) {
      YR_LOG_ERROR("render.vk.backend", std::string("初始化失败：") + error.what());
      impl_->lastValidationErrors = 0;
      impl_->shutdown();
      return false;
    }
    impl_->stats = BackendStats{};
    YR_LOG_INFO("render.vk.backend", "初始化完成 framesInFlight=" + std::to_string(kFramesInFlight) +
                                         " imageCount=" + std::to_string(impl_->swapchain->imageCount()));
    return true;
  }

  void VulkanBackend::shutdown() {
    impl_->shutdown();
  }

  void VulkanBackend::present(const RenderSnapshot& snapshot) {
    YR_PROFILE_ZONE_N("Vulkan::present");
    impl_->stats = BackendStats{};
    impl_->stats.items = snapshot.items.size();
    impl_->stats.snapshot_bytes = snapshotByteSize(snapshot);
    if (impl_->device.has_value()) {
      impl_->processResourceChanges(snapshot);
    }
    if (!impl_->window.has_value() || !impl_->swapchain.has_value() || !impl_->device.has_value() ||
        !impl_->surface.has_value() || !impl_->commandPool.has_value()) {
      return;
    }
    if (impl_->window->width() <= 0 || impl_->window->height() <= 0) {
      return;
    }
    if (!impl_->frameSync.has_value() || !impl_->meshPipeline.has_value()) {
      (void)impl_->tryRecreate();
      return;
    }
    if (impl_->swapchain->needsRecreate(*impl_->device, *impl_->surface, *impl_->window)) {
      if (!impl_->tryRecreate()) {
        return;
      }
    }
    impl_->renderFrame(snapshot);
  }

  const char* VulkanBackend::name() const noexcept {
    return "vulkan";
  }

  BackendStats VulkanBackend::last_frame_stats() const noexcept {
    return impl_->stats;
  }

  void VulkanBackend::pollEvents() {
    if (impl_->window.has_value()) {
      impl_->window->pollEvents();
    }
  }

  void VulkanBackend::setCursorCaptured(bool captured) {
    if (impl_->window.has_value()) {
      impl_->window->setCursorCaptured(captured);
    }
  }

  bool VulkanBackend::cursorCaptured() const noexcept {
    return impl_->window.has_value() && impl_->window->cursorCaptured();
  }

  bool VulkanBackend::shouldClose() const noexcept {
    return !impl_->window.has_value() || impl_->window->shouldClose();
  }

  bool VulkanBackend::isKeyDown(Key key) const noexcept {
    if (!impl_->window.has_value()) {
      return false;
    }
    const int glfwKey = toGlfwKey(key);
    if (glfwKey == GLFW_KEY_UNKNOWN) {
      return false;
    }
    return glfwGetKey(impl_->window->nativeHandle(), glfwKey) == GLFW_PRESS;
  }

  void VulkanBackend::setInputCallbacks(InputCallbacks callbacks) {
    impl_->input.callbacks = std::move(callbacks);
    impl_->installInputCallbacks();
  }

  std::uint32_t VulkanBackend::validationErrorCount() const noexcept {
    if (impl_->instance.has_value()) {
      return impl_->instance->debugStats().errors;
    }
    return impl_->lastValidationErrors;
  }

  std::unique_ptr<RendererBackend> create_vulkan_backend() {
    return std::make_unique<VulkanBackend>();
  }

} // namespace yr::render
