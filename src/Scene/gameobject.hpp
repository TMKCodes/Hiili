#pragma once

#include <cstdint>
#include <string>
#include <glm/glm.hpp>

#include "transform.hpp"

namespace Tomulo {
    // Render resources are only referenced here, never used, so the scene and simulation code
    // builds without Vulkan (e.g. for a headless server).
    class Model;
    class Material;

    // Something in the world. Model and material are shared resources owned by Tomulo::Assets,
    // so many objects can use the same ones. Objects without a model or material are simulated
    // but not drawn.
    class GameObject {
        public:
            GameObject(std::string name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform);
            // One fixed simulation step.
            void update(float deltaTime);
            // Makes the renderer jump straight to the current transform instead of interpolating
            // from the previous step. Use after teleporting an object.
            void snap();
            // Transform::local of transform (rotation and scale, no position), kept until they change. Filled on use: not
            // saved, not networked.
            const glm::mat4& poseModelMatrix() const;
            const glm::mat4& poseNormalMatrix() const;
            // Rotation only. The columns are the object's own axes in world space.
            const glm::mat3& rotationAxes() const;
            // Unique within its scene, assigned by Scene::addObject. Also the entity id on the network.
            uint32_t id = 0;
            std::string name;
            Tomulo::Transform transform;
            // Transform at the start of the latest simulation step, for render interpolation.
            Tomulo::Transform previous;
            Tomulo::Model* model;
            Tomulo::Material* material;
            // Names of the model and material, e.g. "models/cube.obj" and "textures/crate.png".
            // Shared world code (also used by the server) sets only these, the client then looks up
            // the GPU resources (see Application::bindRenderResources).
            std::string modelName;
            std::string materialName;
            // Hidden objects are simulated but not drawn (e.g. your own body in first person).
            bool visible = true;
            // Non-solid objects are ignored by raycasts (aiming), e.g. placement previews and hotbar icons.
            bool solid = true;
            // Drawn after everything else, blended over it (water). Casts no shadow.
            bool transparent = false;
            // The HUD and the menus: drawn last over a cleared depth buffer, so the world never cuts into them (set from the name).
            bool overlay = false;
            // A see-through veil (the wall around a land parcel): drawn after the transparent things, from both sides, without
            // writing depth, so its near and far sides blend the same whichever is drawn first. Set transparent too.
            bool veil = false;
            // Never left out for being far off (a bolt of lightning: shader.vert brings what is past the far plane back inside it).
            bool faraway = false;
            // A sky island's far mesh (Client/skyislandview.hpp): faraway too, and shader.vert draws what is far off of it
            // nearer than the sky (squeezing its distance), shader.frag leaves it out where the island's voxels are drawn.
            bool skyFar = false;
            // The land far off (Client/fargroundview.hpp; skyFar is set too): shader.frag draws it only past the edge of the
            // drawn terrain, dithered into it there, and fades it out where it ends.
            bool farGround = false;
            // A column's blades of grass (model: Model's constructor for them; position: the column's corner): drawn with
            // their own pipeline, after what is solid and before the water. Cast no shadow.
            bool grass = false;
            // Dithered in or out (a terrain mesh changing its level of detail, TerrainView): above 0 it is drawn on that share
            // of the screen's pixels, under 0 on the rest of them (the old mesh, at minus the new one's share), so the two
            // fade into each other without blending. 0 is drawn whole. Casts its shadow whole either way.
            float fade = 0.0f;
            // False: it casts no shadow (a flame gives light; smoke is too thin).
            bool castShadow = true;
            // Constant rotation speed in degrees per second around each axis.
            glm::vec3 spin = glm::vec3(0.0f);
            // Kept by Scene::setFixed (out of Scene::getObjects, in its squares). Read only: set it through the scene.
            bool fixed = false;
            // Which squares it is kept in when fixed: Scene::FixedPieces (a town's) or Scene::FixedGround (the terrain's meshes,
            // apart, so a chunk meshed again does not make a town's square over). Set before setFixed, not while fixed.
            uint8_t fixedLayer = 0;
            // A door standing open (Building::PlacedObjects::setDoorOpen): players walk through its opening.
            bool open = false;
            // A door half of a double door (Building::DoorJoin, set by PlacedObjects): no post on that side, the leaf wider.
            uint8_t doorJoin = 0;
            // A point light, for a torch. 0 means this object gives none. The light sits at
            // position + orientation * lightOffset and reaches lightRadius meters, in lightColor.
            float lightRadius = 0.0f;
            glm::vec3 lightColor = glm::vec3(1.0f, 0.58f, 0.22f);
            glm::vec3 lightOffset = glm::vec3(0.0f);
        private:
            void refreshPose() const;
            // Filled by refreshPose from transform. Not saved and not sent on the network.
            mutable glm::vec3 poseRotation{0.0f};
            mutable glm::vec3 poseScale{0.0f};
            mutable glm::mat4 poseModel{1.0f};
            mutable glm::mat4 poseNormal{1.0f};
            mutable glm::mat3 poseAxes{1.0f};
            mutable bool poseReady = false;
    };
}