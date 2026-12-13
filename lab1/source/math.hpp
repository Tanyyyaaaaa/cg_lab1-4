#pragma once

#include <cmath>

namespace math {

constexpr float pi = 3.14159265358979f;

inline float radians(float degrees) {
	return degrees * pi / 180.0f;
}

struct Matrix4 {
	float elements[4][4];

	static Matrix4 identity() {
		return {{
			{ 1, 0, 0, 0 },
			{ 0, 1, 0, 0 },
			{ 0, 0, 1, 0 },
			{ 0, 0, 0, 1 },
		}};
	}

	static Matrix4 translation(float x, float y, float z) {
		return {{
			{ 1, 0, 0, x },
			{ 0, 1, 0, y },
			{ 0, 0, 1, z },
			{ 0, 0, 0, 1 },
		}};
	}

	static Matrix4 scale(float x, float y, float z) {
		return {{
			{ x, 0, 0, 0 },
			{ 0, y, 0, 0 },
			{ 0, 0, z, 0 },
			{ 0, 0, 0, 1 },
		}};
	}

	// Углы поворота в радианах
	static Matrix4 rotationX(float angle) {
		const float c = std::cos(angle), s = std::sin(angle);
		return {{
			{ 1, 0,  0, 0 },
			{ 0, c, -s, 0 },
			{ 0, s,  c, 0 },
			{ 0, 0,  0, 1 },
		}};
	}

	static Matrix4 rotationY(float angle) {
		const float c = std::cos(angle), s = std::sin(angle);
		return {{
			{  c, 0, s, 0 },
			{  0, 1, 0, 0 },
			{ -s, 0, c, 0 },
			{  0, 0, 0, 1 },
		}};
	}

	static Matrix4 rotationZ(float angle) {
		const float c = std::cos(angle), s = std::sin(angle);
		return {{
			{ c, -s, 0, 0 },
			{ s,  c, 0, 0 },
			{ 0,  0, 1, 0 },
			{ 0,  0, 0, 1 },
		}};
	}

	// Перспективная проекция (лекция 1): камера смотрит вдоль +Z, ось Y вниз,
	// глубина отображается в [0, 1] (near -> 0, far -> 1).
	// fov — вертикальный угол обзора в радианах, aspect = ширина / высота.
	static Matrix4 perspective(float fov, float aspect, float near, float far) {
		const float t = std::tan(fov / 2.0f);
		return {{
			{ 1.0f / (aspect * t), 0,        0,                   0                           },
			{ 0,                   1.0f / t, 0,                   0                           },
			{ 0,                   0,        far / (far - near), -far * near / (far - near)   },
			{ 0,                   0,        1,                   0                           },
		}};
	}

	// Ортографическая проекция: композиция перемещения и растяжения
	// объёма [l, r] x [t, b] x [n, f] в канонический объём [-1, 1] x [-1, 1] x [0, 1].
	static Matrix4 orthographic(float left, float right, float top, float bottom,
	                            float near, float far) {
		return {{
			{ 2.0f / (right - left), 0, 0, -(right + left) / (right - left) },
			{ 0, 2.0f / (bottom - top), 0, -(bottom + top) / (bottom - top) },
			{ 0, 0, 1.0f / (far - near),   -near / (far - near)             },
			{ 0, 0, 0, 1 },
		}};
	}

	Matrix4 operator*(const Matrix4& other) const {
		Matrix4 result{};
		for (int i = 0; i < 4; ++i) {
			for (int j = 0; j < 4; ++j) {
				for (int k = 0; k < 4; ++k) {
					result.elements[i][j] += elements[i][k] * other.elements[k][j];
				}
			}
		}
		return result;
	}
};

} // namespace math
