#pragma once

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

struct Vector3 {
    float x;
    float y;
    float z;
};

struct Face {
    std::vector<int> verticesIdx;  // 0-based indices into Mesh::vertices
};

struct Mesh {
    std::vector<Vector3> vertices;
    std::vector<Face> faces;

    // One normal per face, in the same order as `faces` (Newell's method).
    std::vector<Vector3> calculateFaceNormals() const {
        std::vector<Vector3> normals;
        normals.reserve(faces.size());

        for (const Face& face : faces) {
            Vector3 n{0.0f, 0.0f, 0.0f};
            const size_t count = face.verticesIdx.size();

            for (size_t i = 0; i < count; i++) {
                const Vector3& a = vertices[face.verticesIdx[i]];
                const Vector3& b = vertices[face.verticesIdx[(i + 1) % count]];
                n.x += (a.y - b.y) * (a.z + b.z);
                n.y += (a.z - b.z) * (a.x + b.x);
                n.z += (a.x - b.x) * (a.y + b.y);
            }

            float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
            if (len > 1e-8f) { n.x /= len; n.y /= len; n.z /= len; }
            else             { n = {0.0f, 0.0f, 0.0f}; }  // degenerate face
            normals.push_back(n);
        }
        return normals;
    }

    // Splits each face into triangles (fan) -> for an index buffer.
    std::vector<uint32_t> triangleIndices() const {
        std::vector<uint32_t> indices;
        for (const Face& f : faces)
            for (size_t i = 1; i + 1 < f.verticesIdx.size(); i++) {
                indices.push_back(static_cast<uint32_t>(f.verticesIdx[0]));
                indices.push_back(static_cast<uint32_t>(f.verticesIdx[i]));
                indices.push_back(static_cast<uint32_t>(f.verticesIdx[i + 1]));
            }
        return indices;
    }
};

namespace ObjLoader {

// Reads "v x y z" and "f a b c ..." lines. Ignores vt, vn, o, g, usemtl, etc.
// Handles "f 1/2/3", "f 1//3" and negative indices. Skips invalid faces.
inline std::optional<Mesh> load(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file)
        return std::nullopt;

    Mesh mesh;
    std::string line;

    while (std::getline(file, line)) {
        std::istringstream ss(line);
        std::string type;
        ss >> type;

        if (type == "v") {
            Vector3 v{};
            ss >> v.x >> v.y >> v.z;
            mesh.vertices.push_back(v);
        }
        else if (type == "f") {
            Face face;
            std::string token;
            bool valid = true;
            while (ss >> token) {
                try {
                    int idx = std::stoi(token.substr(0, token.find('/')));
                    idx = (idx > 0) ? idx - 1 : static_cast<int>(mesh.vertices.size()) + idx;
                    if (idx < 0 || idx >= static_cast<int>(mesh.vertices.size())) { valid = false; break; }
                    face.verticesIdx.push_back(idx);
                } catch (...) { valid = false; break; }
            }
            if (valid && face.verticesIdx.size() >= 3)
                mesh.faces.push_back(std::move(face));
        }
    }
    return mesh;
}

} // namespace ObjLoader
