#pragma once
/* Movement of the mouse as a change in the scene. Objects and vertices use the same rules. */
#include "SceneEditor/Api.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>

namespace BPP::SceneEditor {
struct Camera;

/** @brief Number typed while something is moved. It replaces the distance of the mouse. */
struct BPP_SCENE_EDITOR TypedNumber {
    std::string text;
    /** @brief Digits, '.', '-' and '\b'. False if the key means something else. */
    bool Key(char key);
    /** @brief True as soon as the text is a number. */
    bool Has() const;
    float Value() const;
};
struct DragInput {
    const Camera& camera;
    glm::vec2 start{0}, mouse{0}, size{1};  ///< Pixels inside of the viewport.
    int axis = -1;                          ///< 0 to 2 only along this axis, 3 to 5 everywhere except along it.
    glm::vec3 pivot{0};                     ///< World position that follows the mouse.
    glm::vec3 direction{0};                 ///< Only along this unit vector while no axis is chosen. 0 moves freely.
    const TypedNumber* typed = nullptr;
    glm::mat3 axes{1};                      ///< Directions of the three axes, for example those of an object.
    bool exact = false;                     ///< The mouse holds a handle beside the pivot. The place under it stays under it.
};
/** @brief Position in pixels. False behind the camera. */
BPP_SCENE_EDITOR bool ProjectPoint(const Camera& camera, glm::vec2 size, glm::vec3 point, glm::vec2& pixel);
/** @brief Length of one pixel at the depth of a point. */
BPP_SCENE_EDITOR float UnitsPerPixel(const Camera& camera, glm::vec2 size, glm::vec3 point);
/** @brief World offset. A step above 0 rounds it. False if the pivot is behind the camera. */
BPP_SCENE_EDITOR bool DragMove(const DragInput& input, float step, glm::vec3& offset);
/** @brief Turn around the pivot, by default as seen from the camera. The step is in degrees. */
BPP_SCENE_EDITOR glm::quat DragRotate(const DragInput& input, float step, float* degrees = nullptr);
BPP_SCENE_EDITOR glm::vec3 DragScale(const DragInput& input, float step);
/** @brief Turn that brings a point of the selection as close as possible to another point. False when one of them lies on the axis. */
BPP_SCENE_EDITOR bool SnapRotate(const DragInput& input, glm::vec3 from, glm::vec3 to, glm::quat& turn, float* degrees = nullptr);
/** @brief Factors that bring a point of the selection as close as possible to another point. */
BPP_SCENE_EDITOR bool SnapScale(const DragInput& input, glm::vec3 from, glm::vec3 to, glm::vec3& factors);
}
