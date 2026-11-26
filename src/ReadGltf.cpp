#define CGLTF_IMPLEMENTATION
#include "../lib/cgltf.h"

#include "ReadGltf.h"
#include <Eigen/Dense>
#include <iostream>

namespace {

const cgltf_accessor *findAttribute(const cgltf_primitive &primitive, cgltf_attribute_type type) {
    for (cgltf_size i = 0; i < primitive.attributes_count; ++i) {
        if (primitive.attributes[i].type == type && primitive.attributes[i].index == 0) {
            return primitive.attributes[i].data;
        }
    }
    return nullptr;
}

bool cancelled(std::atomic<bool> *cancel_requested) {
    return cancel_requested != nullptr && cancel_requested->load();
}

void copyImage(const cgltf_texture_view &view, std::vector<unsigned char> &destination) {
    destination.clear();
    if (view.texture == nullptr || view.texture->image == nullptr) return;
    const cgltf_image *image = view.texture->image;
    if (image->buffer_view == nullptr || image->buffer_view->buffer == nullptr ||
        image->buffer_view->buffer->data == nullptr) return;
    const unsigned char *begin = static_cast<const unsigned char *>(image->buffer_view->buffer->data) +
                                 image->buffer_view->offset;
    destination.assign(begin, begin + image->buffer_view->size);
}

void copyMaterial(const cgltf_material *source, GltfMaterialData &destination) {
    if (source == nullptr || destination.present) return;
    destination.present = true;
    if (source->has_pbr_metallic_roughness) {
        const cgltf_pbr_metallic_roughness &pbr = source->pbr_metallic_roughness;
        destination.base_color_factor = Eigen::Vector4f(
            pbr.base_color_factor[0], pbr.base_color_factor[1],
            pbr.base_color_factor[2], pbr.base_color_factor[3]);
        destination.metallic_factor = pbr.metallic_factor;
        destination.roughness_factor = pbr.roughness_factor;
        copyImage(pbr.base_color_texture, destination.base_color_image);
        copyImage(pbr.metallic_roughness_texture, destination.metallic_roughness_image);
    }
    destination.normal_scale = source->normal_texture.scale == 0.0f ? 1.0f : source->normal_texture.scale;
    destination.occlusion_strength = source->occlusion_texture.scale == 0.0f ? 1.0f : source->occlusion_texture.scale;
    copyImage(source->normal_texture, destination.normal_image);
    copyImage(source->occlusion_texture, destination.occlusion_image);
}

void addTriangle(cgltf_size a, cgltf_size b, cgltf_size c, int vertex_offset,
                 cgltf_size vertex_count, std::vector<Face> &faces) {
    if (a >= vertex_count || b >= vertex_count || c >= vertex_count || a == b || b == c || a == c) {
        return;
    }
    Eigen::VectorXi indices(3);
    indices << vertex_offset + (int)a, vertex_offset + (int)b, vertex_offset + (int)c;
    faces.emplace_back(3, indices);
}

bool appendPrimitive(const cgltf_primitive &primitive, const Eigen::Matrix4f &world,
                     std::vector<Eigen::Vector3f> &vertices,
                     std::vector<Eigen::Vector3f> &normals,
                     std::vector<Eigen::Vector2f> &texcoords,
                     std::vector<Face> &faces, bool &all_have_normals,
                     bool &all_have_texcoords, GltfMaterialData *material,
                     std::atomic<bool> *cancel_requested) {
    if (primitive.has_draco_mesh_compression) {
        std::cerr << "GLB warning: skipping a Draco-compressed primitive (Draco is not enabled).\n";
        return true;
    }

    const cgltf_accessor *positions = findAttribute(primitive, cgltf_attribute_type_position);
    if (positions == nullptr || positions->type != cgltf_type_vec3 || positions->count == 0) {
        return true;
    }
    if (material != nullptr) copyMaterial(primitive.material, *material);
    const cgltf_accessor *normal_accessor = findAttribute(primitive, cgltf_attribute_type_normal);
    const cgltf_accessor *uv_accessor = findAttribute(primitive, cgltf_attribute_type_texcoord);
    const bool has_normals = normal_accessor != nullptr && normal_accessor->count == positions->count;
    const bool has_uvs = uv_accessor != nullptr && uv_accessor->count == positions->count;
    all_have_normals = all_have_normals && has_normals;
    all_have_texcoords = all_have_texcoords && has_uvs;

    const int vertex_offset = (int)vertices.size();
    const Eigen::Matrix3f normal_matrix = world.block<3, 3>(0, 0).inverse().transpose();
    vertices.reserve(vertices.size() + positions->count);
    normals.reserve(normals.size() + positions->count);
    texcoords.reserve(texcoords.size() + positions->count);

    for (cgltf_size i = 0; i < positions->count; ++i) {
        if (cancelled(cancel_requested)) return false;
        cgltf_float value[4] = {0, 0, 0, 1};
        if (!cgltf_accessor_read_float(positions, i, value, 3)) return false;
        const Eigen::Vector4f transformed = world * Eigen::Vector4f(value[0], value[1], value[2], 1.0f);
        vertices.push_back(transformed.head<3>() / transformed.w());

        Eigen::Vector3f normal = Eigen::Vector3f::Zero();
        if (has_normals && cgltf_accessor_read_float(normal_accessor, i, value, 3)) {
            normal = normal_matrix * Eigen::Vector3f(value[0], value[1], value[2]);
            if (normal.squaredNorm() > 1e-12f) normal.normalize();
        }
        normals.push_back(normal);

        Eigen::Vector2f uv = Eigen::Vector2f::Zero();
        if (has_uvs && cgltf_accessor_read_float(uv_accessor, i, value, 2)) {
            uv = Eigen::Vector2f(value[0], value[1]);
        }
        texcoords.push_back(uv);
    }

    std::vector<cgltf_size> indices;
    const cgltf_size index_count = primitive.indices != nullptr ? primitive.indices->count : positions->count;
    indices.reserve(index_count);
    for (cgltf_size i = 0; i < index_count; ++i) {
        indices.push_back(primitive.indices != nullptr ? cgltf_accessor_read_index(primitive.indices, i) : i);
    }

    if (primitive.type == cgltf_primitive_type_triangles) {
        for (cgltf_size i = 0; i + 2 < indices.size(); i += 3) {
            addTriangle(indices[i], indices[i + 1], indices[i + 2], vertex_offset, positions->count, faces);
        }
    } else if (primitive.type == cgltf_primitive_type_triangle_strip) {
        for (cgltf_size i = 0; i + 2 < indices.size(); ++i) {
            if ((i & 1) == 0)
                addTriangle(indices[i], indices[i + 1], indices[i + 2], vertex_offset, positions->count, faces);
            else
                addTriangle(indices[i + 1], indices[i], indices[i + 2], vertex_offset, positions->count, faces);
        }
    } else if (primitive.type == cgltf_primitive_type_triangle_fan) {
        for (cgltf_size i = 1; i + 1 < indices.size(); ++i) {
            addTriangle(indices[0], indices[i], indices[i + 1], vertex_offset, positions->count, faces);
        }
    }
    return true;
}

bool appendNode(const cgltf_node *node, std::vector<Eigen::Vector3f> &vertices,
                std::vector<Eigen::Vector3f> &normals,
                std::vector<Eigen::Vector2f> &texcoords, std::vector<Face> &faces,
                bool &all_have_normals, bool &all_have_texcoords,
                GltfMaterialData *material,
                std::atomic<bool> *cancel_requested) {
    if (cancelled(cancel_requested)) return false;
    if (node->mesh != nullptr) {
        cgltf_float matrix_data[16];
        cgltf_node_transform_world(node, matrix_data);
        const Eigen::Map<const Eigen::Matrix<float, 4, 4, Eigen::ColMajor>> world(matrix_data);
        for (cgltf_size i = 0; i < node->mesh->primitives_count; ++i) {
            if (!appendPrimitive(node->mesh->primitives[i], world, vertices, normals,
                                 texcoords, faces, all_have_normals,
                                 all_have_texcoords, material, cancel_requested)) return false;
        }
    }
    for (cgltf_size i = 0; i < node->children_count; ++i) {
        if (!appendNode(node->children[i], vertices, normals, texcoords, faces,
                        all_have_normals, all_have_texcoords, material,
                        cancel_requested)) return false;
    }
    return true;
}

} // namespace

bool read_gltf(const std::string &filename, std::vector<Eigen::Vector3f> &vertices,
               std::vector<Eigen::Vector3f> &normals,
               std::vector<Eigen::Vector2f> &texcoords, std::vector<Face> &faces,
               GltfMaterialData *material, std::atomic<float> *progress,
               std::atomic<bool> *cancel_requested) {
    cgltf_options options = {};
    cgltf_data *data = nullptr;
    cgltf_result result = cgltf_parse_file(&options, filename.c_str(), &data);
    if (result != cgltf_result_success) {
        std::cerr << "GLB error: could not parse " << filename << " (cgltf error " << result << ")\n";
        return false;
    }
    result = cgltf_load_buffers(&options, data, filename.c_str());
    if (result != cgltf_result_success) {
        std::cerr << "GLB error: could not load buffers for " << filename << "\n";
        cgltf_free(data);
        return false;
    }
    if (progress != nullptr) progress->store(0.20f);

    bool all_have_normals = true;
    bool all_have_texcoords = true;
    bool ok = true;
    if (data->scene != nullptr) {
        for (cgltf_size i = 0; i < data->scene->nodes_count && ok; ++i) {
            ok = appendNode(data->scene->nodes[i], vertices, normals, texcoords, faces,
                            all_have_normals, all_have_texcoords, material,
                            cancel_requested);
        }
    } else {
        for (cgltf_size i = 0; i < data->nodes_count && ok; ++i) {
            if (data->nodes[i].parent == nullptr) {
                ok = appendNode(&data->nodes[i], vertices, normals, texcoords, faces,
                                all_have_normals, all_have_texcoords, material,
                                cancel_requested);
            }
        }
    }
    cgltf_free(data);
    if (!ok || cancelled(cancel_requested) || vertices.empty() || faces.empty()) return false;

    if (!all_have_normals) normals.clear();
    if (!all_have_texcoords) texcoords.clear();
    for (Face &face : faces) {
        if (all_have_normals) face._normal = face._vertex;
        if (all_have_texcoords) face._tex_coord = face._vertex;
    }
    if (progress != nullptr) progress->store(0.65f);
    return true;
}
