#ifndef READ_GLTF_H
#define READ_GLTF_H

#include <atomic>
#include <string>
#include <vector>
#include <Eigen/Core>
#include "Face.h"

struct GltfMaterialData {
    std::vector<unsigned char> base_color_image;
    std::vector<unsigned char> normal_image;
    std::vector<unsigned char> metallic_roughness_image;
    std::vector<unsigned char> occlusion_image;
    Eigen::Vector4f base_color_factor = Eigen::Vector4f::Ones();
    float metallic_factor = 1.0f;
    float roughness_factor = 1.0f;
    float normal_scale = 1.0f;
    float occlusion_strength = 1.0f;
    bool present = false;
};

// Loads static triangle geometry from .glb or .gltf. Node transforms are
// baked into the returned positions and normals so the existing renderer can
// keep treating an imported asset as one Mesh.
bool read_gltf(
    const std::string &filename,
    std::vector<Eigen::Vector3f> &vertices,
    std::vector<Eigen::Vector3f> &normals,
    std::vector<Eigen::Vector2f> &texcoords,
    std::vector<Face> &faces,
    GltfMaterialData *material = nullptr,
    std::atomic<float> *progress = nullptr,
    std::atomic<bool> *cancel_requested = nullptr);

#endif
