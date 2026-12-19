#include "mm6r/assets/model.h"

#include <glm/gtc/type_ptr.hpp>
#include <glm/mat4x4.hpp>

#include <algorithm>
#include <cgltf.h>
#include <cmath>
#include <format>
#include <limits>
#include <memory>
#include <stb_image.h>
#include <string>

namespace mm6r::assets {

using core::makeError;
using core::Result;

namespace {

// glTF's y up to the map's z up.
Vec3 zUp(Vec3 p) {
    return {p.x, -p.z, p.y};
}

core::Image decodePicture(const cgltf_image& image) {
    const cgltf_buffer_view* view = image.buffer_view;
    if (view == nullptr || view->buffer == nullptr || view->buffer->data == nullptr) {
        return {};
    }
    const auto* bytes = static_cast<const stbi_uc*>(view->buffer->data) + view->offset;
    int width = 0;
    int height = 0;
    int channels = 0;
    constexpr int kRgba = 4;
    stbi_uc* pixels =
        stbi_load_from_memory(bytes, static_cast<int>(view->size), &width, &height, &channels, kRgba);
    if (pixels == nullptr) {
        return {};
    }
    core::Image picture(static_cast<u32>(width), static_cast<u32>(height));
    for (u32 y = 0; y < picture.height(); ++y) {
        for (u32 x = 0; x < picture.width(); ++x) {
            const std::size_t at = ((std::size_t{y} * picture.width()) + x) * kRgba;
            picture.at(x,
                       y) = {.r = pixels[at], .g = pixels[at + 1], .b = pixels[at + 2], .a = pixels[at + 3]};
        }
    }
    stbi_image_free(pixels);
    return picture;
}

void readPrimitive(const cgltf_primitive& primitive, const glm::mat4& transform, Model& model) {
    if (primitive.type != cgltf_primitive_type_triangles) {
        return;
    }
    const cgltf_accessor* positions = nullptr;
    const cgltf_accessor* normals = nullptr;
    const cgltf_accessor* uvs = nullptr;
    for (cgltf_size i = 0; i < primitive.attributes_count; ++i) {
        const auto& attribute = primitive.attributes[i];
        if (attribute.type == cgltf_attribute_type_position) {
            positions = attribute.data;
        } else if (attribute.type == cgltf_attribute_type_normal) {
            normals = attribute.data;
        } else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 0) {
            uvs = attribute.data;
        }
    }
    if (positions == nullptr || positions->count == 0) {
        return;
    }
    ModelPart part;
    const glm::mat3 turn = glm::transpose(glm::inverse(glm::mat3(transform)));
    for (cgltf_size i = 0; i < positions->count; ++i) {
        Vec3 p(0.0f);
        cgltf_accessor_read_float(positions, i, glm::value_ptr(p), 3);
        part.positions.push_back(zUp(Vec3(transform * Vec4(p, 1.0f))));
        Vec3 n(0.0f, 1.0f, 0.0f);
        if (normals != nullptr) {
            cgltf_accessor_read_float(normals, i, glm::value_ptr(n), 3);
        }
        const Vec3 turned = turn * n;
        const float length = std::sqrt(glm::dot(turned, turned));
        part.normals.push_back(zUp(length > 0.0f ? turned / length : Vec3(0.0f, 1.0f, 0.0f)));
        Vec2 uv(0.0f);
        if (uvs != nullptr) {
            cgltf_accessor_read_float(uvs, i, glm::value_ptr(uv), 2);
        }
        part.uvs.push_back(uv);
    }
    if (primitive.indices != nullptr) {
        for (cgltf_size i = 0; i < primitive.indices->count; ++i) {
            part.indices.push_back(static_cast<u32>(cgltf_accessor_read_index(primitive.indices, i)));
        }
    } else {
        for (cgltf_size i = 0; i < positions->count; ++i) {
            part.indices.push_back(static_cast<u32>(i));
        }
    }
    part.indices.resize(part.indices.size() - (part.indices.size() % 3));
    if (const cgltf_material* material = primitive.material;
        material != nullptr && material->has_pbr_metallic_roughness != 0) {
        const auto& pbr = material->pbr_metallic_roughness;
        part.colour = Vec4(pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2],
                           pbr.base_color_factor[3]);
        if (pbr.base_color_texture.texture != nullptr && pbr.base_color_texture.texture->image != nullptr) {
            part.picture = decodePicture(*pbr.base_color_texture.texture->image);
        }
    }
    for (const Vec3& p : part.positions) {
        model.low = glm::min(model.low, p);
        model.high = glm::max(model.high, p);
    }
    model.parts.push_back(std::move(part));
}

void readNode(const cgltf_node& node, Model& model) {
    glm::mat4 world(1.0f);
    cgltf_node_transform_world(&node, glm::value_ptr(world));
    if (node.mesh != nullptr) {
        for (cgltf_size i = 0; i < node.mesh->primitives_count; ++i) {
            readPrimitive(node.mesh->primitives[i], world, model);
        }
    }
    for (cgltf_size i = 0; i < node.children_count; ++i) {
        readNode(*node.children[i], model);
    }
}

struct DataDeleter {
    void operator()(cgltf_data* data) const { cgltf_free(data); }
};

} // namespace

Result<Model> parseGlb(std::span<const std::byte> bytes, std::string_view source) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    if (cgltf_parse(&options, bytes.data(), bytes.size(), &raw) != cgltf_result_success) {
        return makeError("not a binary glTF", std::string(source));
    }
    const std::unique_ptr<cgltf_data, DataDeleter> data(raw);
    if (cgltf_load_buffers(&options, data.get(), nullptr) != cgltf_result_success ||
        cgltf_validate(data.get()) != cgltf_result_success) {
        return makeError("a glTF whose buffers are not all within it", std::string(source));
    }
    Model model;
    model.low = Vec3(std::numeric_limits<float>::max());
    model.high = Vec3(std::numeric_limits<float>::lowest());
    const cgltf_scene* scene = data->scene != nullptr ? data->scene : data->scenes;
    if (scene != nullptr) {
        for (cgltf_size i = 0; i < scene->nodes_count; ++i) {
            readNode(*scene->nodes[i], model);
        }
    } else {
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            if (data->nodes[i].parent == nullptr) {
                readNode(data->nodes[i], model);
            }
        }
    }
    if (model.parts.empty()) {
        return makeError("a glTF of no triangles", std::string(source));
    }
    return model;
}

PlacedModel placeModel(const Model& model, std::string_view name, Vec3 at, float yaw, float height) {
    PlacedModel placed;
    const float tall = model.high.z - model.low.z;
    const float scale = tall > 0.0f ? height / tall : 1.0f;
    const Vec3 bottom((model.low.x + model.high.x) * 0.5f, (model.low.y + model.high.y) * 0.5f, model.low.z);
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    const auto turned = [c, s](Vec3 p) { return Vec3((c * p.x) - (s * p.y), (s * p.x) + (c * p.y), p.z); };
    for (std::size_t n = 0; n < model.parts.size(); ++n) {
        const auto& part = model.parts[n];
        MeshBatch batch;
        batch.texture = std::format("{}#{}", name, n);
        for (std::size_t i = 0; i < part.positions.size(); ++i) {
            const Vec3 p = at + turned((part.positions[i] - bottom) * scale);
            const Vec3 normal = turned(part.normals[i]);
            WorldVertex vertex{.x = p.x, .y = p.y, .z = p.z, .u = part.uvs[i].x, .v = part.uvs[i].y};
            vertex.nx = normal.x;
            vertex.ny = normal.y;
            vertex.nz = normal.z;
            batch.vertices.push_back(vertex);
        }
        batch.indices = part.indices;
        // Each triangle's edges as its outline, the whole in one range of
        // sector 0, as the world's own faces outdoors.
        for (std::size_t i = 0; i + 2 < part.indices.size(); i += 3) {
            const u32 a = part.indices[i];
            const u32 b = part.indices[i + 1];
            const u32 c3 = part.indices[i + 2];
            batch.lines.insert(batch.lines.end(), {a, b, b, c3, c3, a});
        }
        batch.sectors.push_back({.sector = 0,
                                 .firstIndex = 0,
                                 .indexCount = static_cast<u32>(batch.indices.size()),
                                 .firstLine = 0,
                                 .lineCount = static_cast<u32>(batch.lines.size())});
        placed.batches.push_back(std::move(batch));
        if (!part.picture.empty()) {
            core::Image picture = part.picture;
            if (part.colour != Vec4(1.0f)) {
                for (auto& pixel : picture.pixels()) {
                    const auto tint = [](std::uint8_t v, float f) {
                        return static_cast<std::uint8_t>(
                            std::clamp(std::lround(static_cast<float>(v) * f), 0L, 255L));
                    };
                    pixel = {.r = tint(pixel.r, part.colour.r),
                             .g = tint(pixel.g, part.colour.g),
                             .b = tint(pixel.b, part.colour.b),
                             .a = tint(pixel.a, part.colour.a)};
                }
            }
            placed.pictures.push_back(std::move(picture));
        } else {
            core::Image plain(1, 1);
            const auto channel = [](float f) {
                return static_cast<std::uint8_t>(std::clamp(std::lround(f * 255.0f), 0L, 255L));
            };
            plain.at(0, 0) = {.r = channel(part.colour.r),
                              .g = channel(part.colour.g),
                              .b = channel(part.colour.b),
                              .a = channel(part.colour.a)};
            placed.pictures.push_back(std::move(plain));
        }
    }
    return placed;
}

} // namespace mm6r::assets
