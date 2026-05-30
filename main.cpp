#include <raylib.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "tiny_gltf.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <string>
#include <thread>
#include <atomic>
#include <cstring>

using glm::vec3;
using glm::vec2;
using glm::mat4;

// ============ CONFIGURATION ============
const int SCREEN_WIDTH = 1280;
const int SCREEN_HEIGHT = 720;
const int SAMPLES_PER_PIXEL = 64;
const int MAX_BOUNCES = 8;
const float EPSILON = 0.001f;

// ============ STRUCTURES ============
struct Material {
    vec3 albedo;
    float roughness;
    float metallic;
    float emission;
};

struct Sphere {
    vec3 center;
    float radius;
    Material material;
};

struct Triangle {
    vec3 v0, v1, v2;
    vec3 n0, n1, n2; // vertex normals for smooth shading
    Material material;
};

struct Ray {
    vec3 origin;
    vec3 direction;
};

struct HitRecord {
    vec3 point;
    vec3 normal;
    float t;
    Material material;
    bool hit;
};

struct Camera {
    vec3 pos;
    vec3 target;
    vec3 up;
    float fov;
    float aperture;
    float focus_dist;
};

struct Scene {
    std::vector<Sphere> spheres;
    std::vector<Triangle> triangles;
    vec3 sky_color;
    vec3 sun_direction;
    float sun_intensity;
};

// ============ UTILITY ============
float random_float() {
    return static_cast<float>(rand()) / RAND_MAX;
}

float random_float(float min, float max) {
    return min + (max - min) * random_float();
}

vec3 random_in_unit_sphere() {
    vec3 p;
    do {
        p = 2.0f * vec3(random_float(), random_float(), random_float()) - vec3(1.0f);
    } while (glm::length2(p) >= 1.0f);
    return p;
}

vec3 random_in_unit_disk() {
    vec3 p;
    do {
        p = 2.0f * vec3(random_float(), random_float(), 0.0f) - vec3(1.0f, 1.0f, 0.0f);
    } while (glm::length2(p) >= 1.0f);
    return p;
}

vec3 random_on_unit_sphere() {
    vec3 p = random_in_unit_sphere();
    return glm::normalize(p);
}

// ============ GLB LOADER ============
std::vector<Triangle> load_glb(const std::string& filename, const Material& default_mat, Camera& out_cam) {
    std::vector<Triangle> triangles;
    
    tinygltf::Model model;
    tinygltf::TinyGLTF loader;
    std::string err, warn;
    
    bool ret = loader.LoadBinaryFromFile(&model, &err, &warn, filename);
    
    if (!warn.empty()) {
        printf("GLB Warning: %s\n", warn.c_str());
    }
    if (!ret) {
        printf("Failed to load GLB: %s\nError: %s\n", filename.c_str(), err.c_str());
        return triangles;
    }
    
    printf("Loaded GLB with %zu meshes, %zu materials, %zu nodes\n", 
           model.meshes.size(), model.materials.size(), model.nodes.size());
    
    // Extract camera if available
    if (model.cameras.size() > 0) {
        const auto& cam_data = model.cameras[0];
        if (cam_data.type == "perspective") {
            out_cam.fov = glm::degrees(cam_data.perspective.yfov) * 2.0f;
            printf("Camera found: FOV=%.1f\n", out_cam.fov);
        }
    }
    
    // Extract meshes
    for (const auto& mesh : model.meshes) {
        for (const auto& primitive : mesh.primitives) {
            // Get material
            Material mat = default_mat;
            if (primitive.material >= 0 && primitive.material < model.materials.size()) {
                const auto& gltf_mat = model.materials[primitive.material];
                mat.albedo = vec3(
                    gltf_mat.pbrMetallicRoughness.baseColorFactor[0],
                    gltf_mat.pbrMetallicRoughness.baseColorFactor[1],
                    gltf_mat.pbrMetallicRoughness.baseColorFactor[2]
                );
                mat.metallic = gltf_mat.pbrMetallicRoughness.metallicFactor;
                mat.roughness = gltf_mat.pbrMetallicRoughness.roughnessFactor;
                mat.emission = (gltf_mat.emissiveFactor[0] + gltf_mat.emissiveFactor[1] + gltf_mat.emissiveFactor[2]) / 3.0f;
            }
            
            // Get indices
            std::vector<uint32_t> indices;
            if (primitive.indices >= 0) {
                const auto& accessor = model.accessors[primitive.indices];
                const auto& buffer_view = model.bufferViews[accessor.bufferView];
                const auto& buffer = model.buffers[buffer_view.buffer];
                
                const uint8_t* data = buffer.data.data() + buffer_view.byteOffset + accessor.byteOffset;
                
                if (accessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT) {
                    for (size_t i = 0; i < accessor.count; i++) {
                        indices.push_back(*(uint32_t*)(data + i * sizeof(uint32_t)));
                    }
                } else if (accessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) {
                    for (size_t i = 0; i < accessor.count; i++) {
                        indices.push_back(*(uint16_t*)(data + i * sizeof(uint16_t)));
                    }
                }
            }
            
            // Get positions
            std::vector<vec3> positions;
            if (primitive.attributes.find("POSITION") != primitive.attributes.end()) {
                int pos_accessor_idx = primitive.attributes.at("POSITION");
                const auto& accessor = model.accessors[pos_accessor_idx];
                const auto& buffer_view = model.bufferViews[accessor.bufferView];
                const auto& buffer = model.buffers[buffer_view.buffer];
                
                const float* data = (float*)(buffer.data.data() + buffer_view.byteOffset + accessor.byteOffset);
                for (size_t i = 0; i < accessor.count; i++) {
                    positions.push_back(vec3(data[i*3], data[i*3+1], data[i*3+2]));
                }
            }
            
            // Get normals (if available, otherwise compute)
            std::vector<vec3> normals(positions.size());
            bool has_normals = false;
            
            if (primitive.attributes.find("NORMAL") != primitive.attributes.end()) {
                int norm_accessor_idx = primitive.attributes.at("NORMAL");
                const auto& accessor = model.accessors[norm_accessor_idx];
                const auto& buffer_view = model.bufferViews[accessor.bufferView];
                const auto& buffer = model.buffers[buffer_view.buffer];
                
                const float* data = (float*)(buffer.data.data() + buffer_view.byteOffset + accessor.byteOffset);
                for (size_t i = 0; i < accessor.count; i++) {
                    normals[i] = glm::normalize(vec3(data[i*3], data[i*3+1], data[i*3+2]));
                }
                has_normals = true;
            }
            
            // Build triangles
            if (indices.empty()) {
                // No indices, use raw vertex order
                for (size_t i = 0; i + 2 < positions.size(); i += 3) {
                    Triangle tri;
                    tri.v0 = positions[i];
                    tri.v1 = positions[i+1];
                    tri.v2 = positions[i+2];
                    
                    if (has_normals) {
                        tri.n0 = normals[i];
                        tri.n1 = normals[i+1];
                        tri.n2 = normals[i+2];
                    } else {
                        vec3 edge1 = tri.v1 - tri.v0;
                        vec3 edge2 = tri.v2 - tri.v0;
                        tri.n0 = tri.n1 = tri.n2 = glm::normalize(glm::cross(edge1, edge2));
                    }
                    
                    tri.material = mat;
                    triangles.push_back(tri);
                }
            } else {
                // Use indices
                for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                    Triangle tri;
                    uint32_t i0 = indices[i];
                    uint32_t i1 = indices[i+1];
                    uint32_t i2 = indices[i+2];
                    
                    tri.v0 = positions[i0];
                    tri.v1 = positions[i1];
                    tri.v2 = positions[i2];
                    
                    if (has_normals) {
                        tri.n0 = normals[i0];
                        tri.n1 = normals[i1];
                        tri.n2 = normals[i2];
                    } else {
                        vec3 edge1 = tri.v1 - tri.v0;
                        vec3 edge2 = tri.v2 - tri.v0;
                        tri.n0 = tri.n1 = tri.n2 = glm::normalize(glm::cross(edge1, edge2));
                    }
                    
                    tri.material = mat;
                    triangles.push_back(tri);
                }
            }
        }
    }
    
    printf("Loaded %zu triangles from %s\n", triangles.size(), filename.c_str());
    return triangles;
}

// ============ RAYTRACING ============
bool ray_sphere(const Ray& ray, const Sphere& sphere, float t_min, float t_max, HitRecord& rec) {
    vec3 oc = ray.origin - sphere.center;
    float a = glm::length2(ray.direction);
    float b = 2.0f * glm::dot(oc, ray.direction);
    float c = glm::length2(oc) - sphere.radius * sphere.radius;
    float discriminant = b * b - 4 * a * c;
    
    if (discriminant < 0) return false;
    
    float sqrt_disc = std::sqrt(discriminant);
    float t = (-b - sqrt_disc) / (2 * a);
    if (t < t_min || t > t_max) {
        t = (-b + sqrt_disc) / (2 * a);
        if (t < t_min || t > t_max) return false;
    }
    
    rec.t = t;
    rec.point = ray.origin + t * ray.direction;
    rec.normal = glm::normalize(rec.point - sphere.center);
    rec.material = sphere.material;
    rec.hit = true;
    return true;
}

bool ray_triangle(const Ray& ray, const Triangle& tri, float t_min, float t_max, HitRecord& rec) {
    vec3 edge1 = tri.v1 - tri.v0;
    vec3 edge2 = tri.v2 - tri.v0;
    vec3 h = glm::cross(ray.direction, edge2);
    float a = glm::dot(edge1, h);
    
    if (std::abs(a) < EPSILON) return false;
    
    float f = 1.0f / a;
    vec3 s = ray.origin - tri.v0;
    float u = f * glm::dot(s, h);
    
    if (u < 0.0f || u > 1.0f) return false;
    
    vec3 q = glm::cross(s, edge1);
    float v = f * glm::dot(ray.direction, q);
    
    if (v < 0.0f || u + v > 1.0f) return false;
    
    float t = f * glm::dot(edge2, q);
    if (t < t_min || t > t_max) return false;
    
    rec.t = t;
    rec.point = ray.origin + t * ray.direction;
    float w = 1.0f - u - v;
    rec.normal = glm::normalize(w * tri.n0 + u * tri.n1 + v * tri.n2);
    rec.material = tri.material;
    rec.hit = true;
    return true;
}

bool intersect_scene(const Ray& ray, const Scene& scene, HitRecord& rec) {
    HitRecord temp_rec;
    bool hit = false;
    float closest_t = 1e10f;
    
    // Spheres
    for (const auto& sphere : scene.spheres) {
        if (ray_sphere(ray, sphere, EPSILON, closest_t, temp_rec)) {
            hit = true;
            closest_t = temp_rec.t;
            rec = temp_rec;
        }
    }
    
    // Triangles
    for (const auto& tri : scene.triangles) {
        if (ray_triangle(ray, tri, EPSILON, closest_t, temp_rec)) {
            hit = true;
            closest_t = temp_rec.t;
            rec = temp_rec;
        }
    }
    
    return hit;
}

vec3 sky_color(const Ray& ray, const Scene& scene) {
    float sun_blend = std::max(0.0f, glm::dot(ray.direction, scene.sun_direction));
    sun_blend = std::pow(sun_blend, 64.0f);
    return glm::mix(scene.sky_color, vec3(1.0f), sun_blend * scene.sun_intensity);
}

vec3 pathtracer(const Ray& ray, const Scene& scene, int depth) {
    if (depth <= 0) return vec3(0.0f);
    
    HitRecord rec;
    if (!intersect_scene(ray, scene, rec)) {
        return sky_color(ray, scene);
    }
    
    vec3 result(0.0f);
    
    // Emission
    result += rec.material.albedo * rec.material.emission;
    
    // Scatter
    vec3 scatter_dir = rec.normal + random_on_unit_sphere();
    if (glm::length2(scatter_dir) < EPSILON) scatter_dir = rec.normal;
    
    Ray scattered(rec.point + EPSILON * rec.normal, glm::normalize(scatter_dir));
    result += rec.material.albedo * pathtracer(scattered, scene, depth - 1);
    
    return result;
}

// ============ RENDERING ============
void render_tile(int x, int y, int tile_size, Camera& cam, Scene& scene, Color* pixels, std::atomic<int>& progress) {
    int w = SCREEN_WIDTH;
    int h = SCREEN_HEIGHT;
    
    vec3 w_axis = glm::normalize(cam.target - cam.pos);
    vec3 u_axis = glm::normalize(glm::cross(w_axis, cam.up));
    vec3 v_axis = glm::normalize(glm::cross(u_axis, w_axis));
    
    float theta = glm::radians(cam.fov);
    float half_height = cam.focus_dist * std::tan(theta / 2.0f);
    float half_width = half_height * (float)w / h;
    
    vec3 lower_left = cam.pos + cam.focus_dist * w_axis - half_width * u_axis - half_height * v_axis;
    
    for (int yy = y; yy < std::min(y + tile_size, h); yy++) {
        for (int xx = x; xx < std::min(x + tile_size, w); xx++) {
            vec3 color(0.0f);
            
            for (int s = 0; s < SAMPLES_PER_PIXEL; s++) {
                float u = (xx + random_float()) / w;
                float v = (yy + random_float()) / h;
                
                vec3 rd = cam.aperture * random_in_unit_disk() * 0.5f;
                vec3 offset = rd.x * u_axis + rd.y * v_axis;
                
                Ray ray;
                ray.origin = cam.pos + offset;
                ray.direction = glm::normalize(lower_left + u * 2 * half_width * u_axis + v * 2 * half_height * v_axis - ray.origin);
                
                color += pathtracer(ray, scene, MAX_BOUNCES);
            }
            
            color /= SAMPLES_PER_PIXEL;
            color = glm::sqrt(color); // Gamma correction
            
            int idx = yy * w + xx;
            pixels[idx] = Color{
                (unsigned char)(std::clamp(color.r, 0.0f, 1.0f) * 255),
                (unsigned char)(std::clamp(color.g, 0.0f, 1.0f) * 255),
                (unsigned char)(std::clamp(color.b, 0.0f, 1.0f) * 255),
                255
            };
        }
    }
    
    progress.fetch_add(tile_size * tile_size);
}

// ============ MAIN ============
int main() {
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "3D Render Engine - GLB Pathtracer");
    SetTargetFPS(30);
    
    // Scene setup
    Scene scene;
    scene.sky_color = vec3(0.5f, 0.7f, 1.0f);
    scene.sun_direction = glm::normalize(vec3(1.0f, 2.0f, 1.0f));
    scene.sun_intensity = 1.0f;
    
    // Default materials
    Material white_matte{{0.8f, 0.8f, 0.8f}, 1.0f, 0.0f, 0.0f};
    Material red_matte{{0.9f, 0.2f, 0.2f}, 1.0f, 0.0f, 0.0f};
    Material light{{1.0f, 1.0f, 1.0f}, 0.0f, 0.0f, 2.0f};
    
    // Default scene
    scene.spheres.push_back({vec3(0, 0, -5), 1.0f, red_matte});
    scene.spheres.push_back({vec3(0, -101, -10), 100, white_matte});
    scene.spheres.push_back({vec3(5, 2, -8), 0.5f, light});
    
    // Camera
    Camera cam;
    cam.pos = vec3(0, 1, 2);
    cam.target = vec3(0, 0, -5);
    cam.up = vec3(0, 1, 0);
    cam.fov = 45.0f;
    cam.aperture = 0.05f;
    cam.focus_dist = glm::length(cam.target - cam.pos);
    
    Color* pixels = new Color[SCREEN_WIDTH * SCREEN_HEIGHT];
    Image render_image = GenImageColor(SCREEN_WIDTH, SCREEN_HEIGHT, BLACK);
    Texture2D render_texture = LoadTextureFromImage(render_image);
    
    bool rendering = false;
    std::atomic<int> render_progress(0);
    bool model_loaded = false;
    
    while (!WindowShouldClose()) {
        // Input
        if (IsKeyPressed(KEY_G)) {
            std::string glb_path = "model.glb";
            FILE* test = fopen(glb_path.c_str(), "rb");
            if (test) {
                fclose(test);
                printf("Loading %s...\n", glb_path.c_str());
                auto triangles = load_glb(glb_path, {vec3(0.8f), 0.8f, 0.0f, 0.0f}, cam);
                scene.triangles.clear();
                scene.triangles.insert(scene.triangles.end(), triangles.begin(), triangles.end());
                model_loaded = true;
            } else {
                printf("model.glb not found in current directory\n");
            }
        }
        
        if (IsKeyPressed(KEY_R)) {
            rendering = true;
            render_progress = 0;
        }
        
        // Camera controls
        if (IsKeyDown(KEY_W)) cam.pos += 0.05f * glm::normalize(cam.target - cam.pos);
        if (IsKeyDown(KEY_S)) cam.pos -= 0.05f * glm::normalize(cam.target - cam.pos);
        if (IsKeyDown(KEY_A)) cam.pos -= 0.05f * glm::normalize(glm::cross(cam.target - cam.pos, cam.up));
        if (IsKeyDown(KEY_D)) cam.pos += 0.05f * glm::normalize(glm::cross(cam.target - cam.pos, cam.up));
        
        if (IsKeyDown(KEY_UP)) cam.target.y += 0.05f;
        if (IsKeyDown(KEY_DOWN)) cam.target.y -= 0.05f;
        if (IsKeyDown(KEY_LEFT)) cam.target.x -= 0.05f;
        if (IsKeyDown(KEY_RIGHT)) cam.target.x += 0.05f;
        
        cam.focus_dist = glm::length(cam.target - cam.pos);
        
        // Render
        if (rendering) {
            const int TILE_SIZE = 32;
            std::vector<std::thread> threads;
            render_progress = 0;
            
            for (int y = 0; y < SCREEN_HEIGHT; y += TILE_SIZE) {
                for (int x = 0; x < SCREEN_WIDTH; x += TILE_SIZE) {
                    threads.emplace_back(render_tile, x, y, TILE_SIZE, std::ref(cam), std::ref(scene), pixels, std::ref(render_progress));
                }
            }
            
            for (auto& t : threads) t.join();
            
            UpdateTexture(render_texture, pixels);
            rendering = false;
        }
        
        // Draw UI
        BeginDrawing();
        ClearBackground(DARKGRAY);
        DrawTexture(render_texture, 0, 0, WHITE);
        
        DrawText("Controls: R=Render | G=Load GLB | WASD=Move | Arrows=Rotate", 10, 10, 14, WHITE);
        DrawText(TextFormat("Camera: (%.1f, %.1f, %.1f)", cam.pos.x, cam.pos.y, cam.pos.z), 10, 30, 12, YELLOW);
        DrawText(TextFormat("Objects: %zu spheres + %zu triangles", scene.spheres.size(), scene.triangles.size()), 10, 50, 12, GREEN);
        if (model_loaded) DrawText("✓ Model Loaded", 10, 70, 12, LIME);
        
        EndDrawing();
    }
    
    delete[] pixels;
    UnloadTexture(render_texture);
    UnloadImage(render_image);
    CloseWindow();
    
    return 0;
}
