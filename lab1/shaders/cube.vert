#version 450 core

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_color;

layout(location = 0) out vec3 out_color;

// row_major: матрица в C++ хранится по строкам
layout(std140, row_major, set = 0, binding = 0) uniform GlobalUniforms {
	mat4 matrix;             // projection * model
	vec4 color;              // цвет фигуры, выбранный в интерфейсе
	float vertex_color_mix;  // 0 - только выбранный цвет, 1 - цвет вершин * выбранный цвет
} global_uniforms;

void main() {
	gl_Position = global_uniforms.matrix * vec4(in_position, 1);
	out_color = in_color;
}
