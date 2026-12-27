#include "stereo_renderer.hpp"
#include <cmath>
#include "card3d_shbin.h"

namespace gf {

bool StereoRenderer::init() {
    osSetSpeedupEnable(true);
    gfxInitDefault();
    gfxSet3D(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();

    topLeft_  = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    topRight_ = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    bottom_   = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);

    dvlb_ = DVLB_ParseFile(reinterpret_cast<u32*>(const_cast<u8*>(card3d_shbin)), card3d_shbin_size);
    shaderProgramInit(&program_);
    shaderProgramSetVsh(&program_, &dvlb_->DVLE[0]);
    uLocProj_ = shaderInstanceGetUniformLocation(program_.vertexShader, "projection");
    uLocMv_   = shaderInstanceGetUniformLocation(program_.vertexShader, "modelView");

    AttrInfo_Init(&attrInfo_);
    AttrInfo_AddLoader(&attrInfo_, 0, GPU_FLOAT, 3); // pos
    AttrInfo_AddLoader(&attrInfo_, 1, GPU_FLOAT, 2); // uv
    AttrInfo_AddLoader(&attrInfo_, 2, GPU_FLOAT, 4); // color

    vbo_ = static_cast<Card3DVertex*>(linearAlloc(sizeof(Card3DVertex) * VBO_MAX_VERTS));
    return topLeft_ && topRight_ && bottom_ && vbo_;
}

void StereoRenderer::shutdown() {
    if (vbo_) {
        linearFree(vbo_);
        vbo_ = nullptr;
    }
    shaderProgramFree(&program_);
    if (dvlb_) {
        DVLB_Free(dvlb_);
        dvlb_ = nullptr;
    }
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

void StereoRenderer::beginFrame() {
    slider_ = osGet3DSliderState();
    vboUsed_ = 0;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
}

void StereoRenderer::endFrame() {
    C3D_FrameEnd(0);
}

bool StereoRenderer::beginTopEye(int eye) {
    if (eye == 1 && slider_ <= 0.001f) {
        return false;
    }
    currentEye_ = eye;
    inTop_ = true;
    C3D_RenderTarget* tgt = (eye == 0) ? topLeft_ : topRight_;
    C2D_TargetClear(tgt, C2D_Color32(16, 20, 28, 255));
    C2D_SceneBegin(tgt);
    return true;
}

void StereoRenderer::beginBottom() {
    inTop_ = false;
    currentEye_ = 0;
    C2D_TargetClear(bottom_, C2D_Color32(22, 26, 36, 255));
    C2D_SceneBegin(bottom_);
}

float StereoRenderer::parallaxX(float depthZ) const {
    if (!inTop_ || slider_ <= 0.001f) return 0.0f;
    float eyeSign = (currentEye_ == 0) ? -1.0f : 1.0f;
    // Positive depthZ pops out toward the viewer; negative recedes
    return eyeSign * slider_ * depthScale_ * depthZ * 4.5f;
}

void StereoRenderer::drawSprite(C2D_Image img, float x, float y, float w, float h, float depthZ, uint32_t tint) const {
    if (!img.tex || !img.subtex || img.subtex->width == 0 || img.subtex->height == 0) return;
    float sx = w / static_cast<float>(img.subtex->width);
    float sy = h / static_cast<float>(img.subtex->height);
    if (tint == 0xFFFFFFFF) {
        C2D_DrawImageAt(img, x + parallaxX(depthZ), y, 0.5f, nullptr, sx, sy);
    } else {
        C2D_ImageTint c2dTint;
        C2D_PlainImageTint(&c2dTint, tint, 0.5f);
        C2D_DrawImageAt(img, x + parallaxX(depthZ), y, 0.5f, &c2dTint, sx, sy);
    }
}

void StereoRenderer::drawRect(float x, float y, float w, float h, uint32_t color, float depthZ) const {
    C2D_DrawRectSolid(x + parallaxX(depthZ), y, 0.5f, w, h, color);
}

void StereoRenderer::drawRectOutline(float x, float y, float w, float h, uint32_t fill, uint32_t border, float thickness, float depthZ) const {
    float px = x + parallaxX(depthZ);
    C2D_DrawRectSolid(px, y, 0.5f, w, h, border);
    if (w > 2 * thickness && h > 2 * thickness) {
        C2D_DrawRectSolid(px + thickness, y + thickness, 0.5f, w - 2 * thickness, h - 2 * thickness, fill);
    }
}

void StereoRenderer::draw3DImage(
    C2D_Image img,
    float screenX, float screenY, float depthZ,
    float width, float height,
    float rotYDeg, float rotXDeg, float rotZDeg,
    uint32_t tintABGR)
{
    if (!img.tex || !img.subtex || !vbo_ || vboUsed_ + 6 > VBO_MAX_VERTS) return;

    C2D_Flush();

    C3D_BindProgram(&program_);
    C3D_SetAttrInfo(&attrInfo_);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_ALL);

    C3D_TexBind(0, img.tex);
    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);

    float iod = 0.0f;
    if (inTop_ && slider_ > 0.001f) {
        float eyeSign = (currentEye_ == 0) ? -1.0f : 1.0f;
        iod = eyeSign * slider_ * depthScale_ * 0.07f;
    }

    C3D_Mtx proj;
    Mtx_PerspStereoTilt(&proj, C3D_AngleFromDegrees(40.0f), C3D_AspectRatioTop, 0.1f, 20.0f, iod, 2.0f, false);

    // Map 400x240 screen coords at z = -2.0 (where halfH = 2.0 * tan(20 deg) = 0.7279, halfW = halfH * (400/240) = 1.2132)
    constexpr float HALF_H = 0.7279405f;
    constexpr float HALF_W = HALF_H * (400.0f / 240.0f);
    float wx = ((screenX / 400.0f) * 2.0f - 1.0f) * HALF_W;
    float wy = (1.0f - (screenY / 240.0f) * 2.0f) * HALF_H;
    float wz = -2.0f + depthZ * 0.25f;
    float sw = (width / 400.0f) * 2.0f * HALF_W;
    float sh = (height / 240.0f) * 2.0f * HALF_H;

    C3D_Mtx mv;
    Mtx_Identity(&mv);
    Mtx_Translate(&mv, wx, wy, wz, true);
    if (rotYDeg != 0.0f) Mtx_RotateY(&mv, C3D_AngleFromDegrees(rotYDeg), true);
    if (rotXDeg != 0.0f) Mtx_RotateX(&mv, C3D_AngleFromDegrees(rotXDeg), true);
    if (rotZDeg != 0.0f) Mtx_RotateZ(&mv, C3D_AngleFromDegrees(rotZDeg), true);
    Mtx_Scale(&mv, sw * 0.5f, sh * 0.5f, 1.0f);

    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLocProj_, &proj);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLocMv_, &mv);

    float r = (tintABGR & 0xFF) / 255.0f;
    float g = ((tintABGR >> 8) & 0xFF) / 255.0f;
    float b = ((tintABGR >> 16) & 0xFF) / 255.0f;
    float a = ((tintABGR >> 24) & 0xFF) / 255.0f;

    float u0 = img.subtex->left;
    float u1 = img.subtex->right;
    float v0 = img.subtex->top;
    float v1 = img.subtex->bottom;

    size_t base = vboUsed_;
    vboUsed_ += 6;
    Card3DVertex* v = &vbo_[base];
    v[0] = {-1.0f,  1.0f, 0.0f, u0, v0, r, g, b, a};
    v[1] = {-1.0f, -1.0f, 0.0f, u0, v1, r, g, b, a};
    v[2] = { 1.0f, -1.0f, 0.0f, u1, v1, r, g, b, a};
    v[3] = {-1.0f,  1.0f, 0.0f, u0, v0, r, g, b, a};
    v[4] = { 1.0f, -1.0f, 0.0f, u1, v1, r, g, b, a};
    v[5] = { 1.0f,  1.0f, 0.0f, u1, v0, r, g, b, a};

    C3D_BufInfo bufInfo;
    BufInfo_Init(&bufInfo);
    BufInfo_Add(&bufInfo, vbo_, sizeof(Card3DVertex), 3, 0x210);
    C3D_SetBufInfo(&bufInfo);
    C3D_DrawArrays(GPU_TRIANGLES, static_cast<int>(base), 6);

    C2D_Prepare();
}

} // namespace gf
