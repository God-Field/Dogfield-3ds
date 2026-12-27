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

    /** Things to draw 2D pictures on, which then turn in space. Only between beginFrame and the first screen. */
    static constexpr int PANELS = 5, PANEL_SIZE = 256;
    bool beginPanel(int panel, uint32_t edgeColor);
    void endPanel();
    /** The upper left w x h pixels of a panel. */
    C2D_Image panelImage(int panel, float w, float h);

    /** Moves everything that is drawn until it is set back to 0. */
    void setShake(float x, float y);

    /**
     * Draws a panel of w x h pixels on the outside of an upright ring that is seen from a little above.
     * `angle` is in degrees, and 0 faces the viewer. Draw the far ones first.
     */
    void drawOnRing(int panel, float w, float h, float centerX, float centerY, float radius, float angle, float light, float alpha);

private:
    void drawQuad(C2D_Image img, C3D_Mtx& mv, float lean, uint32_t tintABGR);

    C3D_Tex panelTex_[PANELS]{};
    Tex3DS_SubTexture panelParts_[PANELS]{};
    float shakeX_ = 0.0f, shakeY_ = 0.0f;
    C3D_RenderTarget* panels_[PANELS]{};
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
