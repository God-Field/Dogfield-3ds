#pragma once

#include <cstdint>
#include <3ds.h>
#include <citro2d.h>
#include <citro3d.h>

namespace gf {

struct Card3DVertex {
    float x, y, z;
    float u, v;
    float r, g, b, a;
};

class StereoRenderer {
public:
    bool init();
    void shutdown();

    void setDepthScale(float scale) { depthScale_ = scale; }
    float depthScale() const { return depthScale_; }
    float currentSlider() const { return slider_; }

    void beginFrame();
    void endFrame();

    // Top screen eye pass (0 = left, 1 = right). Returns false if right eye should be skipped (slider == 0).
    bool beginTopEye(int eye);
    void beginBottom();

    // Returns X parallax shift in pixels for 2D elements at depthZ (-2.0 = far back, +1.0 = pop out)
    float parallaxX(float depthZ) const;

    // Draw a 3D tilted/flying textured card/sprite in true perspective stereo on Top Screen
    void draw3DImage(
        C2D_Image img,
        float screenX, float screenY, float depthZ,
        float width, float height,
        float rotYDeg, float rotXDeg, float rotZDeg,
        uint32_t tintABGR = 0xFFFFFFFF);

    // Helper to draw a C2D_Image with exact pixel size and stereo offset
    void drawSprite(C2D_Image img, float x, float y, float w, float h, float depthZ = 0.0f, uint32_t tint = 0xFFFFFFFF) const;
    void drawRect(float x, float y, float w, float h, uint32_t color, float depthZ = 0.0f) const;
    void drawRectOutline(float x, float y, float w, float h, uint32_t fill, uint32_t border, float thickness = 1.5f, float depthZ = 0.0f) const;

private:
    C3D_RenderTarget* topLeft_ = nullptr;
    C3D_RenderTarget* topRight_ = nullptr;
    C3D_RenderTarget* bottom_ = nullptr;

    DVLB_s* dvlb_ = nullptr;
    shaderProgram_s program_{};
    int uLocProj_ = -1;
    int uLocMv_ = -1;
    C3D_AttrInfo attrInfo_{};
    Card3DVertex* vbo_ = nullptr;
    size_t vboUsed_ = 0;
    static constexpr size_t VBO_MAX_VERTS = 1024;

    float slider_ = 0.0f;
    float depthScale_ = 1.0f;
    int currentEye_ = 0;
    bool inTop_ = false;
};

} // namespace gf
