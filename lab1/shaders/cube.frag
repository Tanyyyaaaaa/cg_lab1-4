#version 450

layout(location = 0) in vec3 in_color;

layout(location = 0) out vec4 out_color;

layout(std140, row_major, set = 0, binding = 0) uniform GlobalUniforms {
	mat4 matrix;
	vec4 color;
	float vertex_color_mix;
} global_uniforms;

void main() {
	// Цвет вершины умножается на цвет, выбранный в интерфейсе
	vec3 vertex_color = mix(vec3(1), in_color, global_uniforms.vertex_color_mix);
	out_color = vec4(vertex_color * global_uniforms.color.rgb, 1);
}
