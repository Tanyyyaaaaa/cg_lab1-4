#include "application.hpp"

#include <cstddef>
#include <cstring>
#include <iostream>

#include <imgui.h>

#include "graphics.hpp"
#include "math.hpp"

namespace application {

namespace {

struct Vertex {
	float position[3];
	float color[3];
};

// Зеркалит uniform-блок GlobalUniforms в шейдерах
struct GlobalUniforms {
	float matrix[4][4];
	float color[4];
	float vertex_color_mix;
	float padding[3]; // выравниваем размер структуры до 16 байт
};

// 8 вершин куба: индекс i кодирует знаки координат битами (x - бит 0, y - бит 1, z - бит 2)
constexpr uint32_t cube_vertex_count = 8;

// 6 граней по 2 треугольника. Обход по часовой стрелке, если смотреть на грань снаружи
const uint32_t cube_indices[] = {
	0, 2, 6,  0, 6, 4, // -X
	5, 7, 3,  5, 3, 1, // +X
	4, 5, 1,  4, 1, 0, // -Y
	2, 3, 7,  2, 7, 6, // +Y
	0, 1, 3,  0, 3, 2, // -Z
	6, 7, 5,  6, 5, 4, // +Z
};

constexpr uint32_t cube_index_count = sizeof(cube_indices) / sizeof(cube_indices[0]);

// объекты
graphics::Buffer vertex_buffer;
graphics::Buffer index_buffer;
graphics::Buffer uniform_buffer;

VkDescriptorSetLayout vk_descriptor_set_layout;
VkDescriptorPool vk_descriptor_pool;
VkDescriptorSet vk_descriptor_set;
VkPipelineLayout vk_pipeline_layout;
VkPipeline vk_pipeline;

// Данные, которые пересчитываются каждый кадр в update и копируются в GPU в render
GlobalUniforms global_uniforms;

// Параметры сцены, которые меняются через интерфейс
enum Projection : int {
	projection_orthographic = 0,
	projection_perspective = 1,
};

int projection = projection_perspective;
float fov = 60.0f;          // градусы
float ortho_size = 3.0f;    // половина высоты видимой области
float near_plane = 0.1f;
float far_plane = 100.0f;

float position[3] = { 0.0f, 0.0f, 6.0f }; // камера в начале координат, смотрит вдоль +Z
float rotation[3] = { 25.0f, 35.0f, 0.0f }; // градусы
float scale[3] = { 1.0f, 1.0f, 1.0f };

bool animation_playing = true;
float animation_speed = 1.0f;
float trajectory_radius = 1.5f;
int trajectory_frequency_y = 2; // 1 - эллипс, 2 - "восьмёрка", 3+ - фигуры Лиссажу
float trajectory_depth = 1.0f;  // амплитуда колебаний по Z
float spin_speed = 60.0f;       // градусы в секунду
double animation_time = 0.0;
double previous_time = -1.0;

float color[3] = { 1.0f, 1.0f, 1.0f };
float vertex_color_mix = 1.0f;

// цвет вершины процедурно зависит от её позиции
Vertex makeCubeVertex(uint32_t index) {
	Vertex vertex;
	for (int axis = 0; axis < 3; ++axis) {
		const float p = (index & (1u << axis)) ? 1.0f : -1.0f;
		vertex.position[axis] = p;
		vertex.color[axis] = p * 0.5f + 0.5f;
	}
	return vertex;
}

bool createGeometry() {
	Vertex vertices[cube_vertex_count];
	for (uint32_t i = 0; i < cube_vertex_count; ++i) {
		vertices[i] = makeCubeVertex(i);
	}

	if (!graphics::createBuffer(sizeof(vertices), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vertex_buffer)) {
		return false;
	}
	std::memcpy(vertex_buffer.memory, vertices, sizeof(vertices));

	if (!graphics::createBuffer(sizeof(cube_indices), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, index_buffer)) {
		return false;
	}
	std::memcpy(index_buffer.memory, cube_indices, sizeof(cube_indices));

	return true;
}

bool createDescriptors() {
	auto& context = graphics::internal::context;

	if (!graphics::createBuffer(sizeof(GlobalUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, uniform_buffer)) {
		return false;
	}

	const VkDescriptorSetLayoutBinding descriptor_set_bindings[] = {
		{
			.binding = 0,
			.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
		},
	};

	const VkDescriptorSetLayoutCreateInfo descriptor_set_layout = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = sizeof(descriptor_set_bindings) / sizeof(descriptor_set_bindings[0]),
		.pBindings = descriptor_set_bindings,
	};

	if (vkCreateDescriptorSetLayout(context.device, &descriptor_set_layout, nullptr,
	                                &vk_descriptor_set_layout) != VK_SUCCESS) {
		std::cerr << "Failed to create descriptor set layout\n";
		return false;
	}

	const VkDescriptorPoolSize descriptor_pool_sizes[] = {
		{
			.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.descriptorCount = 1,
		},
	};

	const VkDescriptorPoolCreateInfo descriptor_pool = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = 1,
		.poolSizeCount = sizeof(descriptor_pool_sizes) / sizeof(descriptor_pool_sizes[0]),
		.pPoolSizes = descriptor_pool_sizes,
	};

	if (vkCreateDescriptorPool(context.device, &descriptor_pool, nullptr,
	                           &vk_descriptor_pool) != VK_SUCCESS) {
		std::cerr << "Failed to create descriptor pool\n";
		return false;
	}

	const VkDescriptorSetAllocateInfo descriptor_set = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = vk_descriptor_pool,
		.descriptorSetCount = 1,
		.pSetLayouts = &vk_descriptor_set_layout,
	};

	if (vkAllocateDescriptorSets(context.device, &descriptor_set, &vk_descriptor_set) != VK_SUCCESS) {
		std::cerr << "Failed to allocate descriptor set\n";
		return false;
	}

	const VkDescriptorBufferInfo global_uniform_buffer_descriptor = {
		.buffer = uniform_buffer.buffer,
		.offset = 0,
		.range = sizeof(GlobalUniforms),
	};

	const VkWriteDescriptorSet descriptor_writes[] = {
		{
			.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
			.dstSet = vk_descriptor_set,
			.dstBinding = 0,
			.descriptorCount = 1,
			.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.pBufferInfo = &global_uniform_buffer_descriptor,
		},
	};

	vkUpdateDescriptorSets(context.device, sizeof(descriptor_writes) / sizeof(descriptor_writes[0]),
	                       descriptor_writes, 0, nullptr);

	return true;
}

bool createPipeline() {
	auto& context = graphics::internal::context;

	const VkPipelineLayoutCreateInfo pipeline_layout = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.setLayoutCount = 1,
		.pSetLayouts = &vk_descriptor_set_layout,
	};

	if (vkCreatePipelineLayout(context.device, &pipeline_layout, nullptr,
	                           &vk_pipeline_layout) != VK_SUCCESS) {
		std::cerr << "Failed to create pipeline layout\n";
		return false;
	}

	const VkVertexInputBindingDescription vertex_bindings[] = {
		{
			.binding = 0,
			.stride = sizeof(Vertex),
			.inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
		},
	};

	const VkVertexInputAttributeDescription vertex_attributes[] = {
		{
			.location = 0,
			.binding = 0,
			.format = VK_FORMAT_R32G32B32_SFLOAT,
			.offset = offsetof(Vertex, position),
		},
		{
			.location = 1,
			.binding = 0,
			.format = VK_FORMAT_R32G32B32_SFLOAT,
			.offset = offsetof(Vertex, color),
		},
	};

	const graphics::PipelineInfo pipeline_info = {
		.vertex_shader_path = "shaders/cube.vert.spv",
		.fragment_shader_path = "shaders/cube.frag.spv",
		.vertex_bindings = vertex_bindings,
		.vertex_binding_count = sizeof(vertex_bindings) / sizeof(vertex_bindings[0]),
		.vertex_attributes = vertex_attributes,
		.vertex_attribute_count = sizeof(vertex_attributes) / sizeof(vertex_attributes[0]),
		.layout = vk_pipeline_layout,
	};

	vk_pipeline = graphics::createGraphicsPipeline(pipeline_info);

	return vk_pipeline != VK_NULL_HANDLE;
}

void drawInterface() {
	ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
	ImGui::Begin("Lab 1: Cube", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	// переключение проекции
	if (ImGui::CollapsingHeader("Projection", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::RadioButton("Orthographic", &projection, projection_orthographic);
		ImGui::SameLine();
		ImGui::RadioButton("Perspective", &projection, projection_perspective);

		if (projection == projection_perspective) {
			ImGui::SliderFloat("FOV (deg)", &fov, 20.0f, 120.0f);
		} else {
			ImGui::SliderFloat("Ortho size", &ortho_size, 0.5f, 10.0f);
		}

		ImGui::DragFloatRange2("Near / Far", &near_plane, &far_plane, 0.1f, 0.01f, 500.0f);
		if (far_plane < near_plane + 0.01f) {
			far_plane = near_plane + 0.01f; // иначе в матрице будет деление на ноль
		}
	}

	// позиция, поворот, растяжение
	if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::DragFloat3("Position", position, 0.05f);
		ImGui::SetItemTooltip("Camera is at origin looking along +Z, Y axis points down");
		ImGui::SliderFloat3("Rotation (deg)", rotation, -180.0f, 180.0f);
		ImGui::DragFloat3("Scale", scale, 0.01f, 0.1f, 5.0f);

		if (ImGui::Button("Reset transform")) {
			position[0] = 0.0f; position[1] = 0.0f; position[2] = 6.0f;
			rotation[0] = 25.0f; rotation[1] = 35.0f; rotation[2] = 0.0f;
			scale[0] = scale[1] = scale[2] = 1.0f;
		}
	}

	// анимация по траектории
	if (ImGui::CollapsingHeader("Animation", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Button(animation_playing ? "Pause" : "Play")) {
			animation_playing = !animation_playing;
		}
		ImGui::SameLine();
		if (ImGui::Button("Restart")) {
			animation_time = 0.0;
		}

		ImGui::SliderFloat("Speed", &animation_speed, 0.0f, 5.0f);
		ImGui::SliderFloat("Radius", &trajectory_radius, 0.0f, 4.0f);
		ImGui::SliderInt("Frequency Y", &trajectory_frequency_y, 1, 5);
		ImGui::SetItemTooltip("1 - ellipse, 2 - figure eight, 3+ - Lissajous curves");
		ImGui::SliderFloat("Depth (Z)", &trajectory_depth, 0.0f, 3.0f);
		ImGui::SliderFloat("Spin (deg/s)", &spin_speed, -360.0f, 360.0f);
	}

	// цвет фигуры и цвета вершин
	if (ImGui::CollapsingHeader("Color", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::ColorEdit3("Color", color);
		ImGui::SliderFloat("Vertex colors", &vertex_color_mix, 0.0f, 1.0f);
		ImGui::SetItemTooltip("0 - only picked color, 1 - vertex color multiplied by picked color");
	}

	ImGui::Text("%.1f FPS", double(ImGui::GetIO().Framerate));

	ImGui::End();
}

}

bool initialize() {
	if (!createGeometry()) {
		return false;
	}

	if (!createDescriptors()) {
		return false;
	}

	if (!createPipeline()) {
		return false;
	}

	return true;
}

void shutdown() {
	auto& context = graphics::internal::context;
	vkQueueWaitIdle(context.graphics_queue);

	vkDestroyPipeline(context.device, vk_pipeline, nullptr);
	vkDestroyPipelineLayout(context.device, vk_pipeline_layout, nullptr);
	vkDestroyDescriptorPool(context.device, vk_descriptor_pool, nullptr); // наборы освобождаются вместе с пулом
	vkDestroyDescriptorSetLayout(context.device, vk_descriptor_set_layout, nullptr);

	graphics::destroyBuffer(uniform_buffer);
	graphics::destroyBuffer(index_buffer);
	graphics::destroyBuffer(vertex_buffer);
}

void update(double time) {
	auto& context = graphics::internal::context;

	drawInterface();

	// Время анимации идёт только когда она не на паузе, со своей скоростью
	const double delta_time = previous_time < 0.0 ? 0.0 : time - previous_time;
	previous_time = time;

	if (animation_playing) {
		animation_time += delta_time * animation_speed;
	}

	const float t = float(animation_time);

	// Траектория: кривая Лиссажу в плоскости XY + колебания по Z
	const float offset_x = trajectory_radius * std::cos(t);
	const float offset_y = trajectory_radius * std::sin(float(trajectory_frequency_y) * t);
	const float offset_z = trajectory_depth * std::sin(t);

	// Вращение вокруг себя во время движения
	const float spin = math::radians(spin_speed) * t;

	// Матрица модели: сначала растяжение, затем поворот, затем перемещение
	const math::Matrix4 model =
		math::Matrix4::translation(position[0] + offset_x,
		                           position[1] + offset_y,
		                           position[2] + offset_z) *
		math::Matrix4::rotationZ(math::radians(rotation[2])) *
		math::Matrix4::rotationY(math::radians(rotation[1]) + spin) *
		math::Matrix4::rotationX(math::radians(rotation[0]) + spin * 0.5f) *
		math::Matrix4::scale(scale[0], scale[1], scale[2]);

	const float aspect = float(context.swapchain_extent.width) /
	                     float(context.swapchain_extent.height);

	math::Matrix4 projection_matrix;
	if (projection == projection_perspective) {
		projection_matrix = math::Matrix4::perspective(math::radians(fov), aspect,
		                                               near_plane, far_plane);
	} else {
		projection_matrix = math::Matrix4::orthographic(-ortho_size * aspect, ortho_size * aspect,
		                                                -ortho_size, ortho_size,
		                                                near_plane, far_plane);
	}

	const math::Matrix4 matrix = projection_matrix * model;

	std::memcpy(global_uniforms.matrix, matrix.elements, sizeof(matrix.elements));
	global_uniforms.color[0] = color[0];
	global_uniforms.color[1] = color[1];
	global_uniforms.color[2] = color[2];
	global_uniforms.color[3] = 1.0f;
	global_uniforms.vertex_color_mix = vertex_color_mix;
}

void render(const graphics::internal::FrameData& fd) {
	auto& context = graphics::internal::context;

	// Копируем uniform-данные здесь, а не в update: к этому моменту prepare()
	// уже дождался окончания предыдущего кадра, и GPU не читает этот буфер
	std::memcpy(uniform_buffer.memory, &global_uniforms, sizeof(global_uniforms));

	vkResetCommandBuffer(fd.command_buffer, 0);

	const VkCommandBufferBeginInfo command_buffer_begin = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
	};

	vkBeginCommandBuffer(fd.command_buffer, &command_buffer_begin);

	const VkClearValue clear_values[] = {
		{ .color = { .float32 = { 0.1f, 0.1f, 0.12f, 1.0f } } },
		{ .depthStencil = { 1.0f, 0 } },
	};

	const VkRenderPassBeginInfo render_pass_begin = {
		.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
		.renderPass = context.render_pass,
		.framebuffer = fd.framebuffer,
		.renderArea = { .extent = context.swapchain_extent },
		.clearValueCount = sizeof(clear_values) / sizeof(clear_values[0]),
		.pClearValues = clear_values,
	};

	vkCmdBeginRenderPass(fd.command_buffer, &render_pass_begin, VK_SUBPASS_CONTENTS_INLINE);

	const VkViewport viewport = {
		.x = 0, .y = 0,
		.width = float(context.swapchain_extent.width),
		.height = float(context.swapchain_extent.height),
		.minDepth = 0, .maxDepth = 1,
	};

	const VkRect2D scissor = { .extent = context.swapchain_extent };

	vkCmdSetViewport(fd.command_buffer, 0, 1, &viewport);
	vkCmdSetScissor(fd.command_buffer, 0, 1, &scissor);

	vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_pipeline);

	vkCmdBindDescriptorSets(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
	                        vk_pipeline_layout, 0, 1, &vk_descriptor_set, 0, nullptr);

	const VkDeviceSize vertex_buffer_offset = 0;
	vkCmdBindVertexBuffers(fd.command_buffer, 0, 1, &vertex_buffer.buffer, &vertex_buffer_offset);
	vkCmdBindIndexBuffer(fd.command_buffer, index_buffer.buffer, 0, VK_INDEX_TYPE_UINT32);

	vkCmdDrawIndexed(fd.command_buffer, cube_index_count, 1, 0, 0, 0);

	vkCmdEndRenderPass(fd.command_buffer);

	vkEndCommandBuffer(fd.command_buffer);
}

} // namespace application
