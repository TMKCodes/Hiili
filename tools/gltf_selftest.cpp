#include "Renderer/gltfasset.hpp"

#include <cmath>
#include <iostream>
#include <string>

namespace {

int fails = 0;

void expect(bool ok, const char* name) {
    if (ok) {
        std::cout << "ok " << name << std::endl;
        return;
    }
    std::cout << "FAIL " << name << std::endl;
    fails++;
}

bool near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

} // namespace

int main() {
    // Loads models/demo_rig.gltf (tools/generate_demo_rig.py) through Tomulo::GltfAsset alone, with no
    // Vulkan or GLFW: the same role tools/htn_selftest.cpp plays for wallet code, so the parser, the
    // animation sampler and the CPU skinning math can be checked without a GPU.
    Tomulo::GltfAsset asset("models/demo_rig.gltf");

    expect(asset.nodes().size() == 5, "five nodes");
    expect(asset.meshes().size() == 3, "three meshes");
    expect(asset.skins().size() == 1, "one skin");
    expect(asset.findAnimation("Swing") >= 0, "Swing clip found");
    expect(asset.findAnimation("Wave") >= 0, "Wave clip found");
    expect(asset.findAnimation("NoSuchClip") == -1, "unknown clip name is -1");

    int boardNode = -1, reedRootNode = -1, reedTipNode = -1, reedMeshNode = -1;
    for (size_t i = 0; i < asset.nodes().size(); i++) {
        const std::string& name = asset.nodes()[i].name;
        if (name == "Board") boardNode = static_cast<int>(i);
        if (name == "ReedRoot") reedRootNode = static_cast<int>(i);
        if (name == "ReedTip") reedTipNode = static_cast<int>(i);
        if (name == "ReedMesh") reedMeshNode = static_cast<int>(i);
    }
    expect(boardNode >= 0 && reedRootNode >= 0 && reedTipNode >= 0 && reedMeshNode >= 0, "expected node names present");

    // The Swing clip rotates Board +-25 degrees around Z: at the quarter and three-quarter points of its
    // 2-second loop it should sit near one extreme, and back near upright at the start/half/end.
    int swing = asset.findAnimation("Swing");
    auto boardAngleAt = [&](float time) {
        std::vector<Tomulo::GltfLocalTransform> local = asset.sampleLocalTransforms(swing, time);
        const glm::quat& q = local[static_cast<size_t>(boardNode)].rotation;
        return glm::degrees(2.0f * std::atan2(q.z, q.w));
    };
    expect(near(boardAngleAt(0.0f), 0.0f), "board upright at t=0");
    expect(near(boardAngleAt(0.5f), 25.0f), "board at +25 deg at t=0.5");
    expect(near(boardAngleAt(1.0f), 0.0f), "board upright at t=1.0 (midpoint)");
    expect(near(boardAngleAt(1.5f), -25.0f), "board at -25 deg at t=1.5");

    // A node the clip never touches (Post) keeps its bind pose regardless of time.
    int postNode = -1;
    for (size_t i = 0; i < asset.nodes().size(); i++) {
        if (asset.nodes()[i].name == "Post") postNode = static_cast<int>(i);
    }
    std::vector<Tomulo::GltfLocalTransform> atOne = asset.sampleLocalTransforms(swing, 1.0f);
    expect(postNode >= 0 && near(atOne[static_cast<size_t>(postNode)].translation.y, 0.0f, 0.001f), "untouched node keeps its bind pose");

    // worldTransforms walks the hierarchy: Board's world Y should be Post's local height (1.0) above
    // the origin when nothing is rotated.
    std::vector<glm::mat4> bindWorld = asset.worldTransforms(atOne);
    glm::vec3 boardWorldPos = glm::vec3(bindWorld[static_cast<size_t>(boardNode)][3]);
    expect(near(boardWorldPos.y, 1.0f), "Board sits atop Post in world space");

    // Skinning the reed strip at rest (Wave sampled at t=0, where ReedTip's rotation is back at bind
    // pose) should reproduce the mesh's own authored vertex positions almost exactly.
    int wave = asset.findAnimation("Wave");
    std::vector<Tomulo::GltfLocalTransform> restPose = asset.sampleLocalTransforms(wave, 0.0f);
    std::vector<glm::mat4> restWorld = asset.worldTransforms(restPose);
    const Tomulo::GltfNode& reedMesh = asset.nodes()[static_cast<size_t>(reedMeshNode)];
    std::vector<glm::vec3> restPositions, restNormals;
    asset.skin(reedMesh.mesh, reedMesh.skin, restWorld, restPositions, restNormals);
    const Tomulo::GltfMesh& reedGeometry = asset.meshes()[static_cast<size_t>(reedMesh.mesh)];
    expect(restPositions.size() == reedGeometry.vertices.size(), "skinned reed keeps its vertex count");
    bool restMatches = true;
    for (size_t v = 0; v < restPositions.size(); v++) {
        if (glm::length(restPositions[v] - reedGeometry.vertices[v].pos) > 0.001f) restMatches = false;
    }
    expect(restMatches, "skinning at rest reproduces the bind-pose vertices");

    // Bending the tip should move the top of the strip sideways (in X) while the bottom (fully weighted
    // to the root joint) stays put -- the whole point of per-vertex skinning over a rigid part.
    std::vector<Tomulo::GltfLocalTransform> bentPose = asset.sampleLocalTransforms(wave, 0.4f); // +20 deg
    std::vector<glm::mat4> bentWorld = asset.worldTransforms(bentPose);
    std::vector<glm::vec3> bentPositions, bentNormals;
    asset.skin(reedMesh.mesh, reedMesh.skin, bentWorld, bentPositions, bentNormals);
    size_t bottom = 0;
    size_t top = restPositions.size() - 1;
    expect(near(bentPositions[bottom].x, restPositions[bottom].x, 0.001f), "reed base does not move when bent");
    expect(std::fabs(bentPositions[top].x - restPositions[top].x) > 0.02f, "reed tip moves sideways when bent");

    std::cout << (fails == 0 ? "all checks passed" : "checks failed") << std::endl;
    return fails == 0 ? 0 : 1;
}
