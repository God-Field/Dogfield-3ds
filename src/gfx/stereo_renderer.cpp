#include "stereo_renderer.hpp"
#include <cmath>
#include "card3d_shbin.h"

namespace gf {

// What the top screen shows at a distance of 2, where pictures keep their size
static constexpr float HALF_H = 0.7279405f;
static constexpr float HALF_W = HALF_H * (400.0f / 240.0f);

bool StereoRenderer::init() {
    osSetSpeedupEnable(true);
    gfxInitDefault();
    gfxSet3D(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(16384); // a frame has the top screen twice, and every letter is an object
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
    for (int i = 0; i < PANELS; ++i) {
        if (!panels_[i]) continue;
        C3D_RenderTargetDelete(panels_[i]);
        C3D_TexDelete(&panelTex_[i]);
        panels_[i] = nullptr;
    }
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
    C2D_TargetClear(tgt, C2D_Color32(0x55, 0xBB, 0x99, 255));
    C2D_SceneBegin(tgt);
    return true;
}

void StereoRenderer::beginBottom() {
    inTop_ = false;
    currentEye_ = 0;
    C2D_TargetClear(bottom_, C2D_Color32(0x55, 0xBB, 0x99, 255));
    C2D_SceneBegin(bottom_);
}

float StereoRenderer::parallaxX(float depthZ) const {
    if (!inTop_ || slider_ <= 0.001f) return 0.0f;
    // Positive depthZ pops out toward the viewer; negative recedes.
    // The left eye sees near things further to the right.
    float eyeSign = (currentEye_ == 0) ? 1.0f : -1.0f;
    return eyeSign * slider_ * depthScale_ * depthZ * 4.5f;
}

void StereoRenderer::draw3DImage(
    C2D_Image img,
    float screenX, float screenY, float depthZ,
    float width, float height,
    float rotYDeg, float rotXDeg, float rotZDeg,
    uint32_t tintABGR)
{
    if (!img.tex || !img.subtex || !vbo_ || vboUsed_ + 6 > VBO_MAX_VERTS) return;

    // Map 400x240 screen coords at z = -2.0 (where halfH = 2.0 * tan(20 deg) = 0.7279, halfW = halfH * (400/240) = 1.2132)
    constexpr float DEPTH = 0.25f;
    screenX += shakeX_;
    screenY += shakeY_;
    float wx = ((screenX / 400.0f) * 2.0f - 1.0f) * HALF_W;
    float wy = (1.0f - (screenY / 240.0f) * 2.0f) * HALF_H;
    float wz = -2.0f + depthZ * DEPTH;
    float sw = (width / 400.0f) * 2.0f * HALF_W;
    float sh = (height / 240.0f) * 2.0f * HALF_H;

    C3D_Mtx mv;
    Mtx_Identity(&mv);
    Mtx_Translate(&mv, wx, wy, wz, true);
    if (rotYDeg != 0.0f) Mtx_RotateY(&mv, C3D_AngleFromDegrees(rotYDeg), true);
    if (rotXDeg != 0.0f) Mtx_RotateX(&mv, C3D_AngleFromDegrees(rotXDeg), true);
    if (rotZDeg != 0.0f) Mtx_RotateZ(&mv, C3D_AngleFromDegrees(rotZDeg), true);
    Mtx_Scale(&mv, sw * 0.5f, sh * 0.5f, 1.0f);

    // As far aside as parallaxX moves flat things of that depth.
    drawQuad(img, mv, parallaxX(1.0f) / 200.0f * HALF_W / DEPTH, tintABGR);
}

bool StereoRenderer::beginPanel(int panel, uint32_t edgeColor) {
    if (panel < 0 || panel >= PANELS) return false;
    if (!panels_[panel]) {
        C3D_Tex& tex = panelTex_[panel];
        if (!C3D_TexInitVRAM(&tex, PANEL_SIZE, PANEL_SIZE, GPU_RGBA8)) return false;
        C3D_TexSetFilter(&tex, GPU_LINEAR, GPU_LINEAR);
        panels_[panel] = C3D_RenderTargetCreateFromTex(&tex, GPU_TEXFACE_2D, 0, -1);
        if (!panels_[panel]) {
            C3D_TexDelete(&tex);
            return false;
        }
    }
    inTop_ = false;
    // Smooth edges mix with this colour, though it is not visible itself.
    C2D_TargetClear(panels_[panel], edgeColor & 0x00FFFFFF);
    C2D_SceneBegin(panels_[panel]);
    // Smooth letters must not make holes in what is under them.
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
    return true;
}

void StereoRenderer::endPanel() {
    C2D_Flush();
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}

C2D_Image StereoRenderer::panelImage(int panel, float w, float h) {
    if (panel < 0 || panel >= PANELS || !panels_[panel]) return {};
    panelParts_[panel] = {static_cast<u16>(w), static_cast<u16>(h), 0.0f, 1.0f, w / PANEL_SIZE, 1.0f - h / PANEL_SIZE};
    return {&panelTex_[panel], &panelParts_[panel]};
}

void StereoRenderer::setShake(float x, float y) {
    shakeX_ = x;
    shakeY_ = y;
    C2D_ViewReset();
    C2D_ViewTranslate(x, y);
}

void StereoRenderer::drawOnRing(int panel, float w, float h, float centerX, float centerY, float radius, float angle, float light, float alpha) {
    if (panel < 0 || panel >= PANELS || !panels_[panel]) return;
    constexpr float PIXEL = HALF_W / 200.0f;
    constexpr float PITCH = 5.0f;
    const float r = radius * PIXEL;

    C3D_Mtx mv;
    Mtx_Identity(&mv);
    // The front of the ring is a little nearer than the screen.
    Mtx_Translate(&mv, (centerX - 200.0f) * PIXEL, (120.0f - centerY) * PIXEL, -1.95f - r, true);
    Mtx_RotateX(&mv, C3D_AngleFromDegrees(PITCH), true);
    Mtx_RotateY(&mv, C3D_AngleFromDegrees(angle), true);
    Mtx_Translate(&mv, 0.0f, 0.0f, r, true);
    Mtx_Scale(&mv, w * 0.5f * PIXEL, h * 0.5f * PIXEL, 1.0f);

    const uint32_t shade = static_cast<uint32_t>(255 * (light < 0 ? 0 : light > 1 ? 1 : light));
    drawQuad(panelImage(panel, w, h), mv, parallaxX(1.0f) / 4.5f * 12.0f * PIXEL, static_cast<uint32_t>(255 * (alpha < 0 ? 0 : alpha > 1 ? 1 : alpha)) << 24 | shade << 16 | shade << 8 | shade);
}

void StereoRenderer::drawQuad(C2D_Image img, C3D_Mtx& mv, float lean, uint32_t tintABGR) {
    if (!vbo_ || vboUsed_ + 6 > VBO_MAX_VERTS) return;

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
    // citro2d leaves its tint in the other stages. C2D_Prepare below sets them again.
    for (int stage = 1; stage < 6; ++stage) C3D_TexEnvInit(C3D_GetTexEnv(stage));

    C3D_Mtx proj;
    Mtx_PerspTilt(&proj, C3D_AngleFromDegrees(40.0f), C3D_AspectRatioTop, 0.1f, 20.0f, false);

    // Each eye sees near points further to its other side.
    for (int i = 0; i < 4; ++i) mv.r[0].c[i] += lean * mv.r[2].c[i];
    mv.r[0].w += lean * 2.0f;

    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLocProj_, &proj);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLocMv_, &mv);

    float r = (tintABGR & 0xFF) / 255.0f;
    float g = ((tintABGR >> 8) & 0xFF) / 255.0f;
    float b = ((tintABGR >> 16) & 0xFF) / 255.0f;
    float a = ((tintABGR >> 24) & 0xFF) / 255.0f;

    // The atlas may hold a picture turned by 90 degrees; these helpers know.
    float tl[2], tr[2], bl[2], br[2];
    Tex3DS_SubTextureTopLeft(img.subtex, &tl[0], &tl[1]);
    Tex3DS_SubTextureTopRight(img.subtex, &tr[0], &tr[1]);
    Tex3DS_SubTextureBottomLeft(img.subtex, &bl[0], &bl[1]);
    Tex3DS_SubTextureBottomRight(img.subtex, &br[0], &br[1]);

    size_t base = vboUsed_;
    vboUsed_ += 6;
    Card3DVertex* v = &vbo_[base];
    v[0] = {-1.0f,  1.0f, 0.0f, tl[0], tl[1], r, g, b, a};
    v[1] = {-1.0f, -1.0f, 0.0f, bl[0], bl[1], r, g, b, a};
    v[2] = { 1.0f, -1.0f, 0.0f, br[0], br[1], r, g, b, a};
    v[3] = {-1.0f,  1.0f, 0.0f, tl[0], tl[1], r, g, b, a};
    v[4] = { 1.0f, -1.0f, 0.0f, br[0], br[1], r, g, b, a};
    v[5] = { 1.0f,  1.0f, 0.0f, tr[0], tr[1], r, g, b, a};

    C3D_BufInfo bufInfo;
    BufInfo_Init(&bufInfo);
    BufInfo_Add(&bufInfo, vbo_, sizeof(Card3DVertex), 3, 0x210);
    C3D_SetBufInfo(&bufInfo);
    C3D_DrawArrays(GPU_TRIANGLES, static_cast<int>(base), 6);

    C2D_Prepare();
}

} // namespace gf
