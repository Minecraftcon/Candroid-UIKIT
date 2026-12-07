#pragma once

#include "render_backend.hpp"
#include "sdf_shaders_spv.hpp"
#include <cui/cui.hpp>

#if CUI_BACKEND_VULKAN && defined(__ANDROID__)

#ifndef VK_USE_PLATFORM_ANDROID_KHR
  #define VK_USE_PLATFORM_ANDROID_KHR
#endif
#ifndef VK_NO_PROTOTYPES
  #define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>
#include <android/native_window.h>
#include <dlfcn.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace cui::compose {

class VulkanRenderer {
public:
    bool initialized() const { return device_ != VK_NULL_HANDLE && pipeline_ != VK_NULL_HANDLE; }

    bool init(ANativeWindow* window) {
        if (!window) return false;
        window_ = window;

        lib_ = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        if (!lib_) { CUI_LOGE("Vulkan: dlopen(libvulkan.so) failed"); return false; }

        pfn_get_inst_proc_ = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib_, "vkGetInstanceProcAddr"));
        if (!pfn_get_inst_proc_) { CUI_LOGE("Vulkan: vkGetInstanceProcAddr missing"); shutdown(); return false; }

        auto pfn_create_inst = reinterpret_cast<PFN_vkCreateInstance>(pfn_get_inst_proc_(nullptr, "vkCreateInstance"));
        if (!pfn_create_inst) { CUI_LOGE("Vulkan: vkCreateInstance missing"); shutdown(); return false; }

        VkApplicationInfo app_info{};
        app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app_info.pApplicationName = "cui_compose";
        app_info.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        app_info.pEngineName = "cui";
        app_info.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        app_info.apiVersion = VK_API_VERSION_1_0;

        const char* inst_exts[] = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            VK_KHR_ANDROID_SURFACE_EXTENSION_NAME,
        };
        VkInstanceCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ici.pApplicationInfo = &app_info;
        ici.enabledExtensionCount = 2;
        ici.ppEnabledExtensionNames = inst_exts;

        VkResult ir = pfn_create_inst(&ici, nullptr, &instance_);
        if (ir != VK_SUCCESS) {
            CUI_LOGE("Vulkan: vkCreateInstance failed (%d)", static_cast<int>(ir));
            shutdown();
            return false;
        }

        if (!load_instance_procs()) { CUI_LOGE("Vulkan: load_instance_procs failed"); shutdown(); return false; }

        VkAndroidSurfaceCreateInfoKHR sci{};
        sci.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
        sci.window = window;
        VkResult sr = vkCreateAndroidSurfaceKHR_(instance_, &sci, nullptr, &surface_);
        if (sr != VK_SUCCESS) {
            CUI_LOGE("Vulkan: vkCreateAndroidSurfaceKHR failed (%d)", static_cast<int>(sr));
            shutdown();
            return false;
        }

        if (!pick_device_and_create()) { CUI_LOGE("Vulkan: pick_device_and_create failed"); shutdown(); return false; }
        if (!load_device_procs()) { CUI_LOGE("Vulkan: load_device_procs failed"); shutdown(); return false; }
        if (!create_shared_objects()) { CUI_LOGE("Vulkan: create_shared_objects failed"); shutdown(); return false; }

        int w = ANativeWindow_getWidth(window);
        int h = ANativeWindow_getHeight(window);
        if (!recreate_swapchain(w, h)) { CUI_LOGE("Vulkan: recreate_swapchain(%dx%d) failed", w, h); shutdown(); return false; }

        // Create 1x1 fallback textures (R8 font + RGBA8 white)
        uint8_t white_r8 = 255;
        fallback_font_tex_ = upload_texture(&white_r8, 1, 1, false);
        uint32_t white_rgba = 0xFFFFFFFFu;
        fallback_rgba_tex_ = upload_texture(&white_rgba, 1, 1, true);
        CUI_LOGI("Vulkan: initialized swapchain %ux%u format=%d fallback=(%u,%u)",
                 swap_extent_.width, swap_extent_.height, static_cast<int>(swap_format_),
                 fallback_font_tex_, fallback_rgba_tex_);
        return fallback_font_tex_ != 0 && fallback_rgba_tex_ != 0;
    }

    void shutdown() {
        if (device_ != VK_NULL_HANDLE) {
            vkDeviceWaitIdle_(device_);
            for (auto& kv : textures_) {
                destroy_vk_tex(kv.second);
            }
            textures_.clear();
            fallback_font_tex_ = 0;
            fallback_rgba_tex_ = 0;

            destroy_swapchain();

            for (size_t i = 0; i < kFrames; ++i) {
                if (frames_[i].inst_buf) vkDestroyBuffer_(device_, frames_[i].inst_buf, nullptr);
                if (frames_[i].inst_mem) vkFreeMemory_(device_, frames_[i].inst_mem, nullptr);
                if (frames_[i].img_avail) vkDestroySemaphore_(device_, frames_[i].img_avail, nullptr);
                if (frames_[i].render_done) vkDestroySemaphore_(device_, frames_[i].render_done, nullptr);
                if (frames_[i].in_flight) vkDestroyFence_(device_, frames_[i].in_flight, nullptr);
                frames_[i] = FrameSync{};
            }

            if (pipeline_) { vkDestroyPipeline_(device_, pipeline_, nullptr); pipeline_ = VK_NULL_HANDLE; }
            if (pipeline_layout_) { vkDestroyPipelineLayout_(device_, pipeline_layout_, nullptr); pipeline_layout_ = VK_NULL_HANDLE; }
            if (render_pass_) { vkDestroyRenderPass_(device_, render_pass_, nullptr); render_pass_ = VK_NULL_HANDLE; }
            if (desc_pool_) { vkDestroyDescriptorPool_(device_, desc_pool_, nullptr); desc_pool_ = VK_NULL_HANDLE; }
            if (font_dsl_) { vkDestroyDescriptorSetLayout_(device_, font_dsl_, nullptr); font_dsl_ = VK_NULL_HANDLE; }
            if (tex_dsl_) { vkDestroyDescriptorSetLayout_(device_, tex_dsl_, nullptr); tex_dsl_ = VK_NULL_HANDLE; }
            if (sampler_) { vkDestroySampler_(device_, sampler_, nullptr); sampler_ = VK_NULL_HANDLE; }
            if (cmd_pool_) { vkDestroyCommandPool_(device_, cmd_pool_, nullptr); cmd_pool_ = VK_NULL_HANDLE; }
            vkDestroyDevice_(device_, nullptr);
            device_ = VK_NULL_HANDLE;
        }
        if (surface_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE && vkDestroySurfaceKHR_) {
            vkDestroySurfaceKHR_(instance_, surface_, nullptr);
            surface_ = VK_NULL_HANDLE;
        }
        if (instance_ != VK_NULL_HANDLE && vkDestroyInstance_) {
            vkDestroyInstance_(instance_, nullptr);
            instance_ = VK_NULL_HANDLE;
        }
        if (lib_) {
            dlclose(lib_);
            lib_ = nullptr;
        }
        window_ = nullptr;
    }

    uint32_t upload_texture(const void* pixels, int w, int h, bool rgba) {
        if (!device_ || !pixels || w <= 0 || h <= 0) return 0;
        VkFormat fmt = rgba ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8_UNORM;
        VkDeviceSize byte_sz = static_cast<VkDeviceSize>(w) * static_cast<VkDeviceSize>(h) * (rgba ? 4u : 1u);

        VkBuffer stg_buf = VK_NULL_HANDLE;
        VkDeviceMemory stg_mem = VK_NULL_HANDLE;
        if (!create_buffer(byte_sz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           stg_buf, stg_mem)) {
            return 0;
        }
        void* mapped = nullptr;
        vkMapMemory_(device_, stg_mem, 0, byte_sz, 0, &mapped);
        std::memcpy(mapped, pixels, static_cast<size_t>(byte_sz));
        vkUnmapMemory_(device_, stg_mem);

        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = fmt;
        ici.extent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
        ici.mipLevels = 1;
        ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        VkImage img = VK_NULL_HANDLE;
        if (vkCreateImage_(device_, &ici, nullptr, &img) != VK_SUCCESS) {
            vkDestroyBuffer_(device_, stg_buf, nullptr);
            vkFreeMemory_(device_, stg_mem, nullptr);
            return 0;
        }
        VkMemoryRequirements mr{};
        vkGetImageMemoryRequirements_(device_, img, &mr);
        uint32_t mem_idx = find_memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkMemoryAllocateInfo mai{};
        mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = mem_idx;
        VkDeviceMemory img_mem = VK_NULL_HANDLE;
        if (vkAllocateMemory_(device_, &mai, nullptr, &img_mem) != VK_SUCCESS) {
            vkDestroyImage_(device_, img, nullptr);
            vkDestroyBuffer_(device_, stg_buf, nullptr);
            vkFreeMemory_(device_, stg_mem, nullptr);
            return 0;
        }
        vkBindImageMemory_(device_, img, img_mem, 0);

        VkCommandBuffer cmd = begin_one_shot();
        transition_image(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy reg{};
        reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        reg.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
        vkCmdCopyBufferToImage_(cmd, stg_buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
        transition_image(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        end_one_shot(cmd);

        vkDestroyBuffer_(device_, stg_buf, nullptr);
        vkFreeMemory_(device_, stg_mem, nullptr);

        VkImageViewCreateInfo ivci{};
        ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivci.image = img;
        ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivci.format = fmt;
        ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageView view = VK_NULL_HANDLE;
        if (vkCreateImageView_(device_, &ivci, nullptr, &view) != VK_SUCCESS) {
            vkDestroyImage_(device_, img, nullptr);
            vkFreeMemory_(device_, img_mem, nullptr);
            return 0;
        }

        VkDescriptorSetAllocateInfo dsai{};
        dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool = desc_pool_;
        dsai.descriptorSetCount = 1;
        dsai.pSetLayouts = &tex_dsl_;
        VkDescriptorSet dset = VK_NULL_HANDLE;
        if (vkAllocateDescriptorSets_(device_, &dsai, &dset) != VK_SUCCESS) {
            vkDestroyImageView_(device_, view, nullptr);
            vkDestroyImage_(device_, img, nullptr);
            vkFreeMemory_(device_, img_mem, nullptr);
            return 0;
        }

        VkDescriptorImageInfo dii{};
        dii.sampler = sampler_;
        dii.imageView = view;
        dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkWriteDescriptorSet wds{};
        wds.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        wds.dstSet = dset;
        wds.dstBinding = 0;
        wds.descriptorCount = 1;
        wds.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        wds.pImageInfo = &dii;
        vkUpdateDescriptorSets_(device_, 1, &wds, 0, nullptr);

        uint32_t id = next_tex_id_++;
        textures_[id] = VkTex{img, img_mem, view, dset, w, h, rgba};
        return id;
    }

    bool update_texture(uint32_t tex_id, const void* pixels, int w, int h, bool rgba) {
        if (!device_ || !tex_id || !pixels || w <= 0 || h <= 0) return false;
        auto it = textures_.find(tex_id);
        if (it == textures_.end() || it->second.w != w || it->second.h != h || it->second.rgba != rgba) {
            return false;
        }
        VkDeviceSize byte_sz = static_cast<VkDeviceSize>(w) * static_cast<VkDeviceSize>(h) * (rgba ? 4u : 1u);
        VkBuffer stg_buf = VK_NULL_HANDLE;
        VkDeviceMemory stg_mem = VK_NULL_HANDLE;
        if (!create_buffer(byte_sz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           stg_buf, stg_mem)) {
            return false;
        }
        void* mapped = nullptr;
        vkMapMemory_(device_, stg_mem, 0, byte_sz, 0, &mapped);
        std::memcpy(mapped, pixels, static_cast<size_t>(byte_sz));
        vkUnmapMemory_(device_, stg_mem);

        VkCommandBuffer cmd = begin_one_shot();
        transition_image(cmd, it->second.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy reg{};
        reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        reg.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
        vkCmdCopyBufferToImage_(cmd, stg_buf, it->second.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
        transition_image(cmd, it->second.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        end_one_shot(cmd);

        vkDestroyBuffer_(device_, stg_buf, nullptr);
        vkFreeMemory_(device_, stg_mem, nullptr);
        return true;
    }

    void destroy_texture(uint32_t tex_id) {
        if (!device_ || !tex_id) return;
        auto it = textures_.find(tex_id);
        if (it == textures_.end()) return;
        vkDeviceWaitIdle_(device_);
        destroy_vk_tex(it->second);
        textures_.erase(it);
    }

    void render(const cui::DrawList& list, int physical_w, int physical_h,
                uint32_t override_font_tex = 0,
                const std::vector<TextureBinding>& tex_bindings = {}) {
        if (!initialized() || physical_w <= 0 || physical_h <= 0) return;
        if (static_cast<uint32_t>(physical_w) != swap_extent_.width ||
            static_cast<uint32_t>(physical_h) != swap_extent_.height) {
            recreate_swapchain(physical_w, physical_h);
        }
        if (swapchain_ == VK_NULL_HANDLE) return;

        FrameSync& fr = frames_[frame_idx_];
        vkWaitForFences_(device_, 1, &fr.in_flight, VK_TRUE, UINT64_MAX);

        uint32_t img_idx = 0;
        VkResult res = vkAcquireNextImageKHR_(device_, swapchain_, UINT64_MAX, fr.img_avail, VK_NULL_HANDLE, &img_idx);
        if (res == VK_ERROR_OUT_OF_DATE_KHR) {
            recreate_swapchain(physical_w, physical_h);
            return;
        }
        if (res != VK_SUCCESS && res != VK_SUBOPTIMAL_KHR) return;

        vkResetFences_(device_, 1, &fr.in_flight);

        const auto& instances = list.instances();
        const size_t total = instances.size();
        if (total > fr.inst_cap) {
            size_t new_cap = std::max(total, fr.inst_cap ? fr.inst_cap * 2 : size_t{1024});
            if (fr.inst_buf) vkDestroyBuffer_(device_, fr.inst_buf, nullptr);
            if (fr.inst_mem) vkFreeMemory_(device_, fr.inst_mem, nullptr);
            fr.inst_buf = VK_NULL_HANDLE;
            fr.inst_mem = VK_NULL_HANDLE;
            fr.inst_mapped = nullptr;
            if (!create_buffer(static_cast<VkDeviceSize>(new_cap * sizeof(cui::DrawInstance)),
                               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                               fr.inst_buf, fr.inst_mem)) {
                return;
            }
            vkMapMemory_(device_, fr.inst_mem, 0, VK_WHOLE_SIZE, 0, &fr.inst_mapped);
            fr.inst_cap = new_cap;
        }
        if (total > 0 && fr.inst_mapped) {
            std::memcpy(fr.inst_mapped, instances.data(), total * sizeof(cui::DrawInstance));
        }

        vkResetCommandBuffer_(fr.cmd, 0);
        VkCommandBufferBeginInfo cbi{};
        cbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer_(fr.cmd, &cbi);

        VkClearValue clear_val{};
        clear_val.color = {{0.0f, 0.0f, 0.0f, 1.0f}};
        VkRenderPassBeginInfo rpbi{};
        rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpbi.renderPass = render_pass_;
        rpbi.framebuffer = framebuffers_[img_idx];
        rpbi.renderArea = {{0, 0}, swap_extent_};
        rpbi.clearValueCount = 1;
        rpbi.pClearValues = &clear_val;
        vkCmdBeginRenderPass_(fr.cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);

        if (total > 0) {
            vkCmdBindPipeline_(fr.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
            VkViewport vp{0.0f, 0.0f, static_cast<float>(swap_extent_.width), static_cast<float>(swap_extent_.height), 0.0f, 1.0f};
            VkRect2D sc{{0, 0}, swap_extent_};
            vkCmdSetViewport_(fr.cmd, 0, 1, &vp);
            vkCmdSetScissor_(fr.cmd, 0, 1, &sc);

            float pc[2] = {static_cast<float>(physical_w), static_cast<float>(physical_h)};
            vkCmdPushConstants_(fr.cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), pc);

            VkDeviceSize vb_off = 0;
            vkCmdBindVertexBuffers_(fr.cmd, 0, 1, &fr.inst_buf, &vb_off);

            uint32_t font_id = override_font_tex ? override_font_tex : fallback_font_tex_;
            VkDescriptorSet font_ds = lookup_dset(font_id, fallback_font_tex_);
            VkDescriptorSet def_tex_ds = lookup_dset(fallback_rgba_tex_, fallback_rgba_tex_);
            vkCmdBindDescriptorSets_(fr.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1, &font_ds, 0, nullptr);
            vkCmdBindDescriptorSets_(fr.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 1, 1, &def_tex_ds, 0, nullptr);

            auto flush_span = [&](size_t start, size_t count) {
                if (count == 0) return;
                vkCmdDraw_(fr.cmd, 4, static_cast<uint32_t>(count), 0, static_cast<uint32_t>(start));
            };

            if (tex_bindings.empty()) {
                flush_span(0, total);
            } else {
                size_t cursor = 0;
                for (const auto& tb : tex_bindings) {
                    if (tb.instance_index >= total) continue;
                    if (tb.instance_index > cursor) {
                        flush_span(cursor, tb.instance_index - cursor);
                    }
                    VkDescriptorSet tds = lookup_dset(tb.tex_id, fallback_rgba_tex_);
                    vkCmdBindDescriptorSets_(fr.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 1, 1, &tds, 0, nullptr);
                    flush_span(tb.instance_index, 1);
                    cursor = tb.instance_index + 1;
                }
                if (cursor < total) {
                    flush_span(cursor, total - cursor);
                }
            }
        }

        vkCmdEndRenderPass_(fr.cmd);
        vkEndCommandBuffer_(fr.cmd);

        VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.waitSemaphoreCount = 1;
        si.pWaitSemaphores = &fr.img_avail;
        si.pWaitDstStageMask = &wait_stage;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &fr.cmd;
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &fr.render_done;
        vkQueueSubmit_(queue_, 1, &si, fr.in_flight);

        VkPresentInfoKHR pi{};
        pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &fr.render_done;
        pi.swapchainCount = 1;
        pi.pSwapchains = &swapchain_;
        pi.pImageIndices = &img_idx;
        res = vkQueuePresentKHR_(queue_, &pi);
        if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR) {
            recreate_swapchain(physical_w, physical_h);
        }
        frame_idx_ = (frame_idx_ + 1) % kFrames;
    }

private:
    static constexpr size_t kFrames = 2;

    struct FrameSync {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkSemaphore img_avail = VK_NULL_HANDLE;
        VkSemaphore render_done = VK_NULL_HANDLE;
        VkFence in_flight = VK_NULL_HANDLE;
        VkBuffer inst_buf = VK_NULL_HANDLE;
        VkDeviceMemory inst_mem = VK_NULL_HANDLE;
        void* inst_mapped = nullptr;
        size_t inst_cap = 0;
    };

    struct VkTex {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkDescriptorSet dset = VK_NULL_HANDLE;
        int w = 0;
        int h = 0;
        bool rgba = true;
    };

    VkDescriptorSet lookup_dset(uint32_t id, uint32_t fallback_id) const {
        auto it = textures_.find(id);
        if (it != textures_.end()) return it->second.dset;
        auto fb = textures_.find(fallback_id);
        return fb != textures_.end() ? fb->second.dset : VK_NULL_HANDLE;
    }

    void destroy_vk_tex(const VkTex& t) {
        if (t.view) vkDestroyImageView_(device_, t.view, nullptr);
        if (t.image) vkDestroyImage_(device_, t.image, nullptr);
        if (t.memory) vkFreeMemory_(device_, t.memory, nullptr);
    }

    uint32_t find_memory_type(uint32_t filter, VkMemoryPropertyFlags props) const {
        VkPhysicalDeviceMemoryProperties mp{};
        vkGetPhysicalDeviceMemoryProperties_(phys_dev_, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((filter & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) {
                return i;
            }
        }
        return 0;
    }

    bool create_buffer(VkDeviceSize sz, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                       VkBuffer& out_buf, VkDeviceMemory& out_mem) {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = sz;
        bci.usage = usage;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer_(device_, &bci, nullptr, &out_buf) != VK_SUCCESS) return false;

        VkMemoryRequirements mr{};
        vkGetBufferMemoryRequirements_(device_, out_buf, &mr);
        VkMemoryAllocateInfo mai{};
        mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = find_memory_type(mr.memoryTypeBits, props);
        if (vkAllocateMemory_(device_, &mai, nullptr, &out_mem) != VK_SUCCESS) {
            vkDestroyBuffer_(device_, out_buf, nullptr);
            out_buf = VK_NULL_HANDLE;
            return false;
        }
        vkBindBufferMemory_(device_, out_buf, out_mem, 0);
        return true;
    }

    VkCommandBuffer begin_one_shot() {
        VkCommandBufferAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        ai.commandPool = cmd_pool_;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        vkAllocateCommandBuffers_(device_, &ai, &cmd);
        VkCommandBufferBeginInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer_(cmd, &bi);
        return cmd;
    }

    void end_one_shot(VkCommandBuffer cmd) {
        vkEndCommandBuffer_(cmd);
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        vkQueueSubmit_(queue_, 1, &si, VK_NULL_HANDLE);
        vkQueueWaitIdle_(queue_);
        vkFreeCommandBuffers_(device_, cmd_pool_, 1, &cmd);
    }

    void transition_image(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.oldLayout = old_l;
        b.newLayout = new_l;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkPipelineStageFlags src_s = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        VkPipelineStageFlags dst_s = VK_PIPELINE_STAGE_TRANSFER_BIT;
        if (old_l == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && new_l == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            src_s = VK_PIPELINE_STAGE_TRANSFER_BIT;
            dst_s = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        } else if (old_l == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && new_l == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            src_s = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            dst_s = VK_PIPELINE_STAGE_TRANSFER_BIT;
        } else {
            b.srcAccessMask = 0;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        }
        vkCmdPipelineBarrier_(cmd, src_s, dst_s, 0, 0, nullptr, 0, nullptr, 1, &b);
    }

    bool pick_device_and_create() {
        uint32_t count = 0;
        vkEnumeratePhysicalDevices_(instance_, &count, nullptr);
        if (count == 0) return false;
        std::vector<VkPhysicalDevice> devs(count);
        vkEnumeratePhysicalDevices_(instance_, &count, devs.data());

        for (VkPhysicalDevice d : devs) {
            uint32_t qf_cnt = 0;
            vkGetPhysicalDeviceQueueFamilyProperties_(d, &qf_cnt, nullptr);
            std::vector<VkQueueFamilyProperties> qfs(qf_cnt);
            vkGetPhysicalDeviceQueueFamilyProperties_(d, &qf_cnt, qfs.data());
            for (uint32_t i = 0; i < qf_cnt; ++i) {
                VkBool32 present = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR_(d, i, surface_, &present);
                if ((qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
                    phys_dev_ = d;
                    queue_family_ = i;
                    break;
                }
            }
            if (phys_dev_) break;
        }
        if (!phys_dev_) return false;

        CUI_LOGI("Vulkan: selected GPU queueFamily=%u (devices=%u)", queue_family_, count);
        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = queue_family_;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;

        const char* dev_exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo dci{};
        dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        dci.enabledExtensionCount = 1;
        dci.ppEnabledExtensionNames = dev_exts;
        return vkCreateDevice_(phys_dev_, &dci, nullptr, &device_) == VK_SUCCESS;
    }

    bool create_shared_objects() {
        vkGetDeviceQueue_(device_, queue_family_, 0, &queue_);

        VkCommandPoolCreateInfo cpci{};
        cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cpci.queueFamilyIndex = queue_family_;
        if (vkCreateCommandPool_(device_, &cpci, nullptr, &cmd_pool_) != VK_SUCCESS) return false;

        VkSamplerCreateInfo sci{};
        sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sci.magFilter = VK_FILTER_LINEAR;
        sci.minFilter = VK_FILTER_LINEAR;
        sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (vkCreateSampler_(device_, &sci, nullptr, &sampler_) != VK_SUCCESS) return false;

        VkDescriptorSetLayoutBinding b{};
        b.binding = 0;
        b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b.descriptorCount = 1;
        b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo dslci{};
        dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        dslci.bindingCount = 1;
        dslci.pBindings = &b;
        if (vkCreateDescriptorSetLayout_(device_, &dslci, nullptr, &font_dsl_) != VK_SUCCESS) return false;
        if (vkCreateDescriptorSetLayout_(device_, &dslci, nullptr, &tex_dsl_) != VK_SUCCESS) return false;

        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 512};
        VkDescriptorPoolCreateInfo dpci{};
        dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        dpci.maxSets = 512;
        dpci.poolSizeCount = 1;
        dpci.pPoolSizes = &ps;
        if (vkCreateDescriptorPool_(device_, &dpci, nullptr, &desc_pool_) != VK_SUCCESS) return false;

        VkDescriptorSetLayout dsls[2] = {font_dsl_, tex_dsl_};
        VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float) * 2};
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 2;
        plci.pSetLayouts = dsls;
        plci.pushConstantRangeCount = 1;
        plci.pPushConstantRanges = &pcr;
        if (vkCreatePipelineLayout_(device_, &plci, nullptr, &pipeline_layout_) != VK_SUCCESS) return false;

        for (size_t i = 0; i < kFrames; ++i) {
            VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, cmd_pool_, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
            if (vkAllocateCommandBuffers_(device_, &cbai, &frames_[i].cmd) != VK_SUCCESS) return false;
            VkSemaphoreCreateInfo smi{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
            VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT};
            if (vkCreateSemaphore_(device_, &smi, nullptr, &frames_[i].img_avail) != VK_SUCCESS) return false;
            if (vkCreateSemaphore_(device_, &smi, nullptr, &frames_[i].render_done) != VK_SUCCESS) return false;
            if (vkCreateFence_(device_, &fci, nullptr, &frames_[i].in_flight) != VK_SUCCESS) return false;
        }
        return true;
    }

    bool create_pipeline_for_format(VkFormat fmt) {
        if (render_pass_) return true;

        VkAttachmentDescription att{};
        att.format = fmt;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (vkCreateRenderPass_(device_, &rpci, nullptr, &render_pass_) != VK_SUCCESS) return false;

        VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, sizeof(spv::kSdfVert), spv::kSdfVert};
        VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, sizeof(spv::kSdfFrag), spv::kSdfFrag};
        VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
        if (vkCreateShaderModule_(device_, &vci, nullptr, &vs) != VK_SUCCESS) return false;
        if (vkCreateShaderModule_(device_, &fci, nullptr, &fs) != VK_SUCCESS) {
            vkDestroyShaderModule_(device_, vs, nullptr);
            return false;
        }

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";

        VkVertexInputBindingDescription vbd{0, sizeof(cui::DrawInstance), VK_VERTEX_INPUT_RATE_INSTANCE};
        VkVertexInputAttributeDescription vad[6]{
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(cui::DrawInstance, rect))},
            {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(cui::DrawInstance, clip))},
            {2, 0, VK_FORMAT_R16G16B16A16_UNORM,  static_cast<uint32_t>(offsetof(cui::DrawInstance, uv))},
            {3, 0, VK_FORMAT_R8G8B8A8_UNORM,      static_cast<uint32_t>(offsetof(cui::DrawInstance, color))},
            {4, 0, VK_FORMAT_R8G8B8A8_UNORM,      static_cast<uint32_t>(offsetof(cui::DrawInstance, border_color))},
            {5, 0, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(cui::DrawInstance, radius))},
        };
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 1, &vbd, 6, vad};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, VK_FALSE};
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr};
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_FALSE, VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, VK_FALSE, 0, 0, 0, 1.0f};
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, VK_SAMPLE_COUNT_1_BIT, VK_FALSE, 1.0f, nullptr, VK_FALSE, VK_FALSE};

        VkPipelineColorBlendAttachmentState cba{};
        cba.blendEnable = VK_TRUE;
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba, {0, 0, 0, 0}};

        VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dyn};

        VkGraphicsPipelineCreateInfo gpci{};
        gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia;
        gpci.pViewportState = &vp;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &ds;
        gpci.layout = pipeline_layout_;
        gpci.renderPass = render_pass_;
        gpci.subpass = 0;

        VkResult r = vkCreateGraphicsPipelines_(device_, VK_NULL_HANDLE, 1, &gpci, nullptr, &pipeline_);
        vkDestroyShaderModule_(device_, fs, nullptr);
        vkDestroyShaderModule_(device_, vs, nullptr);
        return r == VK_SUCCESS;
    }

    void destroy_swapchain() {
        for (auto fb : framebuffers_) vkDestroyFramebuffer_(device_, fb, nullptr);
        framebuffers_.clear();
        for (auto iv : swap_views_) vkDestroyImageView_(device_, iv, nullptr);
        swap_views_.clear();
        if (swapchain_) {
            vkDestroySwapchainKHR_(device_, swapchain_, nullptr);
            swapchain_ = VK_NULL_HANDLE;
        }
    }

    bool recreate_swapchain(int w, int h) {
        vkDeviceWaitIdle_(device_);
        destroy_swapchain();

        VkSurfaceCapabilitiesKHR caps{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR_(phys_dev_, surface_, &caps) != VK_SUCCESS) return false;

        uint32_t fmt_cnt = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR_(phys_dev_, surface_, &fmt_cnt, nullptr);
        std::vector<VkSurfaceFormatKHR> fmts(fmt_cnt);
        vkGetPhysicalDeviceSurfaceFormatsKHR_(phys_dev_, surface_, &fmt_cnt, fmts.data());
        VkSurfaceFormatKHR chosen = fmts[0];
        for (const auto& f : fmts) {
            if ((f.format == VK_FORMAT_R8G8B8A8_UNORM || f.format == VK_FORMAT_B8G8R8A8_UNORM) &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                chosen = f;
                break;
            }
        }
        swap_format_ = chosen.format;
        swap_extent_ = (caps.currentExtent.width != UINT32_MAX)
            ? caps.currentExtent
            : VkExtent2D{static_cast<uint32_t>(std::max(1, w)), static_cast<uint32_t>(std::max(1, h))};

        if (!create_pipeline_for_format(swap_format_)) return false;

        uint32_t img_cnt = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && img_cnt > caps.maxImageCount) img_cnt = caps.maxImageCount;

        VkSwapchainCreateInfoKHR sci{};
        sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        sci.surface = surface_;
        sci.minImageCount = img_cnt;
        sci.imageFormat = chosen.format;
        sci.imageColorSpace = chosen.colorSpace;
        sci.imageExtent = swap_extent_;
        sci.imageArrayLayers = 1;
        sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        sci.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
            ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
            : caps.currentTransform;
        sci.compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        sci.clipped = VK_TRUE;
        if (vkCreateSwapchainKHR_(device_, &sci, nullptr, &swapchain_) != VK_SUCCESS) return false;

        uint32_t sc_cnt = 0;
        vkGetSwapchainImagesKHR_(device_, swapchain_, &sc_cnt, nullptr);
        std::vector<VkImage> imgs(sc_cnt);
        vkGetSwapchainImagesKHR_(device_, swapchain_, &sc_cnt, imgs.data());
        swap_views_.resize(sc_cnt);
        framebuffers_.resize(sc_cnt);
        for (uint32_t i = 0; i < sc_cnt; ++i) {
            VkImageViewCreateInfo ivci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, imgs[i], VK_IMAGE_VIEW_TYPE_2D, swap_format_, {}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            if (vkCreateImageView_(device_, &ivci, nullptr, &swap_views_[i]) != VK_SUCCESS) return false;
            VkFramebufferCreateInfo fbci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0, render_pass_, 1, &swap_views_[i], swap_extent_.width, swap_extent_.height, 1};
            if (vkCreateFramebuffer_(device_, &fbci, nullptr, &framebuffers_[i]) != VK_SUCCESS) return false;
        }
        return true;
    }

    bool load_instance_procs() {
        #define VK_IPROC(name) name##_ = reinterpret_cast<PFN_##name>(pfn_get_inst_proc_(instance_, #name)); if (!name##_) return false
        VK_IPROC(vkDestroyInstance);
        VK_IPROC(vkEnumeratePhysicalDevices);
        VK_IPROC(vkGetPhysicalDeviceQueueFamilyProperties);
        VK_IPROC(vkGetPhysicalDeviceMemoryProperties);
        VK_IPROC(vkCreateDevice);
        VK_IPROC(vkGetDeviceProcAddr);
        VK_IPROC(vkCreateAndroidSurfaceKHR);
        VK_IPROC(vkDestroySurfaceKHR);
        VK_IPROC(vkGetPhysicalDeviceSurfaceSupportKHR);
        VK_IPROC(vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
        VK_IPROC(vkGetPhysicalDeviceSurfaceFormatsKHR);
        #undef VK_IPROC
        return true;
    }

    bool load_device_procs() {
        #define VK_DPROC(name) name##_ = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr_(device_, #name)); if (!name##_) return false
        VK_DPROC(vkDestroyDevice);
        VK_DPROC(vkDeviceWaitIdle);
        VK_DPROC(vkGetDeviceQueue);
        VK_DPROC(vkCreateCommandPool);
        VK_DPROC(vkDestroyCommandPool);
        VK_DPROC(vkAllocateCommandBuffers);
        VK_DPROC(vkFreeCommandBuffers);
        VK_DPROC(vkResetCommandBuffer);
        VK_DPROC(vkBeginCommandBuffer);
        VK_DPROC(vkEndCommandBuffer);
        VK_DPROC(vkQueueSubmit);
        VK_DPROC(vkQueueWaitIdle);
        VK_DPROC(vkCreateSemaphore);
        VK_DPROC(vkDestroySemaphore);
        VK_DPROC(vkCreateFence);
        VK_DPROC(vkDestroyFence);
        VK_DPROC(vkWaitForFences);
        VK_DPROC(vkResetFences);
        VK_DPROC(vkCreateBuffer);
        VK_DPROC(vkDestroyBuffer);
        VK_DPROC(vkGetBufferMemoryRequirements);
        VK_DPROC(vkAllocateMemory);
        VK_DPROC(vkFreeMemory);
        VK_DPROC(vkBindBufferMemory);
        VK_DPROC(vkMapMemory);
        VK_DPROC(vkUnmapMemory);
        VK_DPROC(vkCreateImage);
        VK_DPROC(vkDestroyImage);
        VK_DPROC(vkGetImageMemoryRequirements);
        VK_DPROC(vkBindImageMemory);
        VK_DPROC(vkCreateImageView);
        VK_DPROC(vkDestroyImageView);
        VK_DPROC(vkCreateSampler);
        VK_DPROC(vkDestroySampler);
        VK_DPROC(vkCreateDescriptorSetLayout);
        VK_DPROC(vkDestroyDescriptorSetLayout);
        VK_DPROC(vkCreateDescriptorPool);
        VK_DPROC(vkDestroyDescriptorPool);
        VK_DPROC(vkAllocateDescriptorSets);
        VK_DPROC(vkUpdateDescriptorSets);
        VK_DPROC(vkCreatePipelineLayout);
        VK_DPROC(vkDestroyPipelineLayout);
        VK_DPROC(vkCreateRenderPass);
        VK_DPROC(vkDestroyRenderPass);
        VK_DPROC(vkCreateShaderModule);
        VK_DPROC(vkDestroyShaderModule);
        VK_DPROC(vkCreateGraphicsPipelines);
        VK_DPROC(vkDestroyPipeline);
        VK_DPROC(vkCreateFramebuffer);
        VK_DPROC(vkDestroyFramebuffer);
        VK_DPROC(vkCreateSwapchainKHR);
        VK_DPROC(vkDestroySwapchainKHR);
        VK_DPROC(vkGetSwapchainImagesKHR);
        VK_DPROC(vkAcquireNextImageKHR);
        VK_DPROC(vkQueuePresentKHR);
        VK_DPROC(vkCmdBeginRenderPass);
        VK_DPROC(vkCmdEndRenderPass);
        VK_DPROC(vkCmdBindPipeline);
        VK_DPROC(vkCmdSetViewport);
        VK_DPROC(vkCmdSetScissor);
        VK_DPROC(vkCmdPushConstants);
        VK_DPROC(vkCmdBindVertexBuffers);
        VK_DPROC(vkCmdBindDescriptorSets);
        VK_DPROC(vkCmdDraw);
        VK_DPROC(vkCmdCopyBufferToImage);
        VK_DPROC(vkCmdPipelineBarrier);
        #undef VK_DPROC
        return true;
    }

    void* lib_ = nullptr;
    ANativeWindow* window_ = nullptr;
    PFN_vkGetInstanceProcAddr pfn_get_inst_proc_ = nullptr;

    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice phys_dev_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    uint32_t queue_family_ = 0;
    VkQueue queue_ = VK_NULL_HANDLE;
    VkCommandPool cmd_pool_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout font_dsl_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout tex_dsl_ = VK_NULL_HANDLE;
    VkDescriptorPool desc_pool_ = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
    VkRenderPass render_pass_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swap_format_ = VK_FORMAT_R8G8B8A8_UNORM;
    VkExtent2D swap_extent_{0, 0};
    std::vector<VkImageView> swap_views_;
    std::vector<VkFramebuffer> framebuffers_;

    FrameSync frames_[kFrames]{};
    size_t frame_idx_ = 0;

    std::unordered_map<uint32_t, VkTex> textures_;
    uint32_t next_tex_id_ = 1;
    uint32_t fallback_font_tex_ = 0;
    uint32_t fallback_rgba_tex_ = 0;

    PFN_vkDestroyInstance vkDestroyInstance_ = nullptr;
    PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices_ = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties_ = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties_ = nullptr;
    PFN_vkCreateDevice vkCreateDevice_ = nullptr;
    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr_ = nullptr;
    PFN_vkCreateAndroidSurfaceKHR vkCreateAndroidSurfaceKHR_ = nullptr;
    PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR_ = nullptr;

    PFN_vkDestroyDevice vkDestroyDevice_ = nullptr;
    PFN_vkDeviceWaitIdle vkDeviceWaitIdle_ = nullptr;
    PFN_vkGetDeviceQueue vkGetDeviceQueue_ = nullptr;
    PFN_vkCreateCommandPool vkCreateCommandPool_ = nullptr;
    PFN_vkDestroyCommandPool vkDestroyCommandPool_ = nullptr;
    PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers_ = nullptr;
    PFN_vkFreeCommandBuffers vkFreeCommandBuffers_ = nullptr;
    PFN_vkResetCommandBuffer vkResetCommandBuffer_ = nullptr;
    PFN_vkBeginCommandBuffer vkBeginCommandBuffer_ = nullptr;
    PFN_vkEndCommandBuffer vkEndCommandBuffer_ = nullptr;
    PFN_vkQueueSubmit vkQueueSubmit_ = nullptr;
    PFN_vkQueueWaitIdle vkQueueWaitIdle_ = nullptr;
    PFN_vkCreateSemaphore vkCreateSemaphore_ = nullptr;
    PFN_vkDestroySemaphore vkDestroySemaphore_ = nullptr;
    PFN_vkCreateFence vkCreateFence_ = nullptr;
    PFN_vkDestroyFence vkDestroyFence_ = nullptr;
    PFN_vkWaitForFences vkWaitForFences_ = nullptr;
    PFN_vkResetFences vkResetFences_ = nullptr;
    PFN_vkCreateBuffer vkCreateBuffer_ = nullptr;
    PFN_vkDestroyBuffer vkDestroyBuffer_ = nullptr;
    PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements_ = nullptr;
    PFN_vkAllocateMemory vkAllocateMemory_ = nullptr;
    PFN_vkFreeMemory vkFreeMemory_ = nullptr;
    PFN_vkBindBufferMemory vkBindBufferMemory_ = nullptr;
    PFN_vkMapMemory vkMapMemory_ = nullptr;
    PFN_vkUnmapMemory vkUnmapMemory_ = nullptr;
    PFN_vkCreateImage vkCreateImage_ = nullptr;
    PFN_vkDestroyImage vkDestroyImage_ = nullptr;
    PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements_ = nullptr;
    PFN_vkBindImageMemory vkBindImageMemory_ = nullptr;
    PFN_vkCreateImageView vkCreateImageView_ = nullptr;
    PFN_vkDestroyImageView vkDestroyImageView_ = nullptr;
    PFN_vkCreateSampler vkCreateSampler_ = nullptr;
    PFN_vkDestroySampler vkDestroySampler_ = nullptr;
    PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout_ = nullptr;
    PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout_ = nullptr;
    PFN_vkCreateDescriptorPool vkCreateDescriptorPool_ = nullptr;
    PFN_vkDestroyDescriptorPool vkDestroyDescriptorPool_ = nullptr;
    PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets_ = nullptr;
    PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets_ = nullptr;
    PFN_vkCreatePipelineLayout vkCreatePipelineLayout_ = nullptr;
    PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout_ = nullptr;
    PFN_vkCreateRenderPass vkCreateRenderPass_ = nullptr;
    PFN_vkDestroyRenderPass vkDestroyRenderPass_ = nullptr;
    PFN_vkCreateShaderModule vkCreateShaderModule_ = nullptr;
    PFN_vkDestroyShaderModule vkDestroyShaderModule_ = nullptr;
    PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines_ = nullptr;
    PFN_vkDestroyPipeline vkDestroyPipeline_ = nullptr;
    PFN_vkCreateFramebuffer vkCreateFramebuffer_ = nullptr;
    PFN_vkDestroyFramebuffer vkDestroyFramebuffer_ = nullptr;
    PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR_ = nullptr;
    PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR_ = nullptr;
    PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR_ = nullptr;
    PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR_ = nullptr;
    PFN_vkQueuePresentKHR vkQueuePresentKHR_ = nullptr;
    PFN_vkCmdBeginRenderPass vkCmdBeginRenderPass_ = nullptr;
    PFN_vkCmdEndRenderPass vkCmdEndRenderPass_ = nullptr;
    PFN_vkCmdBindPipeline vkCmdBindPipeline_ = nullptr;
    PFN_vkCmdSetViewport vkCmdSetViewport_ = nullptr;
    PFN_vkCmdSetScissor vkCmdSetScissor_ = nullptr;
    PFN_vkCmdPushConstants vkCmdPushConstants_ = nullptr;
    PFN_vkCmdBindVertexBuffers vkCmdBindVertexBuffers_ = nullptr;
    PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets_ = nullptr;
    PFN_vkCmdDraw vkCmdDraw_ = nullptr;
    PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage_ = nullptr;
    PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier_ = nullptr;
};

} // namespace cui::compose

#endif // CUI_BACKEND_VULKAN && __ANDROID__
