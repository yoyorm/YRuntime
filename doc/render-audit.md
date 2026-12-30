# 当前渲染模块调查与改造切口总结（2026-12-30）

> 对应 ADR [`D37`](06-decisions.md)。本文基于真实源码核查整个渲染链路（`RenderExtractSystem` → `RenderSnapshot` → `VulkanBackend` → GLSL Shaders），梳理“已有扎实底座”与“真实高危/瓶颈点”，作为后续单点改造（消除 `vkQueueWaitIdle` + 材质 GPU UAF）的直接开工参考。

---

## 1. 全链路架构现状（扎实底座）

```text
SceneTree (MeshInstanceNode / LightNode)
  └─[阶段 10] RenderExtractSystem::extract()          (engine/engine/src/render_extract.cpp)
       └─ 产出纯值 POD RenderSnapshot (v3)            (engine/render/iface/)
            ├─ uploads  (Mesh / Texture / Material 增量)
            ├─ releases (本帧消失的 UID 列表)
            └─ items[] + camera + lights[≤8] + shadow
  └─[阶段 11] VulkanBackend::present(snapshot)        (engine/render/vulkan/src/vulkan_backend.cpp)
       ├─ processResourceChanges(): releases → uploads
       └─ renderFrame(): waitFence → UBO → acquire → ShadowPass(2048² D32) → MainPass(PBR) → submit2 → present
```

**做得好的部分（直接复用，不动骨架）**：
1. **严格解耦**：`yr_render_iface` 只依赖 `yr_core` 与 std；`VulkanBackend` 用 PIMPL 隔离全部 Vulkan/GLFW 类型，`check_deps.py` 强制其余层零图形 API 包含；`NullBackend` + `encodeSnapshot`/`decodeSnapshot`（v3）支持无 GPU 测试与回放。
2. **现代 Vulkan 1.3 基线**：已启用 `dynamicRendering` + `synchronization2`，无冗余 RenderPass/Framebuffer 样板；`FrameSync` 正确区分 per-slot（`imageAvailable`/`inFlight`）与 per-swapchain-image（`renderFinished`）；`Swapchain::recreate()` 具备强异常安全。
3. **Tracy CPU/GPU 埋点已就位**：`vulkan_backend.cpp` 已覆盖 `uploadMesh`、`createGpuTextures.AllocCopy`、`createGpuTextures.WaitIdle`、`waitForFences`、`recordShadowPass`/`recordMainPass`、`GPU::ShadowPass`/`GPU::MainPass` 与 `YR_VK_PROFILE_COLLECT`。

---

## 2. 真实硬伤与性能瓶颈（按严重度排序）

### A. 正确性与崩溃级硬伤（必修）

| # | 问题 | 源码锚点 | 触发后果 |
|---|---|---|---|
| **R1** | **材质释放立即销毁在飞 `DescriptorSet`（GPU UAF）** | `vulkan_backend.cpp:259, 697-701` | `GpuMaterial` 持有 `vk::raii::DescriptorSet`；`materials.erase()` 立刻调用 `vkFreeDescriptorSets`，而上一帧 command buffer 仍在 GPU 上执行绑定/采样，引发 Validation Error 与 GPU UAF（mesh/texture 走了 `pending*` 延迟队列，唯独 material 漏了）。 |
| **R2** | **255 材质硬上限且无扩容** | `vulkan_backend.cpp:355-363, 660-663` | 单个 `DescriptorPool` 写死 `maxSets = kFramesInFlight + 256`、`1024` combined image samplers；且 `present()` 未捕获 `vk::OutOfPoolMemoryError`，大场景或反复切场景会直接抛异常崩溃。 |
| **R3** | **着色器 `discard` 位于 `dFdx`/`dFdy` 之前 & 非均匀缩放法线错** | `mesh.frag:97-105`<br>`mesh.vert:42` | Alpha mask 丢弃像素后再算屏幕空间导数（`dFdx/dFdy`）构造 TBN，在 2×2 quad 边界产生未定义导数伪影；顶点着色器直接 `mat3(pc.model) * normal` 未做逆转置，非均匀缩放下法线畸变。 |
| **R4** | **纹理单独释放可能让存活材质悬垂引用 `VkImageView`** | `vulkan_backend.cpp:668-675, 702-710` | `GpuMaterial` 在上传时把 `VkImageView` 写死进 DescriptorSet；若纹理被 release 而引用它的材质仍存活，下一帧采样会踩到已销毁的 ImageView。 |

### B. 同步停顿与内存/提交瓶颈（核心改造切口）

| # | 瓶颈 | 源码锚点 | 现状代价 |
|---|---|---|---|
| **P1** | **纹理上传同步 `graphicsQueue().waitIdle()`** | `vulkan_backend.cpp:543-552` | 每帧有新纹理到达时，`createGpuTextures()` 临时逐张分配 staging buffer + device memory，录制拷贝后调用 **`graphicsQueue().waitIdle()`** 彻底排空整个 GPU 队列（连带等完正在渲染的上一帧），直接制造流式期主线程 P99 卡顿尖刺。 |
| **P2** | **批内 Barrier 未合并 + 每资源独立 `vkAllocateMemory`** | `vulkan_backend.cpp:449-541, 617-633` | 每张纹理/每个网格/每块临时 staging 都单独调 `vkAllocateMemory`（易撞驱程 `maxMemoryAllocationCount` 限制，Sponza 405 mesh + 72 texture 就有近 500 次分配）；批内 N 张纹理插入 `2N` 条独立 `pipelineBarrier2` 而非 2 条批量 barrier。 |
| **P3** | **Mesh 长期驻留在 `HOST_VISIBLE` 内存** | `vulkan_backend.cpp:617-634` | `uploadMesh()` 直接把 374 万面 Sponza 顶点/索引放进 `HostVisible | HostCoherent` 系统内存（经 PCIe/BAR 读取），而不是 `DEVICE_LOCAL` 显存，牺牲了 GPU 顶点抓取带宽。 |
| **P4** | **上传链路冗余深拷贝** | `render_extract.cpp:49`<br>`vulkan_backend.cpp:572` | 纹理字节经历 `AssetDatabase::rgba8` → `RenderSnapshot::uploads` 深拷贝 → `uploadTextures()` 再次按值拷贝 `validUploads` → `memcpy` 到 staging → GPU 拷贝；Mesh 同样逐顶点复制到 snapshot 再拷贝到 buffer。 |
| **P5** | **每帧无排序/无剔除 + 3× `unordered_map` 查找 + CPU 每帧堆分配** | `render_extract.cpp:208-221`<br>`vulkan_backend.cpp:926-955` | `RenderExtractSystem::extract()` 每帧重建 3 个 `unordered_set` 且每节点 2 次 `dynamic_cast`；渲染循环按前序遍历顺序逐 item `unordered_map::find` 并重复 `bindDescriptorSets` / `bindVertexBuffers`（Sponza 405 items，无视锥剔除、无按材质/网格排序，且 Shadow Pass 与 Main Pass 均全量绘制 374 万面）。 |
| **P6** | **平台窗口与输入耦合 + 每帧多余能力查询** | `vulkan_backend.cpp:92-248, 1179-1183` | GLFW 窗口、5 个输入 thunk 与 `VulkanBackend` 混在一个 1292 行文件里，阻塞离屏模式；`present()` 每帧调用 `swapchain->needsRecreate()` 触发 `vkGetPhysicalDeviceSurfaceCapabilitiesKHR`。 |

---

## 3. 下一步聚焦切口（低复杂度、高含金量）

按 **ADR D37**，寒假开工只打穿下面一条清晰主线（不做全库重写、不引入冗余依赖）：

1. **Step 1 · 抓改造前实证基线**：用 `profile-vk` 跑 Sponza（`--async-textures`），在 Tracy 中直接录下 `Vulkan::createGpuTextures.WaitIdle` 与 `Vulkan::present` 的真实停顿尖刺，并用 RenderDoc 抓 1 帧确认 Pass 与资源绑定状态。
2. **Step 2 · 止血 GPU UAF 与池上限（R1 + R2 + R3）**：
   - 新增 `pendingMaterials[kFramesInFlight]`，将 `materials.erase()` 延后到对应 slot fence 完成后释放；
   - `DescriptorPool` 改为按需追加的 `std::vector<vk::raii::DescriptorPool>`，解除 255 上限；
   - 顺手修正 `mesh.frag`（`dFdx`/`dFdy` 移到 `discard` 前）与 `mesh.vert`（或法线矩阵）。
3. **Step 3 · 干掉 `vkQueueWaitIdle`：Fence + 持久映射 Staging Ring 分帧异步上传（P1 + P2 + P3）**：
   - 初始化 1 块固定大小（如 32–64 MiB）持久映射的 `HOST_VISIBLE | HOST_COHERENT` Staging Ring Buffer，配合 per-slot Fence 回收区间（无需每张图 `vkAllocateMemory` / `map` / `unmap`）；
   - 将本帧上传（纹理 + 迁入 `DEVICE_LOCAL` 的 Mesh）按每帧字节预算录进当前帧 command buffer（或独立 upload command buffer + Fence/Semaphore），**批内合并为 2 次 `pipelineBarrier2`**，流式窗口内 `graphicsQueue().waitIdle()` 降至 **0 次**；
   - 去掉 `uploadTextures()` 对 `validUploads` 的多余整图深拷贝（直接存指针/索引）。
4. **Step 4 · 前后对比实证**：同一 Sponza 场景重抓 Tracy 与 RenderDoc，对比 `WaitIdle` 消失前后的流式期主线程 P95/P99/Max 帧耗时与单帧 GPU 行为，完成收尾。

*(视锥剔除 + AABB、DrawItem 排序合批、VMA、离屏模式均作为后续独立可选切口，完成上述主线后再按兴趣决定是否继续。)*
