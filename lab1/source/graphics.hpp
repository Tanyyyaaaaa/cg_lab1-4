#pragma once

#include <cstdint>

#include <vulkan/vulkan_core.h>

#include <vk_mem_alloc.h>

namespace graphics {

// Буфер, память которого постоянно отображена в RAM:
struct Buffer {
	VkBuffer buffer = VK_NULL_HANDLE;
	VmaAllocation allocation = VK_NULL_HANDLE;
	void* memory = nullptr;
};

bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, Buffer& out);
void destroyBuffer(Buffer& buffer);

// Загружает SPIR-V файл и создаёт VkShaderModule
VkShaderModule loadShaderModule(const char* path);

struct PipelineInfo {
	const char* vertex_shader_path;
	const char* fragment_shader_path;

	const VkVertexInputBindingDescription* vertex_bindings;
	uint32_t vertex_binding_count;
	const VkVertexInputAttributeDescription* vertex_attributes;
	uint32_t vertex_attribute_count;

	VkPipelineLayout layout;
};

// Графический конвейер под стартовый render pass: треугольники,
// back-face culling, тест глубины, динамические viewport и scissor.
VkPipeline createGraphicsPipeline(const PipelineInfo& info);

} // namespace graphics
