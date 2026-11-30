#include "r36s_runtime.hpp"

#include <cmath>

namespace r36s {

float length(Vec3 value)
{
    return std::sqrt(dot(value, value));
}

Vec3 normalized(Vec3 value)
{
    const float magnitude = length(value);
    return magnitude < 0.0001f
        ? Vec3{}
        : Vec3{value.x / magnitude, value.y / magnitude, value.z / magnitude};
}

Mat4 Mat4::operator*(const Mat4 &right) const
{
    Mat4 result{{}};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            for (int index = 0; index < 4; ++index) {
                result.m[column * 4 + row] +=
                    m[index * 4 + row] * right.m[column * 4 + index];
            }
        }
    }
    return result;
}

Mat4 Mat4::perspective(float vertical_fov_radians,
                           float aspect, float near_plane, float far_plane)
{
    Mat4 result{{}};
    const float focal = 1.0f / std::tan(vertical_fov_radians * 0.5f);
    result.m[0] = focal / aspect;
    result.m[5] = focal;
    result.m[10] = (far_plane + near_plane) / (near_plane - far_plane);
    result.m[11] = -1.0f;
    result.m[14] = (2.0f * far_plane * near_plane) / (near_plane - far_plane);
    return result;
}

Mat4 Mat4::look_at(Vec3 eye, Vec3 center,
                       Vec3 up)
{
    const Vec3 forward = normalized(center - eye);
    const Vec3 side = normalized(cross(forward, up));
    const Vec3 camera_up = cross(side, forward);
    Mat4 result;
    result.m[0] = side.x;
    result.m[4] = side.y;
    result.m[8] = side.z;
    result.m[1] = camera_up.x;
    result.m[5] = camera_up.y;
    result.m[9] = camera_up.z;
    result.m[2] = -forward.x;
    result.m[6] = -forward.y;
    result.m[10] = -forward.z;
    result.m[12] = -dot(side, eye);
    result.m[13] = -dot(camera_up, eye);
    result.m[14] = dot(forward, eye);
    return result;
}

Mat4 Mat4::translation(Vec3 offset)
{
    Mat4 result;
    result.m[12] = offset.x;
    result.m[13] = offset.y;
    result.m[14] = offset.z;
    return result;
}

Mat4 Mat4::scale(float x, float y, float z)
{
    Mat4 result;
    result.m[0] = x;
    result.m[5] = y;
    result.m[10] = z;
    return result;
}

Mat4 Mat4::rotation_x(float radians)
{
    Mat4 result;
    const float cosine = std::cos(radians);
    const float sine = std::sin(radians);
    result.m[5] = cosine;
    result.m[6] = sine;
    result.m[9] = -sine;
    result.m[10] = cosine;
    return result;
}

Mat4 Mat4::rotation_y(float radians)
{
    Mat4 result;
    const float cosine = std::cos(radians);
    const float sine = std::sin(radians);
    result.m[0] = cosine;
    result.m[2] = -sine;
    result.m[8] = sine;
    result.m[10] = cosine;
    return result;
}

Mat4 Mat4::rotation_z(float radians)
{
    Mat4 result;
    const float cosine = std::cos(radians);
    const float sine = std::sin(radians);
    result.m[0] = cosine;
    result.m[1] = sine;
    result.m[4] = -sine;
    result.m[5] = cosine;
    return result;
}

} // namespace r36s
